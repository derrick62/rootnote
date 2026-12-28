#include "platform/media_keys_win.h"
#include "playback/playback_controller.h"

#include <QCoreApplication>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Rootnote {

namespace {
#ifdef Q_OS_WIN
constexpr int kHotkeyPlayPause = 0x5201;
constexpr int kHotkeyNext      = 0x5202;
constexpr int kHotkeyPrev      = 0x5203;
constexpr int kHotkeyStop      = 0x5204;
#endif
} // namespace

WinMediaKeys::WinMediaKeys(PlaybackController *playback, QObject *parent)
    : QObject(parent), playback_(playback)
{
#ifdef Q_OS_WIN
    if (auto *app = QCoreApplication::instance())
        app->installNativeEventFilter(this);
    RegisterHotKey(nullptr, kHotkeyPlayPause, 0, VK_MEDIA_PLAY_PAUSE);
    RegisterHotKey(nullptr, kHotkeyNext, 0, VK_MEDIA_NEXT_TRACK);
    RegisterHotKey(nullptr, kHotkeyPrev, 0, VK_MEDIA_PREV_TRACK);
    RegisterHotKey(nullptr, kHotkeyStop, 0, VK_MEDIA_STOP);
#endif
}

WinMediaKeys::~WinMediaKeys()
{
#ifdef Q_OS_WIN
    UnregisterHotKey(nullptr, kHotkeyPlayPause);
    UnregisterHotKey(nullptr, kHotkeyNext);
    UnregisterHotKey(nullptr, kHotkeyPrev);
    UnregisterHotKey(nullptr, kHotkeyStop);
    if (auto *app = QCoreApplication::instance())
        app->removeNativeEventFilter(this);
#endif
}

bool WinMediaKeys::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
    Q_UNUSED(result);
#ifdef Q_OS_WIN
    if (!playback_) return false;
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        auto *msg = static_cast<MSG *>(message);
        if (msg && msg->message == WM_HOTKEY) {
            switch (int(msg->wParam)) {
            case kHotkeyPlayPause:
                playback_->togglePlayPause();
                return true;
            case kHotkeyNext:
                playback_->next();
                return true;
            case kHotkeyPrev:
                playback_->previous();
                return true;
            case kHotkeyStop:
                playback_->pause();
                return true;
            default:
                break;
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
#endif
    return false;
}

} // namespace Rootnote
