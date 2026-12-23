#include "playback/playback_controller.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QRandomGenerator>

namespace Rootnote {

PlaybackController::PlaybackController(QObject *parent)
    : QObject(parent), player_(new QMediaPlayer(this)), output_(new QAudioOutput(this))
{
    player_->setAudioOutput(output_);
    audioOutputAvailable_ = !QMediaDevices::audioOutputs().isEmpty();
    auto *devices = new QMediaDevices(this);
    connect(devices, &QMediaDevices::audioOutputsChanged, this, &PlaybackController::handleOutputsChanged);
    output_->setVolume(volume_ / 100.0f);

    connect(player_, &QMediaPlayer::positionChanged, this,
            [this](qint64 position) { emit positionChanged(position, player_->duration()); });
    connect(player_, &QMediaPlayer::durationChanged, this,
            [this](qint64 duration) { emit positionChanged(player_->position(), duration); });
    connect(player_, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) {
        emit stateChanged(state == QMediaPlayer::PlayingState);
    });
    connect(player_, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
            if (pendingSeek_ > 0) {
                player_->setPosition(pendingSeek_);
                pendingSeek_ = 0;
            }
            if (player_->playbackState() == QMediaPlayer::PlayingState) failures_ = 0;
        }
        // Deferred: changing the source inside this signal is unreliable.
        if (status == QMediaPlayer::EndOfMedia)
            QMetaObject::invokeMethod(this, [this] { handleEnd(); }, Qt::QueuedConnection);
    });
    connect(player_, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &message) {
        QMetaObject::invokeMethod(this, [this, message] { handleError(message); }, Qt::QueuedConnection);
    });
    connect(player_, &QMediaPlayer::metaDataChanged, this, [this] {
        QVariant value = player_->metaData().value(QMediaMetaData::CoverArtImage);
        if (!value.isValid()) value = player_->metaData().value(QMediaMetaData::ThumbnailImage);
        const QImage image = value.value<QImage>();
        if (!image.isNull()) emit artworkChanged(image);
    });
}

bool PlaybackController::isPlaying() const { return player_->playbackState() == QMediaPlayer::PlayingState; }
qint64 PlaybackController::position() const { return pendingSeek_ > 0 ? pendingSeek_ : player_->position(); }

void PlaybackController::handleOutputsChanged()
{
    const QList<QAudioDevice> outputs = QMediaDevices::audioOutputs();
    const QByteArray inUse = output_->device().id();
    bool present = false;
    for (const QAudioDevice &device : outputs)
        if (device.id() == inUse) present = true;

    // Only losing the device we are playing on pauses. Plugging one in does not.
    const bool lost = audioOutputAvailable_ && !present;
    if (lost) pause(); // before moving, so nothing plays on the speakers
    audioOutputAvailable_ = !outputs.isEmpty();

    // Follow the system default, so Play uses a device that exists.
    const QAudioDevice preferred = QMediaDevices::defaultAudioOutput();
    if (!preferred.isNull() && preferred.id() != inUse) output_->setDevice(preferred);
    if (lost) emit outputLost();
}

void PlaybackController::load(const Track &track, bool autoplay)
{
    current_ = track;
    autoplay_ = autoplay;
    pendingSeek_ = 0;
    const QUrl url = QUrl::fromLocalFile(track.path);
    if (player_->source() == url) player_->setPosition(0); // Qt ignores an identical source
    else player_->setSource(url);
    emit currentChanged();
    if (autoplay) player_->play();
}

void PlaybackController::playIndex(int index)
{
    index_ = index;
    onList_ = true;
    played_.insert(context_.at(index).id);
    load(context_.at(index), true);
}

void PlaybackController::playFrom(const QVector<Track> &list, int index, const QString &contextKey)
{
    if (index < 0 || index >= list.size()) return;
    context_ = list;
    contextKey_ = contextKey;
    played_.clear();
    history_.clear();
    failures_ = 0;
    playIndex(index);
}

void PlaybackController::restore(const QVector<Track> &list, int index, const QString &contextKey, qint64 position)
{
    if (index < 0 || index >= list.size()) return;
    context_ = list;
    contextKey_ = contextKey;
    index_ = index;
    onList_ = true;
    played_.insert(list.at(index).id);
    load(list.at(index), false);
    pendingSeek_ = position;
}

void PlaybackController::updateContext(const QVector<Track> &list)
{
    // While a queued track plays, hold on to the list's own place instead.
    const int anchor = onList_ || index_ < 0 || index_ >= context_.size() ? current_.id : context_.at(index_).id;
    context_ = list;
    history_.clear();
    if (current_.id < 0) return;
    // Find that track again, preferring the copy nearest its old row.
    int best = -1;
    for (int i = 0; i < list.size(); ++i)
        if (list.at(i).id == anchor && (best < 0 || qAbs(i - index_) < qAbs(best - index_))) best = i;
    if (best >= 0) {
        index_ = best;
    } else {
        // It was removed: carry on with whatever moved into its place.
        index_ = qMin(index_, int(list.size())) - 1;
        onList_ = false;
    }
}

int PlaybackController::followingIndex()
{
    if (context_.isEmpty()) return -1;
    if (!shuffle_) {
        if (index_ + 1 < context_.size()) return index_ + 1;
        return repeat_ == Repeat::All ? 0 : -1;
    }
    QVector<int> remaining;
    for (int i = 0; i < context_.size(); ++i)
        if (!played_.contains(context_.at(i).id)) remaining << i;
    if (remaining.isEmpty()) {
        if (repeat_ != Repeat::All) return -1;
        played_.clear();
        for (int i = 0; i < context_.size(); ++i)
            if (i != index_ || context_.size() == 1) remaining << i;
    }
    return remaining.at(QRandomGenerator::global()->bounded(int(remaining.size())));
}

void PlaybackController::next()
{
    if (!queue_.isEmpty()) {
        const Track track = queue_.takeFirst();
        onList_ = false;
        emit queueChanged();
        load(track, true);
        return;
    }
    const int following = followingIndex();
    if (following < 0) {
        player_->stop();
        return;
    }
    if (index_ >= 0) history_ << index_;
    playIndex(following);
}

void PlaybackController::previous()
{
    if (!hasTrack()) return;
    if (player_->position() > 3000) {
        player_->setPosition(0);
        return;
    }
    // Coming back from a queued track returns to the list's last track.
    if (!onList_ && index_ >= 0 && index_ < context_.size()) {
        playIndex(index_);
        return;
    }
    if (!history_.isEmpty()) {
        const int back = history_.takeLast();
        if (back < context_.size()) {
            playIndex(back);
            return;
        }
    }
    if (!shuffle_ && index_ > 0) playIndex(index_ - 1);
    else player_->setPosition(0);
}

void PlaybackController::handleEnd()
{
    if (repeat_ == Repeat::One && queue_.isEmpty()) { // queued tracks go first
        player_->setPosition(0);
        player_->play();
    } else {
        next();
    }
}

void PlaybackController::handleError(const QString &message)
{
    if (!audioOutputAvailable_) {
        // Output loss is not a bad media file. Keep the current item and its
        // position so a replacement device can be selected without skipping.
        emit errorOccurred(tr("Audio output unavailable — playback paused"));
        return;
    }
    emit errorOccurred(tr("Cannot play %1: %2").arg(current_.title, message));
    if (!autoplay_) return;
    // Skip bad files, but give up if nothing in the list will play.
    if (++failures_ <= context_.size() + queue_.size() && failures_ < 20) next();
    else player_->stop();
}

void PlaybackController::togglePlay()
{
    if (!hasTrack()) {
        if (!queue_.isEmpty()) next();
        return;
    }
    autoplay_ = !isPlaying();
    if (autoplay_) player_->play();
    else player_->pause();
}

void PlaybackController::pause()
{
    autoplay_ = false; // a late device error must not skip to the next track
    player_->pause();
}
void PlaybackController::seek(qint64 position) { pendingSeek_ = 0; player_->setPosition(position); }

void PlaybackController::setVolume(int volume)
{
    volume_ = qBound(0, volume, 100);
    output_->setVolume(volume_ / 100.0f);
}

void PlaybackController::setShuffle(bool on)
{
    shuffle_ = on;
    played_.clear();
    if (hasTrack()) played_.insert(current_.id);
    emit modesChanged();
}

void PlaybackController::setRepeat(Repeat mode)
{
    repeat_ = mode;
    emit modesChanged();
}

void PlaybackController::enqueue(const Track &track) { queue_ << track; emit queueChanged(); }
void PlaybackController::playNext(const Track &track) { queue_.prepend(track); emit queueChanged(); }
void PlaybackController::clearQueue() { queue_.clear(); emit queueChanged(); }
void PlaybackController::setQueue(const QVector<Track> &queue) { queue_ = queue; emit queueChanged(); }

void PlaybackController::removeQueued(int row)
{
    if (row < 0 || row >= queue_.size()) return;
    queue_.removeAt(row);
    emit queueChanged();
}

} // namespace Rootnote
