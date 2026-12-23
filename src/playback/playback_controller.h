#pragma once

#include "library/music_library.h"

#include <QImage>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <QVector>

class QAudioOutput;
class QMediaPlayer;
class QTimer;

namespace Rootnote {

// The single source of truth for what is playing and what plays next.
class PlaybackController final : public QObject {
    Q_OBJECT

public:
    enum class Repeat { Off, All, One };

    explicit PlaybackController(QObject *parent = nullptr);

    void playFrom(const QVector<Track> &list, int index, const QString &contextKey);
    void restore(const QVector<Track> &list, int index, const QString &contextKey, qint64 position);
    const QVector<Track> &context() const { return context_; }
    void updateContext(const QVector<Track> &list); // after the playing list is edited

    void togglePlay();
    void pause();
    void next();
    void previous();
    void seek(qint64 position);
    void setVolume(int volume);
    void setShuffle(bool on);
    void setRepeat(Repeat mode);

    void enqueue(const Track &track);
    void playNext(const Track &track);
    void removeQueued(int row);
    void clearQueue();
    void setQueue(const QVector<Track> &queue);

    bool hasTrack() const { return current_.id >= 0; }
    bool isPlaying() const;
    bool isAudioOutputAvailable() const { return audioOutputAvailable_; }
    const Track &current() const { return current_; }
    int currentIndex() const { return onList_ ? index_ : -1; }
    QString contextKey() const { return contextKey_; }
    const QVector<Track> &queue() const { return queue_; }
    bool shuffle() const { return shuffle_; }
    Repeat repeat() const { return repeat_; }
    int volume() const { return volume_; }
    qint64 position() const;

signals:
    void currentChanged();
    void queueChanged();
    void modesChanged();
    void positionChanged(qint64 position, qint64 duration);
    void stateChanged(bool playing);
    void artworkChanged(const QImage &artwork);
    void errorOccurred(const QString &message);
    void outputLost(); // the device in use disappeared; playback is paused

private:
    void handleOutputsChanged();
    void applyOutputChange();
    void load(const Track &track, bool autoplay);
    void playIndex(int index);
    int followingIndex();
    void handleEnd();
    void handleError(const QString &message);

    QMediaPlayer *player_ = nullptr;
    QAudioOutput *output_ = nullptr;
    QTimer *outputTimer_ = nullptr;
    QVector<Track> context_, queue_;
    QString contextKey_;
    Track current_;
    int index_ = -1;
    bool onList_ = false;        // false while a queued track plays
    bool shuffle_ = false;
    Repeat repeat_ = Repeat::Off;
    int volume_ = 80;
    int failures_ = 0;
    bool autoplay_ = false;       // a failed load only skips if we meant to play
    bool audioOutputAvailable_ = true;
    bool pendingOutputLost_ = false;
    qint64 pendingSeek_ = 0;
    QSet<int> played_;           // shuffle: ids heard this round
    QVector<int> history_;       // list indexes, for Previous
};

} // namespace Rootnote
