#include "platform/mpris.h"
#include "playback/playback_controller.h"

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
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
    Q_PROPERTY(bool CanSeek READ no)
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
        return {{QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(QStringLiteral("/rootnote/track/%1").arg(t.id)))},
                {QStringLiteral("mpris:length"), qlonglong(t.durationSeconds) * 1000000},
                {QStringLiteral("xesam:title"), t.title},
                {QStringLiteral("xesam:artist"), QStringList{t.artist}},
                {QStringLiteral("xesam:album"), t.album},
                {QStringLiteral("xesam:url"), QUrl::fromLocalFile(t.path).toString()}};
    }
public slots:
    void Next() { p_->next(); }
    void Previous() { p_->previous(); }
    void Pause() { p_->pause(); }
    void PlayPause() { p_->togglePlay(); }
    void Play() { if (!p_->isPlaying()) p_->togglePlay(); }
    void Stop() { p_->pause(); }
private:
    PlaybackController *p_;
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
