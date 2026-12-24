#pragma once

#include "library/music_library.h"

#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QString>
#include <QVector>

class QNetworkAccessManager;
class QTimer;

namespace Rootnote {

class PlaybackController;

struct ScrobbleEntry {
    int id = -1;
    QString artist;
    QString title;
    QString album;
    int durationSeconds = 0;
    qint64 timestamp = 0;
};

// Strictly opt-in ListenBrainz & Last.fm scrobbler with offline SQLite queue.
class Scrobbler final : public QObject {
    Q_OBJECT

public:
    explicit Scrobbler(PlaybackController *playback, QObject *parent = nullptr);
    ~Scrobbler() override;

    bool openQueue(const QString &databasePath = QString());
    void reloadSettings();

    bool isEnabled() const { return enabled_; }
    QString listenBrainzToken() const { return lbToken_; }
    QString lastFmApiKey() const { return lfmApiKey_; }
    QString lastFmApiSecret() const { return lfmApiSecret_; }
    QString lastFmSessionKey() const { return lfmSessionKey_; }

    void setEnabled(bool enabled);
    void setListenBrainzToken(const QString &token);
    void setLastFmCredentials(const QString &apiKey, const QString &apiSecret, const QString &sessionKey);

    void testConnection();
    // Last.fm desktop sign-in: fetch a token, approve it in the browser, then finish.
    void beginLastFmSignIn();
    void finishLastFmSignIn();
    void flushQueue();

    // Pure helpers (unit-tested directly)
    static bool shouldScrobble(int trackDurationSeconds, qint64 playedSeconds);
    static QByteArray formatListenBrainzPayload(const ScrobbleEntry &entry, bool playingNow);
    static QString signLastFmParams(const QMap<QString, QString> &params, const QString &apiSecret);

    // Offline queue helpers
    int enqueueOffline(const ScrobbleEntry &entry);
    QVector<ScrobbleEntry> pendingScrobbles() const;
    void removeQueued(int id);

signals:
    void statusMessage(const QString &message);
    void lastFmAwaitingApproval();
    void lastFmConnected(const QString &sessionKey);

private:
    void onTrackChanged();
    void onTick();
    void sendNowPlaying(const Track &track);
    void submitEntry(const ScrobbleEntry &entry, int queuedId = -1);

    PlaybackController *playback_ = nullptr;
    QNetworkAccessManager *net_ = nullptr;
    QTimer *tick_ = nullptr;
    QString connection_;

    bool enabled_ = false;
    QString lfmToken_;
    QString lbToken_;
    QString lfmApiKey_;
    QString lfmApiSecret_;
    QString lfmSessionKey_;

    Track activeTrack_;
    qint64 startedAt_ = 0;
    qint64 playedMs_ = 0;
    bool scrobbledCurrent_ = false;
    bool nowPlayingSent_ = false;
};

} // namespace Rootnote
