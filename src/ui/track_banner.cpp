#include "ui/track_banner.h"
#include "ui/theme.h"

#include <QApplication>
#include <QEnterEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Rootnote {
namespace {

QString formatDuration(int seconds)
{
    if (seconds <= 0) return {};
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QToolButton *miniBtn(Theme::Glyph glyph, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setFixedSize(26, 26);
    b->setIconSize({12, 12});
    b->setToolTip(tip);
    b->setProperty("glyph", int(glyph));
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

} // namespace

TrackBanner::TrackBanner(QWidget *parent)
    : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus),
      holdTimer_(new QTimer(this)),
      barTimer_(new QTimer(this))
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedSize(368, 66);
    setCursor(Qt::PointingHandCursor);

    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(10, 9, 12, 11);
    outer->setSpacing(10);

    art_ = new QLabel(this);
    art_->setFixedSize(44, 44);
    art_->setAlignment(Qt::AlignCenter);
    art_->setObjectName(QStringLiteral("bannerArt"));
    outer->addWidget(art_);

    auto *textCol = new QVBoxLayout;
    textCol->setContentsMargins(0, 1, 0, 1);
    textCol->setSpacing(1);
    title_ = new QLabel(this);
    title_->setObjectName(QStringLiteral("bannerTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    subtitle_ = new QLabel(this);
    subtitle_->setObjectName(QStringLiteral("bannerSub"));
    subtitle_->setTextFormat(Qt::PlainText);
    subtitle_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    textCol->addWidget(title_);
    textCol->addWidget(subtitle_);
    outer->addLayout(textCol, 1);

    duration_ = new QLabel(this);
    duration_->setObjectName(QStringLiteral("bannerDur"));
    duration_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    outer->addWidget(duration_);

    controlsWrap_ = new QWidget(this);
    auto *ctrlLayout = new QHBoxLayout(controlsWrap_);
    ctrlLayout->setContentsMargins(0, 0, 0, 0);
    ctrlLayout->setSpacing(2);
    prev_ = miniBtn(Theme::Glyph::Previous, tr("Previous"), controlsWrap_);
    play_ = miniBtn(Theme::Glyph::Pause, tr("Play / Pause"), controlsWrap_);
    next_ = miniBtn(Theme::Glyph::Next, tr("Next"), controlsWrap_);
    ctrlLayout->addWidget(prev_);
    ctrlLayout->addWidget(play_);
    ctrlLayout->addWidget(next_);
    controlsWrap_->hide();
    outer->addWidget(controlsWrap_);

    connect(prev_, &QToolButton::clicked, this, &TrackBanner::previousRequested);
    connect(play_, &QToolButton::clicked, this, &TrackBanner::playPauseRequested);
    connect(next_, &QToolButton::clicked, this, &TrackBanner::nextRequested);

    holdTimer_->setSingleShot(true);
    connect(holdTimer_, &QTimer::timeout, this, &TrackBanner::beginFadeOut);

    barTimer_->setInterval(40);
    connect(barTimer_, &QTimer::timeout, this, [this] {
        if (hovered_) return;
        elapsedMs_ = qMin(holdMs_, elapsedMs_ + 40);
        update();
    });

    fade_ = new QPropertyAnimation(this, "windowOpacity", this);
    slide_ = new QPropertyAnimation(this, "pos", this);
    connect(fade_, &QPropertyAnimation::finished, this, [this] {
        if (windowOpacity() <= 0.01) {
            barTimer_->stop();
            hide();
        }
    });

    refreshTheme();
}

void TrackBanner::loadPreferences()
{
    const QSettings s;
    position_ = static_cast<Position>(qBound(0, s.value(QStringLiteral("ui/banner-position"), 0).toInt(), 4));
    style_ = static_cast<Style>(qBound(0, s.value(QStringLiteral("ui/banner-style"), 0).toInt(), 2));
    size_ = static_cast<Size>(qBound(0, s.value(QStringLiteral("ui/banner-size"), int(Size::Medium)).toInt(), 3));
    holdMs_ = qBound(1500, s.value(QStringLiteral("ui/banner-duration"), 3500).toInt(), 15000);
    opacityPct_ = qBound(60, s.value(QStringLiteral("ui/banner-opacity"), 95).toInt(), 100);
    showBar_ = s.value(QStringLiteral("ui/banner-bar"), true).toBool();
    hoverControls_ = s.value(QStringLiteral("ui/banner-controls"), true).toBool();

    int w = 430, h = 78, art = 54, btn = 28, ico = 13;
    switch (size_) {
    case Size::Small:
        w = 340; h = 62; art = 40; titlePx_ = 12; subPx_ = 11; btn = 24; ico = 11;
        break;
    case Size::Medium:
        w = 430; h = 78; art = 54; titlePx_ = 14; subPx_ = 12; btn = 28; ico = 13;
        break;
    case Size::Large:
        w = 520; h = 94; art = 68; titlePx_ = 16; subPx_ = 13; btn = 32; ico = 15;
        break;
    case Size::ExtraLarge:
        w = 620; h = 112; art = 84; titlePx_ = 18; subPx_ = 14; btn = 36; ico = 16;
        break;
    }

    if (style_ == Style::Compact) {
        w = int(w * 0.85);
        h = int(h * 0.82);
        art = int(art * 0.78);
        titlePx_ = qMax(11, titlePx_ - 1);
    } else if (style_ == Style::Minimal) {
        w = int(w * 0.82);
        h = int(h * 0.72);
        art = 0;
    }

    setFixedSize(w, h);
    artPx_ = art;
    if (artPx_ > 0) {
        art_->setFixedSize(artPx_, artPx_);
        art_->show();
    } else {
        art_->hide();
    }
    for (QToolButton *b : {prev_, play_, next_}) {
        b->setFixedSize(btn, btn);
        b->setIconSize({ico, ico});
    }
}

void TrackBanner::refreshTheme()
{
    setStyleSheet(QStringLiteral(
                      "#bannerArt{background:%1;color:%2;border-radius:8px;font-size:%7px}"
                      "#bannerTitle{color:%3;font-size:%5px;font-weight:600;background:transparent}"
                      "#bannerSub,#bannerDur{color:%4;font-size:%6px;background:transparent}"
                      "QToolButton{background:transparent;border:0;border-radius:6px}"
                      "QToolButton:hover{background:%1}")
                      .arg(Theme::Raised, Theme::Highlight, Theme::Text, Theme::Secondary)
                      .arg(titlePx_)
                      .arg(subPx_)
                      .arg(qMax(16, artPx_ / 2)));
    for (QToolButton *b : {prev_, next_})
        b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()), Theme::Text));
    play_->setIcon(Theme::icon(playing_ ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::Highlight));
    update();
}

void TrackBanner::setPlaying(bool playing)
{
    playing_ = playing;
    if (play_) play_->setIcon(Theme::icon(playing_ ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::Highlight));
}

void TrackBanner::setControlsVisible(bool visible)
{
    const bool showCtrl = visible && hoverControls_;
    controlsWrap_->setVisible(showCtrl);
    duration_->setVisible(!showCtrl && !duration_->text().isEmpty());
}

void TrackBanner::positionOnScreen(QWidget *anchorWindow, int yOffset)
{
    QScreen *scr = anchorWindow && anchorWindow->screen()
                       ? anchorWindow->screen()
                       : QGuiApplication::primaryScreen();
    if (!scr) return;
    const QRect area = scr->availableGeometry();
    constexpr int pad = 16;
    int x = area.left() + (area.width() - width()) / 2;
    int y = area.top() + pad + yOffset;
    switch (position_) {
    case Position::TopCenter:
        x = area.left() + (area.width() - width()) / 2;
        y = area.top() + pad + yOffset;
        break;
    case Position::TopRight:
        x = area.right() - width() - pad;
        y = area.top() + pad + yOffset;
        break;
    case Position::TopLeft:
        x = area.left() + pad;
        y = area.top() + pad + yOffset;
        break;
    case Position::BottomCenter:
        x = area.left() + (area.width() - width()) / 2;
        y = area.bottom() - height() - pad - yOffset;
        break;
    case Position::BottomRight:
        x = area.right() - width() - pad;
        y = area.bottom() - height() - pad - yOffset;
        break;
    }
    move(x, y);
}

void TrackBanner::present(const Track &track, const QImage &artwork, bool playing, bool reduceMotion, QWidget *anchorWindow)
{
    loadPreferences();
    if (QScreen *scr = anchorWindow && anchorWindow->screen() ? anchorWindow->screen() : QGuiApplication::primaryScreen()) {
        const int maxW = qMax(260, scr->availableGeometry().width() - 32);
        if (width() > maxW) setFixedWidth(maxW);
    }
    refreshTheme();
    reduceMotion_ = reduceMotion;
    setPlaying(playing);

    const int ctrlReserve = hoverControls_ ? (prev_->width() * 3 + 20) : 56;
    const int maxTextW = qMax(80, width() - (artPx_ > 0 ? artPx_ + ctrlReserve + 32 : ctrlReserve + 24));
    const QFontMetrics titleFm(title_->font());
    const QFontMetrics subFm(subtitle_->font());
    title_->setText(titleFm.elidedText(track.title, Qt::ElideRight, maxTextW));
    const QString sub = track.album.isEmpty() || track.album == QLatin1String("Unknown album")
                            ? track.artist
                            : QStringLiteral("%1 · %2").arg(track.artist, track.album);
    subtitle_->setText(subFm.elidedText(sub, Qt::ElideRight, maxTextW));
    duration_->setText(formatDuration(track.durationSeconds));
    setControlsVisible(hovered_);

    if (artPx_ > 0) {
        if (artwork.isNull()) {
            art_->setPixmap(QPixmap());
            art_->setText(QStringLiteral("♪"));
        } else {
            const qreal ratio = devicePixelRatioF();
            const int side = int(artPx_ * ratio);
            const QImage filled = artwork.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            QPixmap pm(side, side);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath clip;
            clip.addRoundedRect(pm.rect(), 7 * ratio, 7 * ratio);
            p.setClipPath(clip);
            p.drawImage((side - filled.width()) / 2, (side - filled.height()) / 2, filled);
            p.end();
            pm.setDevicePixelRatio(ratio);
            art_->setPixmap(pm);
        }
    }

    fade_->stop();
    slide_->stop();
    elapsedMs_ = 0;

    const bool alreadyVisible = isVisible() && windowOpacity() > 0.5;
    if (reduceMotion_ || alreadyVisible) {
        positionOnScreen(anchorWindow, 0);
        setWindowOpacity(1.0);
        if (!isVisible()) show();
    } else {
        positionOnScreen(anchorWindow, -8);
        const QPoint startPos = pos();
        positionOnScreen(anchorWindow, 0);
        const QPoint endPos = pos();
        move(startPos);
        setWindowOpacity(0.0);
        show();
        fade_->setDuration(180);
        fade_->setStartValue(0.0);
        fade_->setEndValue(1.0);
        fade_->setEasingCurve(QEasingCurve::OutCubic);
        fade_->start();

        slide_->setDuration(180);
        slide_->setStartValue(startPos);
        slide_->setEndValue(endPos);
        slide_->setEasingCurve(QEasingCurve::OutCubic);
        slide_->start();
    }

    if (!hovered_) holdTimer_->start(holdMs_);
    if (showBar_) barTimer_->start();
    else barTimer_->stop();
    update();
}

void TrackBanner::beginFadeOut()
{
    if (hovered_) return;
    if (reduceMotion_) {
        barTimer_->stop();
        hide();
        return;
    }
    fade_->stop();
    fade_->setDuration(260);
    fade_->setStartValue(windowOpacity());
    fade_->setEndValue(0.0);
    fade_->setEasingCurve(QEasingCurve::InCubic);
    fade_->start();
}

void TrackBanner::dismiss()
{
    holdTimer_->stop();
    barTimer_->stop();
    fade_->stop();
    slide_->stop();
    hide();
}

void TrackBanner::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    hovered_ = true;
    holdTimer_->stop();
    fade_->stop();
    setWindowOpacity(1.0);
    setControlsVisible(true);
    update();
}

void TrackBanner::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    hovered_ = false;
    setControlsVisible(false);
    elapsedMs_ = 0;
    holdTimer_->start(1600);
    update();
}

void TrackBanner::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        dismiss();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        emit clicked();
        dismiss();
    }
}

void TrackBanner::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QColor bg(Theme::Surface);
    bg.setAlpha(int(255 * opacityPct_ / 100.0));
    p.setBrush(bg);
    p.setPen(QPen(QColor(Theme::Divider), 1.0));
    p.drawRoundedRect(card, 12.0, 12.0);

    if (showBar_) {
        const double remain = hovered_ ? 1.0 : qBound(0.0, 1.0 - double(elapsedMs_) / holdMs_, 1.0);
        if (remain > 0.01) {
            QPainterPath clip;
            clip.addRoundedRect(card.adjusted(1, 1, -1, -1), 11.0, 11.0);
            p.setClipPath(clip);
            p.setPen(Qt::NoPen);
            QColor barColor(Theme::Accent);
            barColor.setAlpha(hovered_ ? 210 : 170);
            p.setBrush(barColor);
            p.drawRect(QRectF(1.0, height() - 3.0, (width() - 2.0) * remain, 2.5));
        }
    }
}

} // namespace Rootnote
