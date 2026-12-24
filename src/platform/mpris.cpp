#include "platform/mpris.h"
#include "library/music_library.h"
#include "playback/playback_controller.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QWidget>

namespace Rootnote {
namespace {

const QString objectPath = QStringLiteral("/org/mpris/MediaPlayer2");

class Root final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ yes)
    Q_PROPERTY(bool CanRaise READ yes)
    Q_PROPERTY(bool HasTrackList READ no)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ entry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none)
public:
    Root(QObject *parent, QWidget *window) : QDBusAbstractAdaptor(parent), window_(window) {}
    bool yes() const { return true; }
    bool no() const { return false; }
    QString identity() const { return QStringLiteral("Rootnote"); }
    QString entry() const { return QStringLiteral("rootnote"); }
    QStringList none() const { return {}; }
public slots:
    void Raise() { window_->showNormal(); window_->raise(); window_->activateWindow(); }
    void Quit() { window_->close(); }
private:
    QWidget *window_;
};

class Player final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double Rate READ rate)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(bool CanGoNext READ yes)
    Q_PROPERTY(bool CanGoPrevious READ yes)
    Q_PROPERTY(bool CanPlay READ yes)
    Q_PROPERTY(bool CanPause READ yes)
    Q_PROPERTY(bool CanSeek READ yes)
    Q_PROPERTY(bool CanControl READ yes)
public:
    Player(QObject *parent, PlaybackController *p) : QDBusAbstractAdaptor(parent), p_(p) {}
    bool yes() const { return true; }
    bool no() const { return false; }
    double rate() const { return 1.0; }
    qlonglong position() const { return p_->position() * 1000; }
    QString status() const
    {
        return p_->isPlaying() ? QStringLiteral("Playing")
               : p_->hasTrack() ? QStringLiteral("Paused") : QStringLiteral("Stopped");
    }
    QVariantMap metadata() const
    {
        if (!p_->hasTrack()) return {};
        const auto &t = p_->current();
        QVariantMap data{{QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(QStringLiteral("/rootnote/track/%1").arg(t.id)))},
                {QStringLiteral("mpris:length"), qlonglong(t.durationSeconds) * 1000000},
                {QStringLiteral("xesam:title"), t.title},
                {QStringLiteral("xesam:artist"), QStringList{t.artist}},
                {QStringLiteral("xesam:album"), t.album},
                {QStringLiteral("xesam:url"), QUrl::fromLocalFile(t.path).toString()}};
        const QString art = artFile(t);
        if (!art.isEmpty()) data.insert(QStringLiteral("mpris:artUrl"), QUrl::fromLocalFile(art).toString());
        return data;
    }
public slots:
    void Next() { p_->next(); }
    void Previous() { p_->previous(); }
    void Pause() { p_->pause(); }
    void PlayPause() { p_->togglePlay(); }
    void Play() { if (!p_->isPlaying()) p_->togglePlay(); }
    void Stop() { p_->pause(); }
    void Seek(qlonglong offset) { seekTo(p_->position() + offset / 1000); }
    void SetPosition(const QDBusObjectPath &track, qlonglong position)
    {
        if (track.path() == QStringLiteral("/rootnote/track/%1").arg(p_->current().id)) seekTo(position / 1000);
    }
signals:
    void Seeked(qlonglong Position);
private:
    void seekTo(qint64 ms)
    {
        if (!p_->hasTrack()) return;
        const qint64 target = qBound<qint64>(0, ms, p_->duration());
        p_->seek(target);
        emit Seeked(target * 1000);
    }
    // Desktop widgets want the artwork as a file; it is written once per track.
    QString artFile(const Track &t) const
    {
        if (t.id != artId_) {
            artId_ = t.id;
            artPath_.clear();
            const QImage image = coverFor(t.path);
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
            const QString file = dir + QStringLiteral("/now-playing-%1.png").arg(t.id);
            if (!image.isNull() && QDir().mkpath(dir)) {
                for (const QString &old : QDir(dir).entryList({QStringLiteral("now-playing-*.png")}, QDir::Files))
                    QFile::remove(dir + QLatin1Char('/') + old);
                if (image.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(file)) artPath_ = file;
            }
        }
        return artPath_;
    }
    PlaybackController *p_;
    mutable int artId_ = -1;
    mutable QString artPath_;
};

} // namespace

Mpris::Mpris(PlaybackController *playback, QWidget *window) : QObject(window)
{
    new Root(this, window);
    auto *player = new Player(this, playback);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(objectPath, this) || !bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.rootnote")))
        return;
    // Qt does not announce property changes on D-Bus by itself.
    auto announce = [player] {
        QDBusMessage m = QDBusMessage::createSignal(objectPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                    QStringLiteral("PropertiesChanged"));
        m << QStringLiteral("org.mpris.MediaPlayer2.Player")
          << QVariantMap{{QStringLiteral("PlaybackStatus"), player->status()},
                         {QStringLiteral("Metadata"), player->metadata()}}
          << QStringList();
        QDBusConnection::sessionBus().send(m);
    };
    connect(playback, &PlaybackController::currentChanged, this, announce);
    connect(playback, &PlaybackController::stateChanged, this, announce);
}

} // namespace Rootnote

#include "mpris.moc"
