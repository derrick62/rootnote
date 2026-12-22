#pragma once

#include <QObject>
#include <QUrl>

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

signals:
    void trackChanged(const QString &title);
    void positionChanged(qint64 position, qint64 duration);

private:
    QMediaPlayer *player_ = nullptr;
};

} // namespace Rootnote
