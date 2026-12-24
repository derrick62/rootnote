#include "platform/scrobbler.h"
#include "playback/playback_controller.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>

namespace Rootnote {

Scrobbler::Scrobbler(PlaybackController *playback, QObject *parent)
    : QObject(parent),
      playback_(playback),
      net_(new QNetworkAccessManager(this)),
      tick_(new QTimer(this)),
      connection_(QStringLiteral("scrobble-") + QUuid::createUuid().toString())
{
    reloadSettings();
    tick_->setInterval(1000);
    connect(tick_, &QTimer::timeout, this, &Scrobbler::onTick);
    tick_->start();

    if (playback_) {
        connect(playback_, &PlaybackController::currentChanged, this, &Scrobbler::onTrackChanged);
    }
}

Scrobbler::~Scrobbler()
{
    QSqlDatabase::database(connection_, false).close();
    QSqlDatabase::removeDatabase(connection_);
}

bool Scrobbler::openQueue(const QString &databasePath)
{
    const QString path = databasePath.isEmpty()
                             ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/scrobble_queue.db")
                             : databasePath;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_);
    db.setDatabaseName(path);
    if (!db.open()) return false;
    QSqlQuery q(db);
    return q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS scrobble_queue ("
        "id INTEGER PRIMARY KEY, artist TEXT, title TEXT, album TEXT, duration INTEGER, timestamp INTEGER)"));
}

void Scrobbler::reloadSettings()
{
    const QSettings s;
    enabled_ = s.value(QStringLiteral("scrobble/enabled"), false).toBool();
    lbToken_ = s.value(QStringLiteral("scrobble/lb_token")).toString().trimmed();
    lfmApiKey_ = s.value(QStringLiteral("scrobble/lfm_key")).toString().trimmed();
    lfmApiSecret_ = s.value(QStringLiteral("scrobble/lfm_secret")).toString().trimmed();
    lfmSessionKey_ = s.value(QStringLiteral("scrobble/lfm_session")).toString().trimmed();
}

void Scrobbler::setEnabled(bool enabled)
{
    enabled_ = enabled;
    QSettings().setValue(QStringLiteral("scrobble/enabled"), enabled_);
}

void Scrobbler::setListenBrainzToken(const QString &token)
{
    lbToken_ = token.trimmed();
    QSettings().setValue(QStringLiteral("scrobble/lb_token"), lbToken_);
}

void Scrobbler::setLastFmCredentials(const QString &apiKey, const QString &apiSecret, const QString &sessionKey)
{
    lfmApiKey_ = apiKey.trimmed();
    lfmApiSecret_ = apiSecret.trimmed();
    lfmSessionKey_ = sessionKey.trimmed();
    QSettings s;
    s.setValue(QStringLiteral("scrobble/lfm_key"), lfmApiKey_);
    s.setValue(QStringLiteral("scrobble/lfm_secret"), lfmApiSecret_);
    s.setValue(QStringLiteral("scrobble/lfm_session"), lfmSessionKey_);
}

bool Scrobbler::shouldScrobble(int trackDurationSeconds, qint64 playedSeconds)
{
    if (trackDurationSeconds < 30) return false;
    const qint64 threshold = qMin<qint64>(240, trackDurationSeconds / 2);
    return playedSeconds >= threshold;
}

QByteArray Scrobbler::formatListenBrainzPayload(const ScrobbleEntry &entry, bool playingNow)
{
    QJsonObject meta{{QStringLiteral("artist_name"), entry.artist},
                     {QStringLiteral("track_name"), entry.title}};
    if (!entry.album.isEmpty()) meta.insert(QStringLiteral("release_name"), entry.album);
    if (entry.durationSeconds > 0)
        meta.insert(QStringLiteral("additional_info"), QJsonObject{{QStringLiteral("duration"), entry.durationSeconds}});

    QJsonObject item{{QStringLiteral("track_metadata"), meta}};
    if (!playingNow) item.insert(QStringLiteral("listened_at"), entry.timestamp);

    const QJsonObject root{
        {QStringLiteral("listen_type"), playingNow ? QStringLiteral("playing_now") : QStringLiteral("single")},
        {QStringLiteral("payload"), QJsonArray{item}},
    };
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QString Scrobbler::signLastFmParams(const QMap<QString, QString> &params, const QString &apiSecret)
{
    QString raw;
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        if (it.key() == QLatin1String("format") || it.key() == QLatin1String("callback")) continue;
        raw += it.key() + it.value();
    }
    raw += apiSecret;
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Md5).toHex());
}

int Scrobbler::enqueueOffline(const ScrobbleEntry &entry)
{
    QSqlDatabase db = QSqlDatabase::database(connection_);
    if (!db.isOpen()) return -1;
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT INTO scrobble_queue(artist, title, album, duration, timestamp) VALUES(?, ?, ?, ?, ?)"));
    q.addBindValue(entry.artist);
    q.addBindValue(entry.title);
    q.addBindValue(entry.album);
    q.addBindValue(entry.durationSeconds);
    q.addBindValue(entry.timestamp);
    if (!q.exec()) return -1;
    return q.lastInsertId().toInt();
}

QVector<ScrobbleEntry> Scrobbler::pendingScrobbles() const
{
    QVector<ScrobbleEntry> out;
    QSqlDatabase db = QSqlDatabase::database(connection_);
    if (!db.isOpen()) return out;
    QSqlQuery q(db);
    q.exec(QStringLiteral("SELECT id, artist, title, album, duration, timestamp FROM scrobble_queue ORDER BY id"));
    while (q.next()) {
        out << ScrobbleEntry{q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(),
                             q.value(3).toString(), q.value(4).toInt(), q.value(5).toLongLong()};
    }
    return out;
}

void Scrobbler::removeQueued(int id)
{
    QSqlDatabase db = QSqlDatabase::database(connection_);
    if (!db.isOpen()) return;
    QSqlQuery q(db);
    q.prepare(QStringLiteral("DELETE FROM scrobble_queue WHERE id = ?"));
    q.addBindValue(id);
    q.exec();
}

void Scrobbler::onTrackChanged()
{
    if (!playback_ || !playback_->hasTrack()) return;
    activeTrack_ = playback_->current();
    startedAt_ = QDateTime::currentSecsSinceEpoch();
    playedMs_ = 0;
    scrobbledCurrent_ = false;
    nowPlayingSent_ = false;
}

void Scrobbler::onTick()
{
    if (!enabled_ || !playback_ || !playback_->isPlaying() || !playback_->hasTrack()) return;
    if (activeTrack_.id != playback_->current().id) onTrackChanged();
    playedMs_ += 1000;

    if (!nowPlayingSent_ && playedMs_ >= 3000) {
        nowPlayingSent_ = true;
        sendNowPlaying(activeTrack_);
    }

    const int durSecs = activeTrack_.durationSeconds > 0
                            ? activeTrack_.durationSeconds
                            : int(playback_->duration() / 1000);
    if (!scrobbledCurrent_ && shouldScrobble(durSecs, playedMs_ / 1000)) {
        scrobbledCurrent_ = true;
        ScrobbleEntry e{-1, activeTrack_.artist, activeTrack_.title, activeTrack_.album, durSecs, startedAt_};
        submitEntry(e, -1);
        flushQueue();
    }
}

void Scrobbler::sendNowPlaying(const Track &track)
{
    if (!enabled_) return;
    ScrobbleEntry e{-1, track.artist, track.title, track.album, track.durationSeconds, startedAt_};
    if (!lbToken_.isEmpty()) {
        QNetworkRequest req(QUrl(QStringLiteral("https://api.listenbrainz.org/1/submit-listens")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setRawHeader("Authorization", QByteArray("Token ") + lbToken_.toUtf8());
        QNetworkReply *reply = net_->post(req, formatListenBrainzPayload(e, true));
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    if (!lfmApiKey_.isEmpty() && !lfmApiSecret_.isEmpty() && !lfmSessionKey_.isEmpty()) {
        QMap<QString, QString> p{
            {QStringLiteral("method"), QStringLiteral("track.updateNowPlaying")},
            {QStringLiteral("artist"), e.artist},
            {QStringLiteral("track"), e.title},
            {QStringLiteral("api_key"), lfmApiKey_},
            {QStringLiteral("sk"), lfmSessionKey_},
        };
        if (!e.album.isEmpty()) p.insert(QStringLiteral("album"), e.album);
        p.insert(QStringLiteral("api_sig"), signLastFmParams(p, lfmApiSecret_));
        p.insert(QStringLiteral("format"), QStringLiteral("json"));
        QUrlQuery body;
        for (auto it = p.constBegin(); it != p.constEnd(); ++it) body.addQueryItem(it.key(), it.value());
        QNetworkRequest req(QUrl(QStringLiteral("https://ws.audioscrobbler.com/2.0/")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QNetworkReply *reply = net_->post(req, body.toString(QUrl::FullyEncoded).toUtf8());
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
}

void Scrobbler::submitEntry(const ScrobbleEntry &entry, int queuedId)
{
    if (!enabled_) return;
    const bool hasLb = !lbToken_.isEmpty();
    const bool hasLfm = !lfmApiKey_.isEmpty() && !lfmApiSecret_.isEmpty() && !lfmSessionKey_.isEmpty();
    if (!hasLb && !hasLfm) return;

    if (hasLb) {
        QNetworkRequest req(QUrl(QStringLiteral("https://api.listenbrainz.org/1/submit-listens")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setRawHeader("Authorization", QByteArray("Token ") + lbToken_.toUtf8());
        QNetworkReply *reply = net_->post(req, formatListenBrainzPayload(entry, false));
        connect(reply, &QNetworkReply::finished, this, [this, reply, entry, queuedId] {
            const bool ok = reply->error() == QNetworkReply::NoError;
            reply->deleteLater();
            if (ok) {
                if (queuedId >= 0) removeQueued(queuedId);
            } else if (queuedId < 0) {
                enqueueOffline(entry);
            }
        });
    }
    if (hasLfm) {
        QMap<QString, QString> p{
            {QStringLiteral("method"), QStringLiteral("track.scrobble")},
            {QStringLiteral("artist"), entry.artist},
            {QStringLiteral("track"), entry.title},
            {QStringLiteral("timestamp"), QString::number(entry.timestamp)},
            {QStringLiteral("api_key"), lfmApiKey_},
            {QStringLiteral("sk"), lfmSessionKey_},
        };
        if (!entry.album.isEmpty()) p.insert(QStringLiteral("album"), entry.album);
        p.insert(QStringLiteral("api_sig"), signLastFmParams(p, lfmApiSecret_));
        p.insert(QStringLiteral("format"), QStringLiteral("json"));
        QUrlQuery body;
        for (auto it = p.constBegin(); it != p.constEnd(); ++it) body.addQueryItem(it.key(), it.value());
        QNetworkRequest req(QUrl(QStringLiteral("https://ws.audioscrobbler.com/2.0/")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QNetworkReply *reply = net_->post(req, body.toString(QUrl::FullyEncoded).toUtf8());
        connect(reply, &QNetworkReply::finished, this, [this, reply, entry, queuedId, hasLb] {
            const bool ok = reply->error() == QNetworkReply::NoError;
            reply->deleteLater();
            if (ok) {
                if (!hasLb && queuedId >= 0) removeQueued(queuedId);
            } else if (!hasLb && queuedId < 0) {
                enqueueOffline(entry);
            }
        });
    }
}

void Scrobbler::flushQueue()
{
    if (!enabled_) return;
    for (const ScrobbleEntry &e : pendingScrobbles()) submitEntry(e, e.id);
}

void Scrobbler::testConnection()
{
    if (!lbToken_.isEmpty()) {
        QNetworkRequest req(QUrl(QStringLiteral("https://api.listenbrainz.org/1/validate-token")));
        req.setRawHeader("Authorization", QByteArray("Token ") + lbToken_.toUtf8());
        QNetworkReply *reply = net_->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            const bool ok = reply->error() == QNetworkReply::NoError;
            const QByteArray body = reply->readAll();
            reply->deleteLater();
            const QJsonObject obj = QJsonDocument::fromJson(body).object();
            if (ok && obj.value(QStringLiteral("valid")).toBool())
                emit statusMessage(tr("ListenBrainz connected as %1").arg(obj.value(QStringLiteral("user_name")).toString()));
            else
                emit statusMessage(tr("ListenBrainz token invalid or unreachable"));
        });
        return;
    }
    if (!lfmApiKey_.isEmpty() && !lfmApiSecret_.isEmpty() && !lfmSessionKey_.isEmpty()) {
        emit statusMessage(tr("Last.fm credentials saved (will verify on next scrobble)"));
        return;
    }
    emit statusMessage(tr("Enter a ListenBrainz token or Last.fm credentials first"));
}

namespace {

QUrl lastFmUrl(QMap<QString, QString> params, const QString &secret)
{
    params.insert(QStringLiteral("api_sig"), Scrobbler::signLastFmParams(params, secret));
    params.insert(QStringLiteral("format"), QStringLiteral("json"));
    QUrlQuery query;
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) query.addQueryItem(it.key(), it.value());
    QUrl url(QStringLiteral("https://ws.audioscrobbler.com/2.0/"));
    url.setQuery(query);
    return url;
}

} // namespace

void Scrobbler::beginLastFmSignIn()
{
    if (lfmApiKey_.isEmpty() || lfmApiSecret_.isEmpty()) {
        emit statusMessage(tr("Enter your Last.fm API key and secret first"));
        return;
    }
    QNetworkReply *reply = net_->get(QNetworkRequest(lastFmUrl(
        {{QStringLiteral("method"), QStringLiteral("auth.getToken")}, {QStringLiteral("api_key"), lfmApiKey_}}, lfmApiSecret_)));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        lfmToken_ = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("token")).toString();
        if (lfmToken_.isEmpty()) {
            emit statusMessage(tr("Last.fm did not accept the API key, or it is unreachable"));
            return;
        }
        QUrl page(QStringLiteral("https://www.last.fm/api/auth/"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("api_key"), lfmApiKey_);
        query.addQueryItem(QStringLiteral("token"), lfmToken_);
        page.setQuery(query);
        QDesktopServices::openUrl(page);
        emit statusMessage(tr("Allow access in your browser, then press Finish connecting"));
        emit lastFmAwaitingApproval();
    });
}

void Scrobbler::finishLastFmSignIn()
{
    if (lfmToken_.isEmpty()) return;
    QNetworkReply *reply = net_->get(QNetworkRequest(lastFmUrl(
        {{QStringLiteral("method"), QStringLiteral("auth.getSession")}, {QStringLiteral("api_key"), lfmApiKey_},
         {QStringLiteral("token"), lfmToken_}}, lfmApiSecret_)));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QString session = QJsonDocument::fromJson(reply->readAll()).object()
                                    .value(QStringLiteral("session")).toObject().value(QStringLiteral("key")).toString();
        if (session.isEmpty()) {
            emit statusMessage(tr("Not approved yet. Allow access in your browser, then try again"));
            return;
        }
        setLastFmCredentials(lfmApiKey_, lfmApiSecret_, session);
        lfmToken_.clear();
        emit lastFmConnected(session);
        emit statusMessage(tr("Last.fm connected"));
    });
}

} // namespace Rootnote
