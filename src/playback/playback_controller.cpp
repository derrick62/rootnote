#include "playback/playback_controller.h"

#include <QMediaPlayer>
#include <QAudioOutput>

namespace Rootnote {

PlaybackController::PlaybackController(QObject *parent)
    : QObject(parent)
{
    player_ = new QMediaPlayer(this);
    player_->setAudioOutput(new QAudioOutput(this));
    connect(player_, &QMediaPlayer::positionChanged, this, [this](qint64 position) { emit positionChanged(position, player_->duration()); });
}

void PlaybackController::play() { player_->play(); }
void PlaybackController::pause() { player_->pause(); }
void PlaybackController::stop() { player_->stop(); }
void PlaybackController::setSource(const QUrl &url) { player_->setSource(url); emit trackChanged(url.fileName()); }

} // namespace Rootnote
