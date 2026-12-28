#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>

namespace Rootnote {

class PlaybackController;

// Global Windows hardware media-key support (Play/Pause, Next, Previous, Stop)
// so keyboard media keys work even when Rootnote is in the background or tray.
class WinMediaKeys final : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT

public:
    explicit WinMediaKeys(PlaybackController *playback, QObject *parent = nullptr);
    ~WinMediaKeys() override;

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    PlaybackController *playback_ = nullptr;
};

} // namespace Rootnote
