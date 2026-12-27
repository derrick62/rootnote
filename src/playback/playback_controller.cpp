#include "playback/playback_controller.h"

#include <QAudioDevice>
#include <QMediaDevices>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QTimer>

#include <cmath>
#include <cstdio>
#include <gst/gst.h>
#include <mutex>

namespace Rootnote {
namespace {

constexpr double kPi = 3.14159265358979323846;

void ensureGstInit()
{
    static std::once_flag once;
    std::call_once(once, [] { gst_init(nullptr, nullptr); });
}

QByteArray fileUri(const QString &path)
{
    return QUrl::fromLocalFile(path).toEncoded();
}

} // namespace

PlaybackController::PlaybackController(QObject *parent)
    : QObject(parent),
      pollTimer_(new QTimer(this)),
      fadeTimer_(new QTimer(this)),
      outputTimer_(new QTimer(this))
{
    ensureGstInit();
    initDeck(0);
    initDeck(1);

    const QList<QAudioDevice> outputs = QMediaDevices::audioOutputs();
    audioOutputAvailable_ = !outputs.isEmpty();
    activeDeviceId_ = QMediaDevices::defaultAudioOutput().id();

    outputTimer_->setSingleShot(true);
    outputTimer_->setInterval(250);
    connect(outputTimer_, &QTimer::timeout, this, &PlaybackController::applyOutputChange);

    auto *devices = new QMediaDevices(this);
    connect(devices, &QMediaDevices::audioOutputsChanged, this,
            &PlaybackController::handleOutputsChanged, Qt::QueuedConnection);

    pollTimer_->setInterval(40);
    connect(pollTimer_, &QTimer::timeout, this, &PlaybackController::pollDecks);
    pollTimer_->start();

    fadeTimer_->setInterval(35);
    connect(fadeTimer_, &QTimer::timeout, this, &PlaybackController::stepCrossfade);
}

PlaybackController::~PlaybackController()
{
    pollTimer_->stop();
    fadeTimer_->stop();
    destroyDeck(0);
    destroyDeck(1);
}

void PlaybackController::initDeck(int deckIndex)
{
    Deck &d = decks_[deckIndex];
    d.playbin = gst_element_factory_make("playbin", nullptr);
    if (!d.playbin) return;

    // Audio only (0x02) + soft volume (0x10); never open a video window.
    g_object_set(d.playbin, "flags", 0x00000002 | 0x00000010, nullptr);

    GstElement *bin = gst_bin_new(nullptr);
    GstElement *convert = gst_element_factory_make("audioconvert", nullptr);
    GstElement *resample = gst_element_factory_make("audioresample", nullptr);
    d.eq = gst_element_factory_make("equalizer-10bands", nullptr);
    d.volume = gst_element_factory_make("volume", nullptr);

    const bool offscreen = qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen");
    if (offscreen) {
        d.sink = gst_element_factory_make("fakesink", nullptr);
        if (d.sink) g_object_set(d.sink, "sync", TRUE, nullptr);
    } else {
#ifdef Q_OS_WIN
        d.sink = gst_element_factory_make("wasapi2sink", nullptr);
        if (!d.sink) d.sink = gst_element_factory_make("wasapisink", nullptr);
        if (!d.sink) d.sink = gst_element_factory_make("directsoundsink", nullptr);
#else
        d.sink = gst_element_factory_make("pulsesink", nullptr);
#endif
        if (!d.sink) d.sink = gst_element_factory_make("autoaudiosink", nullptr);
        if (!d.sink) d.sink = gst_element_factory_make("fakesink", nullptr);
    }

    if (bin && convert && resample && d.volume && d.sink) {
        gst_bin_add_many(GST_BIN(bin), convert, resample, d.volume, d.sink, nullptr);
        if (d.eq) {
            gst_bin_add(GST_BIN(bin), d.eq);
            gst_element_link_many(convert, resample, d.eq, d.volume, d.sink, nullptr);
        } else {
            gst_element_link_many(convert, resample, d.volume, d.sink, nullptr);
        }
        GstPad *pad = gst_element_get_static_pad(convert, "sink");
        gst_element_add_pad(bin, gst_ghost_pad_new("sink", pad));
        gst_object_unref(pad);
        g_object_set(d.playbin, "audio-sink", bin, nullptr);
    }

    d.aboutToFinishHandler = g_signal_connect(d.playbin, "about-to-finish",
                                              G_CALLBACK(&PlaybackController::onAboutToFinish), this);
    applyDeckDevice(deckIndex);
    applyDeckEq(deckIndex);
    applyDeckVolume(deckIndex);
}

void PlaybackController::destroyDeck(int deckIndex)
{
    Deck &d = decks_[deckIndex];
    if (!d.playbin) return;
    if (d.aboutToFinishHandler) {
        g_signal_handler_disconnect(d.playbin, d.aboutToFinishHandler);
        d.aboutToFinishHandler = 0;
    }
    gst_element_set_state(d.playbin, GST_STATE_NULL);
    gst_object_unref(d.playbin);
    d.playbin = nullptr;
    d.eq = nullptr;
    d.volume = nullptr;
    d.sink = nullptr;
}

void PlaybackController::applyDeckVolume(int deckIndex)
{
    Deck &d = decks_[deckIndex];
    if (!d.volume) return;
    const double master = volume_ / 100.0;
    const double rg = replayGainLinear(d.track, replayGainMode_, replayGainPreampDb_);
    const double eqPre = eqEnabled_ ? std::pow(10.0, eqPreampDb_ / 20.0) : 1.0;
    const double gain = qBound(0.0, master * d.fadeFactor * rg * eqPre, 4.0);
    g_object_set(d.volume, "volume", gain, nullptr);
}

void PlaybackController::applyDeckEq(int deckIndex)
{
    Deck &d = decks_[deckIndex];
    if (!d.eq) return;
    for (int i = 0; i < EqBands; ++i) {
        char prop[8];
        std::snprintf(prop, sizeof(prop), "band%d", i);
        g_object_set(d.eq, prop, eqEnabled_ ? eqBands_[i] : 0.0, nullptr);
    }
}

void PlaybackController::applyDeckDevice(int deckIndex)
{
#ifdef Q_OS_LINUX
    Deck &d = decks_[deckIndex];
    if (!d.sink) return;
    if (!g_object_class_find_property(G_OBJECT_GET_CLASS(d.sink), "device")) return;
    const QAudioDevice preferred = QMediaDevices::defaultAudioOutput();
    const QByteArray target = !preferred.isNull() ? preferred.id() : activeDeviceId_;
    if (!target.isEmpty()) {
        activeDeviceId_ = target;
        g_object_set(d.sink, "device", target.constData(), nullptr);
    }
#else
    Q_UNUSED(deckIndex);
#endif
}

void PlaybackController::stopDeck(int deckIndex)
{
    Deck &d = decks_[deckIndex];
    if (d.playbin) gst_element_set_state(d.playbin, GST_STATE_NULL);
    d.playing = false;
    d.pendingSeek = 0;
    d.cachedPos = 0;
    d.cachedDur = 0;
    d.fadeFactor = 1.0;
    applyDeckVolume(deckIndex);
}

void PlaybackController::loadOnDeck(int deckIndex, const Track &track, bool autoplay, qint64 seekPos, double initialFade)
{
    Deck &d = decks_[deckIndex];
    if (!d.playbin) return;
    gst_element_set_state(d.playbin, GST_STATE_NULL);
    d.track = track;
    d.pendingSeek = seekPos;
    d.cachedPos = seekPos;
    d.cachedDur = qint64(track.durationSeconds) * 1000;
    d.fadeFactor = initialFade;
    d.playing = autoplay;
    applyDeckDevice(deckIndex);
    applyDeckEq(deckIndex);
    applyDeckVolume(deckIndex);

    const QByteArray uri = fileUri(track.path);
    g_object_set(d.playbin, "uri", uri.constData(), nullptr);
    gst_element_set_state(d.playbin, autoplay ? GST_STATE_PLAYING : GST_STATE_PAUSED);
}

void PlaybackController::setPlayingState(bool playing)
{
    if (playing_ == playing) return;
    playing_ = playing;
    emit stateChanged(playing_);
}

qint64 PlaybackController::position() const
{
    if (pendingSeek_ > 0) return pendingSeek_;
    const Deck &d = decks_[active_];
    if (d.pendingSeek > 0) return d.pendingSeek;
    return d.cachedPos;
}

qint64 PlaybackController::duration() const
{
    const Deck &d = decks_[active_];
    return d.cachedDur > 0 ? d.cachedDur : qint64(current_.durationSeconds) * 1000;
}

// --- ReplayGain ---

double PlaybackController::replayGainLinear(const Track &track, ReplayGainMode mode, double preampDb)
{
    if (mode == ReplayGainMode::Off) return 1.0;
    bool hasGain = false;
    double gainDb = 0.0;
    double peak = 1.0;
    if (mode == ReplayGainMode::Album && track.hasAlbumGain) {
        hasGain = true;
        gainDb = track.albumGainDb;
        peak = track.albumPeak;
    } else if (track.hasTrackGain) {
        hasGain = true;
        gainDb = track.trackGainDb;
        peak = track.trackPeak;
    }
    const double totalDb = (hasGain ? gainDb : 0.0) + preampDb;
    double linear = std::pow(10.0, totalDb / 20.0);
    // Peak-clipping prevention: never let peak * gain exceed 1.0.
    if (hasGain && peak > 0.0 && linear * peak > 1.0)
        linear = 1.0 / peak;
    return qBound(0.0, linear, 4.0);
}

void PlaybackController::setReplayGainMode(ReplayGainMode mode)
{
    if (replayGainMode_ == mode) return;
    replayGainMode_ = mode;
    applyDeckVolume(0);
    applyDeckVolume(1);
    emit modesChanged();
}

void PlaybackController::setReplayGainPreampDb(double db)
{
    replayGainPreampDb_ = qBound(-12.0, db, 12.0);
    applyDeckVolume(0);
    applyDeckVolume(1);
}

// --- Equalizer ---

QStringList PlaybackController::eqBandLabels()
{
    return {QStringLiteral("31 Hz"), QStringLiteral("62 Hz"), QStringLiteral("125 Hz"),
            QStringLiteral("250 Hz"), QStringLiteral("500 Hz"), QStringLiteral("1 kHz"),
            QStringLiteral("2 kHz"), QStringLiteral("4 kHz"), QStringLiteral("8 kHz"),
            QStringLiteral("16 kHz")};
}

QVector<EqPreset> PlaybackController::builtInEqPresets()
{
    return {
        {QStringLiteral("Flat"),        0.0, { 0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0}},
        {QStringLiteral("Bass Boost"), -6.0, { 6.0,  5.0,  3.5,  1.5,  0.0,  0.0,  0.0,  0.5,  1.0,  1.5}},
        {QStringLiteral("Vocal"),      -4.0, {-2.0, -1.5, -0.5,  1.5,  3.5,  4.0,  3.0,  1.5,  0.0, -1.0}},
        {QStringLiteral("Acoustic"),   -3.0, { 2.5,  2.0,  1.0,  0.5,  1.5,  1.5,  2.5,  3.0,  2.5,  1.5}},
        {QStringLiteral("Electronic"), -4.5, { 4.5,  3.5,  1.0,  0.0, -1.5,  1.0,  1.5,  3.0,  4.0,  4.5}},
        {QStringLiteral("Rock"),       -4.0, { 4.0,  3.0,  1.5, -0.5, -1.5,  0.5,  2.5,  3.5,  4.0,  3.5}},
        {QStringLiteral("Classical"),  -3.5, { 3.0,  2.5,  1.5,  0.5,  0.0,  0.0,  0.5,  2.0,  3.0,  3.5}},
        {QStringLiteral("Late Night"), -2.5, {-2.0, -1.0,  1.0,  2.0,  2.5,  2.0,  1.0,  0.0, -1.5, -2.5}},
    };
}

void PlaybackController::setEqEnabled(bool enabled)
{
    if (eqEnabled_ == enabled) return;
    eqEnabled_ = enabled;
    applyDeckEq(0);
    applyDeckEq(1);
    applyDeckVolume(0);
    applyDeckVolume(1);
    emit modesChanged();
}

void PlaybackController::setEqPreampDb(double db)
{
    eqPreampDb_ = qBound(-12.0, db, 12.0);
    applyDeckVolume(0);
    applyDeckVolume(1);
}

void PlaybackController::setEqBand(int band, double db)
{
    if (band < 0 || band >= EqBands) return;
    eqBands_[band] = qBound(-12.0, db, 12.0);
    applyDeckEq(0);
    applyDeckEq(1);
}

void PlaybackController::setEqBands(const std::array<double, 10> &bands)
{
    for (int i = 0; i < EqBands; ++i) eqBands_[i] = qBound(-12.0, bands[i], 12.0);
    applyDeckEq(0);
    applyDeckEq(1);
}

void PlaybackController::applyEqPreset(const EqPreset &preset)
{
    eqPreampDb_ = qBound(-12.0, preset.preampDb, 12.0);
    for (int i = 0; i < EqBands; ++i) eqBands_[i] = qBound(-12.0, preset.bands[i], 12.0);
    applyDeckEq(0);
    applyDeckEq(1);
    applyDeckVolume(0);
    applyDeckVolume(1);
}

bool PlaybackController::hasEqDsp() const
{
    return decks_[0].eq != nullptr && decks_[1].eq != nullptr;
}

// --- Crossfade & Gapless ---

void PlaybackController::setCrossfadeSeconds(int seconds)
{
    crossfadeSeconds_ = qBound(0, seconds, 12);
    prepareGaplessNext();
    emit modesChanged();
}

void PlaybackController::setGaplessEnabled(bool enabled)
{
    gaplessEnabled_ = enabled;
    prepareGaplessNext();
    emit modesChanged();
}

void PlaybackController::cancelCrossfade(bool keepActivePlaying)
{
    if (!fading_) return;
    fadeTimer_->stop();
    fading_ = false;
    if (outgoing_ >= 0 && outgoing_ != active_) stopDeck(outgoing_);
    outgoing_ = -1;
    decks_[active_].fadeFactor = 1.0;
    applyDeckVolume(active_);
    if (!keepActivePlaying && decks_[active_].playbin)
        gst_element_set_state(decks_[active_].playbin, GST_STATE_PAUSED);
}

void PlaybackController::beginCrossfade(const NextCandidate &cand)
{
    if (!cand.valid) return;
    outgoing_ = active_;
    active_ = 1 - active_;

    commitAdvance(cand);

    const qint64 remaining = qMax<qint64>(200, decks_[outgoing_].cachedDur - decks_[outgoing_].cachedPos);
    fadeDurationMs_ = int(qMin<qint64>(qint64(crossfadeSeconds_) * 1000, remaining));
    fading_ = true;
    fadeClock_.start();

    loadOnDeck(active_, current_, true, 0, 0.0);
    autoplay_ = true;
    setPlayingState(true);
    fadeTimer_->start();
    prepareGaplessNext();
}

void PlaybackController::stepCrossfade()
{
    if (!fading_) {
        fadeTimer_->stop();
        return;
    }
    const double t = fadeDurationMs_ > 0 ? qBound(0.0, double(fadeClock_.elapsed()) / fadeDurationMs_, 1.0) : 1.0;
    // Equal-power crossfade curve prevents a volume dip at the midpoint.
    const double outGain = std::cos(t * kPi * 0.5);
    const double inGain = std::sin(t * kPi * 0.5);

    if (outgoing_ >= 0) {
        decks_[outgoing_].fadeFactor = outGain;
        applyDeckVolume(outgoing_);
    }
    decks_[active_].fadeFactor = inGain;
    applyDeckVolume(active_);

    if (t >= 1.0) {
        fadeTimer_->stop();
        fading_ = false;
        if (outgoing_ >= 0 && outgoing_ != active_) stopDeck(outgoing_);
        outgoing_ = -1;
        decks_[active_].fadeFactor = 1.0;
        applyDeckVolume(active_);
    }
}

void PlaybackController::onAboutToFinish(GstElement *playbin, void *userData)
{
    auto *self = static_cast<PlaybackController *>(userData);
    QMutexLocker lock(&self->gaplessMutex_);
    if (playbin != self->decks_[self->active_].playbin) return;
    if (!self->gaplessEnabled_ || self->crossfadeSeconds_ > 0) return;
    if (self->gaplessNextUri_.isEmpty() || !self->gaplessCandidate_.valid) return;

    g_object_set(playbin, "uri", self->gaplessNextUri_.constData(), nullptr);
    self->gaplessQueued_ = true;
}

void PlaybackController::prepareGaplessNext()
{
    QMutexLocker lock(&gaplessMutex_);
    gaplessQueued_ = false;
    gaplessCandidate_ = {};
    gaplessNextUri_.clear();
    if (!gaplessEnabled_ || crossfadeSeconds_ > 0 || !hasTrack()) return;

    const NextCandidate cand = peekNext();
    if (!cand.valid) return;
    gaplessCandidate_ = cand;
    gaplessNextUri_ = fileUri(cand.track.path);
}

void PlaybackController::commitGaplessTransition()
{
    NextCandidate cand;
    {
        QMutexLocker lock(&gaplessMutex_);
        if (!gaplessQueued_ || !gaplessCandidate_.valid) return;
        cand = gaplessCandidate_;
        gaplessQueued_ = false;
    }
    commitAdvance(cand);
    decks_[active_].track = current_;
    decks_[active_].cachedPos = 0;
    decks_[active_].cachedDur = qint64(current_.durationSeconds) * 1000;
    applyDeckVolume(active_);
    prepareGaplessNext();
}

void PlaybackController::pollDecks()
{
    for (int i = 0; i < 2; ++i) {
        Deck &d = decks_[i];
        if (!d.playbin) continue;
        GstBus *bus = gst_element_get_bus(d.playbin);
        if (!bus) continue;
        while (GstMessage *msg = gst_bus_pop(bus)) {
            switch (GST_MESSAGE_TYPE(msg)) {
            case GST_MESSAGE_ERROR: {
                GError *err = nullptr;
                gst_message_parse_error(msg, &err, nullptr);
                const QString message = err ? QString::fromUtf8(err->message) : tr("Playback error");
                if (err) g_error_free(err);
                stopDeck(i);
                if (i == active_) {
                    setPlayingState(false);
                    handleError(message);
                }
                break;
            }
            case GST_MESSAGE_EOS:
                if (i == active_) {
                    handleEnd();
                } else if (i == outgoing_) {
                    stopDeck(i);
                }
                break;
            case GST_MESSAGE_ASYNC_DONE:
                if (d.pendingSeek > 0) {
                    gst_element_seek_simple(d.playbin, GST_FORMAT_TIME,
                                            GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT),
                                            d.pendingSeek * GST_MSECOND);
                    d.pendingSeek = 0;
                }
                if (d.playing) failures_ = 0;
                break;
            case GST_MESSAGE_STREAM_START:
                if (i == active_) commitGaplessTransition();
                break;
            default:
                break;
            }
            gst_message_unref(msg);
        }
        gst_object_unref(bus);
    }

    // Update position/duration for active deck and check crossfade trigger.
    Deck &a = decks_[active_];
    if (!a.playbin || !hasTrack()) return;

    gint64 posNs = 0, durNs = 0;
    const bool hasPos = gst_element_query_position(a.playbin, GST_FORMAT_TIME, &posNs);
    const bool hasDur = gst_element_query_duration(a.playbin, GST_FORMAT_TIME, &durNs);
    const qint64 posMs = hasPos && posNs >= 0 ? posNs / GST_MSECOND : a.cachedPos;
    const qint64 durMs = hasDur && durNs > 0 ? durNs / GST_MSECOND : a.cachedDur;

    if (posMs != a.cachedPos || durMs != a.cachedDur) {
        a.cachedPos = posMs;
        a.cachedDur = durMs;
        emit positionChanged(posMs, durMs);
    }

    if (playing_ && !fading_ && crossfadeSeconds_ > 0 && durMs > 0) {
        const qint64 fadeMs = qint64(crossfadeSeconds_) * 1000;
        // Short-track guard: do not crossfade tracks shorter than 2 * crossfade.
        if (durMs >= 2 * fadeMs && posMs > 0 && (durMs - posMs) <= fadeMs) {
            const NextCandidate cand = peekNext();
            if (cand.valid) beginCrossfade(cand);
        }
    }
}

// --- Audio output disconnect monitoring ---

void PlaybackController::handleOutputsChanged()
{
    const QList<QAudioDevice> outputs = QMediaDevices::audioOutputs();
    bool present = false;
    for (const QAudioDevice &device : outputs)
        if (device.id() == activeDeviceId_) present = true;

    if (audioOutputAvailable_ && !activeDeviceId_.isEmpty() && !present) {
        pendingOutputLost_ = true;
        pause();
    }
    outputTimer_->start();
}

void PlaybackController::applyOutputChange()
{
    const QList<QAudioDevice> outputs = QMediaDevices::audioOutputs();
    const QAudioDevice preferred = QMediaDevices::defaultAudioOutput();
    bool present = false;
    for (const QAudioDevice &device : outputs)
        if (device.id() == activeDeviceId_) present = true;

    const bool lost = pendingOutputLost_ || (audioOutputAvailable_ && !activeDeviceId_.isEmpty() && !present);
    pendingOutputLost_ = false;
    audioOutputAvailable_ = !outputs.isEmpty() && !preferred.isNull();
    if (!preferred.isNull()) activeDeviceId_ = preferred.id();

    if (lost) {
        pause();
        applyDeckDevice(0);
        applyDeckDevice(1);
        emit outputLost();
    } else if (!preferred.isNull()) {
        applyDeckDevice(0);
        applyDeckDevice(1);
    }
}

// --- Core playback control ---

void PlaybackController::load(const Track &track, bool autoplay)
{
    cancelCrossfade(false);
    stopDeck(1 - active_);
    current_ = track;
    autoplay_ = autoplay;
    pendingSeek_ = 0;
    loadOnDeck(active_, track, autoplay, 0, 1.0);
    setPlayingState(autoplay);
    emit currentChanged();
    prepareGaplessNext();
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
    cancelCrossfade(false);
    stopDeck(1 - active_);
    context_ = list;
    contextKey_ = contextKey;
    index_ = index;
    onList_ = true;
    played_.insert(list.at(index).id);
    current_ = list.at(index);
    autoplay_ = false;
    pendingSeek_ = position;
    loadOnDeck(active_, current_, false, position, 1.0);
    setPlayingState(false);
    emit currentChanged();
    prepareGaplessNext();
}

void PlaybackController::updateContext(const QVector<Track> &list)
{
    // While a queued track plays, hold on to the list's own place instead.
    const int anchor = onList_ || index_ < 0 || index_ >= context_.size() ? current_.id : context_.at(index_).id;
    context_ = list;
    history_.clear();
    if (current_.id < 0) return;
    int best = -1;
    for (int i = 0; i < list.size(); ++i)
        if (list.at(i).id == anchor && (best < 0 || qAbs(i - index_) < qAbs(best - index_))) best = i;
    if (best >= 0) {
        index_ = best;
    } else {
        index_ = qMin(index_, int(list.size())) - 1;
        onList_ = false;
    }
    prepareGaplessNext();
}

int PlaybackController::followingIndex() const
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
        for (int i = 0; i < context_.size(); ++i)
            if (i != index_ || context_.size() == 1) remaining << i;
    }
    if (remaining.isEmpty()) return -1;
    return remaining.at(QRandomGenerator::global()->bounded(int(remaining.size())));
}

PlaybackController::NextCandidate PlaybackController::peekNext() const
{
    NextCandidate c;
    if (repeat_ == Repeat::One && queue_.isEmpty() && hasTrack()) {
        c.valid = true;
        c.repeatOne = true;
        c.track = current_;
        return c;
    }
    if (!queue_.isEmpty()) {
        c.valid = true;
        c.fromQueue = true;
        c.track = queue_.first();
        return c;
    }
    const int idx = followingIndex();
    if (idx >= 0 && idx < context_.size()) {
        c.valid = true;
        c.listIndex = idx;
        c.track = context_.at(idx);
    }
    return c;
}

void PlaybackController::commitAdvance(const NextCandidate &cand)
{
    if (!cand.valid) return;
    if (cand.repeatOne) {
        emit currentChanged();
        return;
    }
    if (cand.fromQueue) {
        if (!queue_.isEmpty()) queue_.takeFirst();
        onList_ = false;
        current_ = cand.track;
        emit queueChanged();
        emit currentChanged();
        return;
    }
    if (index_ >= 0) history_ << index_;
    if (shuffle_) {
        bool anyUnplayed = false;
        for (const Track &t : context_)
            if (!played_.contains(t.id)) { anyUnplayed = true; break; }
        if (!anyUnplayed) played_.clear();
    }
    index_ = cand.listIndex;
    onList_ = true;
    current_ = cand.track;
    played_.insert(current_.id);
    emit currentChanged();
}

void PlaybackController::next()
{
    cancelCrossfade(false);
    if (!queue_.isEmpty()) {
        const Track track = queue_.takeFirst();
        onList_ = false;
        emit queueChanged();
        load(track, true);
        return;
    }
    if (shuffle_) {
        bool anyUnplayed = false;
        for (const Track &t : context_)
            if (!played_.contains(t.id)) { anyUnplayed = true; break; }
        if (!anyUnplayed && repeat_ == Repeat::All) played_.clear();
    }
    const int following = followingIndex();
    if (following < 0) {
        stopDeck(active_);
        setPlayingState(false);
        return;
    }
    if (index_ >= 0) history_ << index_;
    playIndex(following);
}

void PlaybackController::previous()
{
    if (!hasTrack()) return;
    cancelCrossfade(false);
    if (position() > 3000) {
        seek(0);
        return;
    }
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
    else seek(0);
}

void PlaybackController::handleEnd()
{
    if (repeat_ == Repeat::One && queue_.isEmpty()) {
        seek(0);
        if (decks_[active_].playbin) gst_element_set_state(decks_[active_].playbin, GST_STATE_PLAYING);
        decks_[active_].playing = true;
        setPlayingState(true);
    } else {
        next();
    }
}

void PlaybackController::handleError(const QString &message)
{
    if (!audioOutputAvailable_) {
        emit errorOccurred(tr("Audio output unavailable — playback paused"));
        return;
    }
    emit errorOccurred(tr("Cannot play %1: %2").arg(current_.title, message));
    if (!autoplay_) return;
    if (++failures_ <= context_.size() + queue_.size() && failures_ < 20) next();
    else {
        stopDeck(active_);
        setPlayingState(false);
    }
}

void PlaybackController::togglePlay()
{
    if (!hasTrack()) {
        if (!queue_.isEmpty()) next();
        return;
    }
    if (!audioOutputAvailable_) {
        emit errorOccurred(tr("Audio output unavailable — playback paused"));
        return;
    }
    autoplay_ = !isPlaying();
    Deck &a = decks_[active_];
    if (autoplay_) {
        if (pendingSeek_ > 0) {
            a.pendingSeek = pendingSeek_;
            pendingSeek_ = 0;
        }
        if (a.playbin) gst_element_set_state(a.playbin, GST_STATE_PLAYING);
        a.playing = true;
        if (fading_ && outgoing_ >= 0 && decks_[outgoing_].playbin) {
            gst_element_set_state(decks_[outgoing_].playbin, GST_STATE_PLAYING);
            fadeTimer_->start();
        }
        setPlayingState(true);
    } else {
        pause();
    }
}

void PlaybackController::pause()
{
    autoplay_ = false;
    fadeTimer_->stop();
    for (int i = 0; i < 2; ++i) {
        if (decks_[i].playbin && decks_[i].playing) {
            gst_element_set_state(decks_[i].playbin, GST_STATE_PAUSED);
            decks_[i].playing = false;
        }
    }
    setPlayingState(false);
}

void PlaybackController::seek(qint64 position)
{
    cancelCrossfade(isPlaying());
    pendingSeek_ = 0;
    Deck &a = decks_[active_];
    a.cachedPos = position;
    if (a.playbin) {
        if (!gst_element_seek_simple(a.playbin, GST_FORMAT_TIME,
                                     GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT),
                                     position * GST_MSECOND)) {
            a.pendingSeek = position;
        }
    }
    emit positionChanged(position, duration());
}

void PlaybackController::setVolume(int volume)
{
    volume_ = qBound(0, volume, 100);
    applyDeckVolume(0);
    applyDeckVolume(1);
}

void PlaybackController::setShuffle(bool on)
{
    shuffle_ = on;
    played_.clear();
    if (hasTrack()) played_.insert(current_.id);
    prepareGaplessNext();
    emit modesChanged();
}

void PlaybackController::setRepeat(Repeat mode)
{
    repeat_ = mode;
    prepareGaplessNext();
    emit modesChanged();
}

void PlaybackController::enqueue(const Track &track) { queue_ << track; prepareGaplessNext(); emit queueChanged(); }
void PlaybackController::playNext(const Track &track) { queue_.prepend(track); prepareGaplessNext(); emit queueChanged(); }
void PlaybackController::clearQueue() { queue_.clear(); prepareGaplessNext(); emit queueChanged(); }
void PlaybackController::setQueue(const QVector<Track> &queue) { queue_ = queue; prepareGaplessNext(); emit queueChanged(); }

void PlaybackController::removeQueued(int row)
{
    if (row < 0 || row >= queue_.size()) return;
    queue_.removeAt(row);
    prepareGaplessNext();
    emit queueChanged();
}

} // namespace Rootnote
