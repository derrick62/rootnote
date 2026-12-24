#pragma once

#include "library/music_library.h"

#include <QImage>
#include <QWidget>

class QLabel;
class QPropertyAnimation;
class QTimer;
class QToolButton;

namespace Rootnote {

// Modern floating track preview pill (inspired by AIMP's Info Bar).
// Customizable via Settings -> Appearance (trigger mode, duration, position,
// visual style, opacity, countdown bar, and hover controls).
class TrackBanner final : public QWidget {
    Q_OBJECT

public:
    enum class Mode { Unfocused = 0, Always = 1, Off = 2 };
    enum class Position { TopCenter = 0, TopRight = 1, TopLeft = 2, BottomCenter = 3, BottomRight = 4 };
    enum class Style { Standard = 0, Compact = 1, Minimal = 2 };
    enum class Size { Small = 0, Medium = 1, Large = 2, ExtraLarge = 3 };

    explicit TrackBanner(QWidget *parent = nullptr);

    void present(const Track &track, const QImage &artwork, bool playing, bool reduceMotion, QWidget *anchorWindow);
    void setPlaying(bool playing);
    void refreshTheme();
    void dismiss();

signals:
    void clicked();
    void previousRequested();
    void playPauseRequested();
    void nextRequested();

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void loadPreferences();
    void positionOnScreen(QWidget *anchorWindow, int yOffset = 0);
    void beginFadeOut();
    void setControlsVisible(bool visible);

    QLabel *art_ = nullptr;
    QLabel *title_ = nullptr;
    QLabel *subtitle_ = nullptr;
    QLabel *duration_ = nullptr;
    QWidget *controlsWrap_ = nullptr;
    QToolButton *prev_ = nullptr;
    QToolButton *play_ = nullptr;
    QToolButton *next_ = nullptr;

    QTimer *holdTimer_ = nullptr;
    QTimer *barTimer_ = nullptr;
    QPropertyAnimation *fade_ = nullptr;
    QPropertyAnimation *slide_ = nullptr;

    bool playing_ = false;
    bool hovered_ = false;
    bool reduceMotion_ = false;

    // User-customizable preferences (loaded from QSettings)
    Position position_ = Position::TopCenter;
    Style style_ = Style::Standard;
    Size size_ = Size::Medium;
    int holdMs_ = 3500;
    int opacityPct_ = 95;
    bool showBar_ = true;
    bool hoverControls_ = true;
    int artPx_ = 54;
    int titlePx_ = 14;
    int subPx_ = 12;
    int elapsedMs_ = 0;
};

} // namespace Rootnote
