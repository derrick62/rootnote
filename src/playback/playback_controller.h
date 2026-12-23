#pragma once

#include <QObject>
#include <QUrl>
#include <QImage>

class QMediaPlayer;

namespace Rootnote {

class PlaybackController final : public QObject {
    Q_OBJECT

public:
    explicit PlaybackController(QObject *parent = nullptr);

    void play();
    void pause();
    void stop();
    void setSource(const QUrl &url);
    void setVolume(int volume);
    void seek(qint64 position);

signals:
    void trackChanged(const QString &title);
    void positionChanged(qint64 position, qint64 duration);
    void stateChanged(bool playing);
    void finished();
    void artworkChanged(const QImage &artwork);

private:
    QMediaPlayer *player_ = nullptr;
};

} // namespace Rootnote
