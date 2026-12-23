#include "playback/playback_controller.h"

#include <QMediaPlayer>
#include <QAudioOutput>
#include <QMediaMetaData>

namespace Rootnote {

PlaybackController::PlaybackController(QObject *parent)
    : QObject(parent)
{
    player_ = new QMediaPlayer(this);
    player_->setAudioOutput(new QAudioOutput(this));
    connect(player_, &QMediaPlayer::positionChanged, this, [this](qint64 position) { emit positionChanged(position, player_->duration()); });
    connect(player_, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) { emit stateChanged(state == QMediaPlayer::PlayingState); });
    connect(player_, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) { if (status == QMediaPlayer::EndOfMedia) emit finished(); });
    connect(player_, &QMediaPlayer::metaDataChanged, this, [this] {
        const QVariant value = player_->metaData().value(QMediaMetaData::CoverArtImage);
        if (value.canConvert<QImage>()) emit artworkChanged(value.value<QImage>());
    });
}

void PlaybackController::play() { player_->play(); }
void PlaybackController::pause() { player_->pause(); }
void PlaybackController::stop() { player_->stop(); }
void PlaybackController::setSource(const QUrl &url) { player_->setSource(url); emit trackChanged(url.fileName()); }
void PlaybackController::setVolume(int volume) { player_->audioOutput()->setVolume(volume / 100.0); }
void PlaybackController::seek(qint64 position) { player_->setPosition(position); }

} // namespace Rootnote
