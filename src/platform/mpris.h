#pragma once

#include <QObject>

class QWidget;

namespace Rootnote {
class PlaybackController;

// Media keys and desktop media panels, through the MPRIS D-Bus interface.
class Mpris final : public QObject {
    Q_OBJECT
public:
    Mpris(PlaybackController *playback, QWidget *window);
};
} // namespace Rootnote
