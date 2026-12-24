#pragma once

#include "library/music_library.h"

#include <QAudioDevice>
#include <QElapsedTimer>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QVector>
#include <array>

class QTimer;
struct _GstElement;
typedef struct _GstElement GstElement;

namespace Rootnote {

struct EqPreset {
    QString name;
    double preampDb = 0.0;
    std::array<double, 10> bands{};
};

// The single source of truth for what is playing and what plays next.
// Uses dual GStreamer pipelines for real-time 10-band EQ, ReplayGain,
// gapless playback, and equal-power crossfading.
class PlaybackController final : public QObject {
    Q_OBJECT

public:
    enum class Repeat { Off, All, One };
    enum class ReplayGainMode { Off, Track, Album };

    static constexpr int EqBands = 10;

    explicit PlaybackController(QObject *parent = nullptr);
    ~PlaybackController() override;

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

    // Crossfade (0 = off, otherwise seconds)
    void setCrossfadeSeconds(int seconds);
    int crossfadeSeconds() const { return crossfadeSeconds_; }
    bool isCrossfading() const { return fading_; }

    // Gapless playback (active when crossfade == 0)
    void setGaplessEnabled(bool enabled);
    bool isGaplessEnabled() const { return gaplessEnabled_; }

    // ReplayGain
    void setReplayGainMode(ReplayGainMode mode);
    ReplayGainMode replayGainMode() const { return replayGainMode_; }
    void setReplayGainPreampDb(double db);
    double replayGainPreampDb() const { return replayGainPreampDb_; }
    static double replayGainLinear(const Track &track, ReplayGainMode mode, double preampDb = 0.0);

    // 10-band Equalizer (-12..+12 dB)
    static QStringList eqBandLabels();
    static QVector<EqPreset> builtInEqPresets();
    void setEqEnabled(bool enabled);
    bool isEqEnabled() const { return eqEnabled_; }
    void setEqPreampDb(double db);
    double eqPreampDb() const { return eqPreampDb_; }
    void setEqBand(int band, double db);
    void setEqBands(const std::array<double, 10> &bands);
    std::array<double, 10> eqBands() const { return eqBands_; }
    void applyEqPreset(const EqPreset &preset);
    bool hasEqDsp() const;

    void enqueue(const Track &track);
    void playNext(const Track &track);
    void removeQueued(int row);
    void clearQueue();
    void setQueue(const QVector<Track> &queue);

    bool hasTrack() const { return current_.id >= 0; }
    bool isPlaying() const { return playing_; }
    bool isAudioOutputAvailable() const { return audioOutputAvailable_; }
    const Track &current() const { return current_; }
    int currentIndex() const { return onList_ ? index_ : -1; }
    QString contextKey() const { return contextKey_; }
    const QVector<Track> &queue() const { return queue_; }
    bool shuffle() const { return shuffle_; }
    Repeat repeat() const { return repeat_; }
    int volume() const { return volume_; }
    qint64 position() const;
    qint64 duration() const;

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
    struct Deck {
        GstElement *playbin = nullptr;
        GstElement *eq = nullptr;
        GstElement *volume = nullptr;
        GstElement *sink = nullptr;
        Track track;
        qint64 pendingSeek = 0;
        qint64 cachedPos = 0;
        qint64 cachedDur = 0;
        double fadeFactor = 1.0;
        bool playing = false;
        unsigned long aboutToFinishHandler = 0;
    };

    struct NextCandidate {
        bool valid = false;
        bool fromQueue = false;
        bool repeatOne = false;
        int listIndex = -1;
        Track track;
    };

    void initDeck(int deckIndex);
    void destroyDeck(int deckIndex);
    void applyDeckVolume(int deckIndex);
    void applyDeckEq(int deckIndex);
    void applyDeckDevice(int deckIndex);
    void stopDeck(int deckIndex);
    void loadOnDeck(int deckIndex, const Track &track, bool autoplay, qint64 seekPos = 0, double initialFade = 1.0);
    void cancelCrossfade(bool keepActivePlaying);
    void beginCrossfade(const NextCandidate &cand);
    void stepCrossfade();
    void pollDecks();
    void prepareGaplessNext();
    void commitGaplessTransition();
    NextCandidate peekNext() const;
    void commitAdvance(const NextCandidate &cand);

    void handleOutputsChanged();
    void applyOutputChange();
    void load(const Track &track, bool autoplay);
    void playIndex(int index);
    int followingIndex() const;
    void handleEnd();
    void handleError(const QString &message);
    void setPlayingState(bool playing);

    static void onAboutToFinish(GstElement *playbin, void *userData);

    Deck decks_[2];
    int active_ = 0;
    QTimer *pollTimer_ = nullptr;
    QTimer *fadeTimer_ = nullptr;
    QTimer *outputTimer_ = nullptr;
    QElapsedTimer fadeClock_;
    bool fading_ = false;
    int fadeDurationMs_ = 0;
    int outgoing_ = -1;

    QByteArray activeDeviceId_;
    bool audioOutputAvailable_ = true;
    bool pendingOutputLost_ = false;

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
    bool playing_ = false;
    qint64 pendingSeek_ = 0;
    QSet<int> played_;           // shuffle: ids heard this round
    QVector<int> history_;       // list indexes, for Previous

    // Milestone A settings
    int crossfadeSeconds_ = 0;
    bool gaplessEnabled_ = true;
    ReplayGainMode replayGainMode_ = ReplayGainMode::Off;
    double replayGainPreampDb_ = 0.0;
    bool eqEnabled_ = false;
    double eqPreampDb_ = 0.0;
    std::array<double, 10> eqBands_{};

    // Gapless handoff (guarded by gaplessMutex_ for GStreamer streaming thread)
    mutable QMutex gaplessMutex_;
    NextCandidate gaplessCandidate_;
    QByteArray gaplessNextUri_;
    bool gaplessQueued_ = false;
};

} // namespace Rootnote
