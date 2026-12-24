#include "ui/lyrics_view.h"
#include "ui/theme.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace Rootnote {
namespace {

QToolButton *glyphBtn(Theme::Glyph glyph, const QString &tip, QWidget *parent, const QSize &box = {28, 28}, const QSize &ico = {13, 13})
{
    auto *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setFixedSize(box);
    b->setIconSize(ico);
    b->setToolTip(tip);
    b->setProperty("glyph", int(glyph));
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

} // namespace

LyricsView::LyricsView(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint)
{
    setWindowTitle(tr("Rootnote · Lyrics"));
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setMinimumSize(380, 420);
    resize(460, 560);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    shell_ = new QWidget(this);
    shell_->setObjectName(QStringLiteral("shell"));
    shell_->setAttribute(Qt::WA_StyledBackground);
    shell_->setMouseTracking(true);
    shell_->installEventFilter(this);
    rootLayout->addWidget(shell_);

    outer_ = new QVBoxLayout(shell_);
    outer_->setContentsMargins(1, 1, 1, 5);
    outer_->setSpacing(0);

    // Unified frameless title bar matching MainWindow
    titleBar_ = new QWidget(shell_);
    titleBar_->setObjectName(QStringLiteral("titleBar"));
    titleBar_->setAttribute(Qt::WA_StyledBackground);
    titleBar_->setFixedHeight(32);
    titleBar_->setMouseTracking(true);
    titleBar_->installEventFilter(this);
    auto *tbLayout = new QHBoxLayout(titleBar_);
    tbLayout->setContentsMargins(10, 4, 8, 2);
    tbLayout->setSpacing(6);

    auto *winIcon = new QLabel(titleBar_);
    winIcon->setFixedSize(18, 18);
    winIcon->setAlignment(Qt::AlignCenter);
    winIcon->setPixmap(Theme::appLogo(18, devicePixelRatioF()));
    auto *winTitle = new QLabel(tr("Rootnote · Lyrics"), titleBar_);
    winTitle->setObjectName(QStringLiteral("winTitle"));

    minimize_ = glyphBtn(Theme::Glyph::Minimize, tr("Minimize"), titleBar_, {28, 24}, {11, 11});
    minimize_->setObjectName(QStringLiteral("winBtn"));
    maximize_ = glyphBtn(Theme::Glyph::Maximize, tr("Maximize"), titleBar_, {28, 24}, {11, 11});
    maximize_->setObjectName(QStringLiteral("winBtn"));
    closeBtn_ = glyphBtn(Theme::Glyph::Close, tr("Close (Ctrl+Y)"), titleBar_, {28, 24}, {11, 11});
    closeBtn_->setObjectName(QStringLiteral("winClose"));
    connect(minimize_, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maximize_, &QToolButton::clicked, this, [this] {
        if (isMaximized()) showNormal();
        else showMaximized();
    });
    connect(closeBtn_, &QToolButton::clicked, this, &QWidget::close);

    tbLayout->addWidget(winIcon);
    tbLayout->addWidget(winTitle);
    tbLayout->addStretch();
    tbLayout->addWidget(minimize_);
    tbLayout->addWidget(maximize_);
    tbLayout->addWidget(closeBtn_);
    outer_->addWidget(titleBar_);

    // Compact song & control strip
    songBar_ = new QWidget(shell_);
    songBar_->setObjectName(QStringLiteral("header"));
    songBar_->setAttribute(Qt::WA_StyledBackground);
    songBar_->setMouseTracking(true);
    songBar_->installEventFilter(this);
    auto *sbLayout = new QHBoxLayout(songBar_);
    sbLayout->setContentsMargins(14, 8, 12, 10);
    sbLayout->setSpacing(10);

    art_ = new QLabel(songBar_);
    art_->setObjectName(QStringLiteral("artwork"));
    art_->setFixedSize(48, 48);
    art_->setAlignment(Qt::AlignCenter);
    sbLayout->addWidget(art_);

    auto *metaCol = new QVBoxLayout;
    metaCol->setContentsMargins(0, 0, 0, 0);
    metaCol->setSpacing(2);
    title_ = new QLabel(tr("Nothing playing"), songBar_);
    title_->setObjectName(QStringLiteral("lyricsSongTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    auto *subRow = new QHBoxLayout;
    subRow->setContentsMargins(0, 0, 0, 0);
    subRow->setSpacing(6);
    subtitle_ = new QLabel(songBar_);
    subtitle_->setObjectName(QStringLiteral("subtitle"));
    subtitle_->setTextFormat(Qt::PlainText);
    subtitle_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    sourceBadge_ = new QLabel(songBar_);
    sourceBadge_->setObjectName(QStringLiteral("lyricsBadge"));
    sourceBadge_->hide();
    offsetBadge_ = new QLabel(songBar_);
    offsetBadge_->setObjectName(QStringLiteral("lyricsBadge"));
    offsetBadge_->hide();
    subRow->addWidget(subtitle_, 1);
    subRow->addWidget(sourceBadge_);
    subRow->addWidget(offsetBadge_);

    metaCol->addWidget(title_);
    metaCol->addLayout(subRow);
    sbLayout->addLayout(metaCol, 1);

    prevBtn_ = glyphBtn(Theme::Glyph::Previous, tr("Previous"), songBar_);
    playBtn_ = glyphBtn(Theme::Glyph::Play, tr("Play / Pause"), songBar_);
    nextBtn_ = glyphBtn(Theme::Glyph::Next, tr("Next"), songBar_);
    autoBtn_ = new QToolButton(songBar_);
    autoBtn_->setText(tr("Auto"));
    autoBtn_->setToolTip(tr("Auto-scroll synced lyrics"));
    autoBtn_->setCheckable(true);
    autoBtn_->setAutoRaise(true);
    autoBtn_->setCursor(Qt::PointingHandCursor);
    autoScroll_ = QSettings().value(QStringLiteral("ui/lyrics-autoscroll"), true).toBool();
    autoBtn_->setChecked(autoScroll_);

    moreBtn_ = new QToolButton(songBar_);
    moreBtn_->setText(QStringLiteral("⋯"));
    moreBtn_->setToolTip(tr("Lyrics options"));
    moreBtn_->setAutoRaise(true);
    moreBtn_->setPopupMode(QToolButton::InstantPopup);
    moreBtn_->setCursor(Qt::PointingHandCursor);

    auto *menu = new QMenu(moreBtn_);
    menu->addAction(tr("Fetch from LRCLIB"), this, &LyricsView::fetchRequested);
    menu->addAction(tr("Other versions…"), this, &LyricsView::searchMatchesRequested);
    menu->addSeparator();
    syncMinusAct_ = menu->addAction(tr("Sync: 0.5s later (-0.5s)"), this, [this] { emit offsetChanged(data_.offsetMs - 500); });
    syncPlusAct_ = menu->addAction(tr("Sync: 0.5s earlier (+0.5s)"), this, [this] { emit offsetChanged(data_.offsetMs + 500); });
    syncResetAct_ = menu->addAction(tr("Sync: Reset offset"), this, [this] { emit offsetChanged(0); });
    menu->addSeparator();
    menu->addAction(tr("Edit lyrics manually…"), this, &LyricsView::openEditor);
    moreBtn_->setMenu(menu);

    sbLayout->addWidget(prevBtn_);
    sbLayout->addWidget(playBtn_);
    sbLayout->addWidget(nextBtn_);
    sbLayout->addWidget(autoBtn_);
    sbLayout->addWidget(moreBtn_);
    outer_->addWidget(songBar_);

    // Main stacked reading surface
    stack_ = new QStackedWidget(shell_);

    // Page 0: Spacious centered lyrics canvas
    list_ = new QListWidget(stack_);
    list_->setObjectName(QStringLiteral("lyricsCanvas"));
    list_->setWordWrap(true);
    list_->setSpacing(6);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setSelectionMode(QAbstractItemView::NoSelection);
    list_->setFocusPolicy(Qt::NoFocus);
    stack_->addWidget(list_);

    // Page 1: Clean empty / instrumental state
    auto *emptyPage = new QWidget(stack_);
    auto *emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(32, 32, 32, 32);
    emptyLayout->setSpacing(12);
    emptyLayout->addStretch();
    auto *emptyGlyph = new QLabel(QStringLiteral("♪"), emptyPage);
    emptyGlyph->setAlignment(Qt::AlignCenter);
    emptyGlyph->setStyleSheet(QStringLiteral("font-size: 36px;"));
    emptyTitle_ = new QLabel(tr("No lyrics saved for this track"), emptyPage);
    emptyTitle_->setObjectName(QStringLiteral("viewTitle"));
    emptyTitle_->setAlignment(Qt::AlignCenter);
    emptyTitle_->setWordWrap(true);
    emptyHint_ = new QLabel(tr("Fetch synced lyrics from LRCLIB (saved locally for offline play) or add your own."), emptyPage);
    emptyHint_->setObjectName(QStringLiteral("subtitle"));
    emptyHint_->setAlignment(Qt::AlignCenter);
    emptyHint_->setWordWrap(true);
    auto *emptyBtns = new QHBoxLayout;
    emptyBtns->addStretch();
    emptyFetch_ = new QPushButton(tr("Fetch lyrics"), emptyPage);
    emptyManual_ = new QPushButton(tr("Add manually"), emptyPage);
    emptyBtns->addWidget(emptyFetch_);
    emptyBtns->addWidget(emptyManual_);
    emptyBtns->addStretch();
    emptyLayout->addWidget(emptyGlyph);
    emptyLayout->addWidget(emptyTitle_);
    emptyLayout->addWidget(emptyHint_);
    emptyLayout->addSpacing(4);
    emptyLayout->addLayout(emptyBtns);
    emptyLayout->addStretch();
    stack_->addWidget(emptyPage);

    // Page 2: Inline local lyrics editor
    auto *editPage = new QWidget(stack_);
    auto *editLayout = new QVBoxLayout(editPage);
    editLayout->setContentsMargins(16, 14, 16, 14);
    editLayout->setSpacing(10);
    editor_ = new QPlainTextEdit(editPage);
    editor_->setObjectName(QStringLiteral("lyricsEditor"));
    editor_->setPlaceholderText(tr("Paste plain text or [mm:ss.xx] synced LRC lyrics here…"));
    auto *editBtns = new QHBoxLayout;
    editBtns->addStretch();
    auto *cancelEdit = new QPushButton(tr("Cancel"), editPage);
    auto *saveEdit = new QPushButton(tr("Save locally"), editPage);
    editBtns->addWidget(cancelEdit);
    editBtns->addWidget(saveEdit);
    editLayout->addWidget(editor_, 1);
    editLayout->addLayout(editBtns);
    stack_->addWidget(editPage);

    outer_->addWidget(stack_, 1);

    // Wiring
    connect(prevBtn_, &QToolButton::clicked, this, &LyricsView::previousRequested);
    connect(playBtn_, &QToolButton::clicked, this, &LyricsView::playPauseRequested);
    connect(nextBtn_, &QToolButton::clicked, this, &LyricsView::nextRequested);
    connect(autoBtn_, &QToolButton::toggled, this, [this](bool on) {
        autoScroll_ = on;
        QSettings().setValue(QStringLiteral("ui/lyrics-autoscroll"), on);
        if (on && activeRow_ >= 0 && activeRow_ < list_->count())
            list_->scrollToItem(list_->item(activeRow_), QAbstractItemView::PositionAtCenter);
    });
    connect(emptyFetch_, &QPushButton::clicked, this, &LyricsView::fetchRequested);
    connect(emptyManual_, &QPushButton::clicked, this, &LyricsView::openEditor);
    connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item || !data_.synced) return;
        const qint64 ms = item->data(Qt::UserRole).toLongLong();
        if (ms >= 0) emit seekRequested(qMax<qint64>(0, ms - data_.offsetMs));
    });
    connect(cancelEdit, &QPushButton::clicked, this, [this] {
        stack_->setCurrentIndex(data_.isEmpty() || data_.instrumental ? 1 : 0);
    });
    connect(saveEdit, &QPushButton::clicked, this, [this] {
        const QString text = editor_->toPlainText().trimmed();
        if (text.isEmpty()) return;
        const LyricsData parsed = parseLrc(text);
        emit saveManualRequested(text, parsed.synced);
    });

    const QByteArray savedGeom = QSettings().value(QStringLiteral("window/lyrics-geometry")).toByteArray();
    if (!savedGeom.isEmpty() && restoreGeometry(savedGeom)) positionedOnce_ = true;

    refreshTheme();
}

void LyricsView::presentNear(QWidget *anchorWindow)
{
    if (!positionedOnce_ && anchorWindow) {
        QScreen *scr = anchorWindow->screen() ? anchorWindow->screen() : QGuiApplication::primaryScreen();
        if (scr) {
            const QRect area = scr->availableGeometry();
            const QRect anchor = anchorWindow->frameGeometry();
            const int h = qBound(460, anchor.height(), area.height() - 40);
            resize(460, h);
            constexpr int gap = 10;
            int x = anchor.right() + gap;
            if (x + width() > area.right()) x = anchor.left() - width() - gap;
            if (x < area.left()) x = area.left() + (area.width() - width()) / 2;
            const int y = qBound(area.top(), anchor.top(), area.bottom() - height());
            move(x, y);
        }
        positionedOnce_ = true;
    } else if (positionedOnce_ && !isMaximized()) {
        // Ensure restored geometry stays visible even if an external monitor was unplugged.
        QScreen *scr = QGuiApplication::screenAt(frameGeometry().center());
        if (!scr) scr = anchorWindow && anchorWindow->screen() ? anchorWindow->screen() : QGuiApplication::primaryScreen();
        if (scr) {
            const QRect area = scr->availableGeometry();
            QRect r = geometry();
            r.setWidth(qMin(r.width(), area.width()));
            r.setHeight(qMin(r.height(), area.height()));
            if (r.right() > area.right()) r.moveRight(area.right());
            if (r.bottom() > area.bottom()) r.moveBottom(area.bottom());
            if (r.left() < area.left()) r.moveLeft(area.left());
            if (r.top() < area.top()) r.moveTop(area.top());
            setGeometry(r);
        }
    }
    show();
    raise();
    activateWindow();
    updateShellChrome();
}

void LyricsView::refreshTheme()
{
    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "#lyricsSongTitle{font-size:14px;font-weight:600;color:%1;background:transparent}"
                        "#lyricsBadge{background:%2;color:%3;border-radius:5px;padding:1px 6px;font-size:11px}"
                        "#lyricsCanvas{background:%4;border:0;outline:0;padding:18px 22px}"
                        "#lyricsCanvas::item{border-radius:8px;padding:8px 14px}"
                        "#lyricsCanvas::item:hover{background:%2}"
                        "#lyricsEditor{background:%5;color:%1;border:1px solid %6;border-radius:8px;padding:10px}"
                        "QPushButton{background:%2;color:%1;border:0;border-radius:6px;padding:7px 16px}"
                        "QPushButton:hover{background:%7;color:%8}")
                        .arg(Theme::Text, Theme::Raised, Theme::Secondary, Theme::Playlist,
                             Theme::Background, Theme::Divider, Theme::PlayingRow, Theme::Highlight));
    for (QToolButton *b : {minimize_, maximize_, closeBtn_})
        if (b) b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()), Theme::Muted));
    for (QToolButton *b : {prevBtn_, nextBtn_})
        if (b) b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()), Theme::Text));
    setPlaying(playing_);
    updateShellChrome();
    updateLineStyles(activeRow_);
}

void LyricsView::setPlaying(bool playing)
{
    playing_ = playing;
    if (playBtn_) playBtn_->setIcon(Theme::icon(playing_ ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::Highlight));
}

void LyricsView::updateShellChrome()
{
    const bool max = isMaximized() || isFullScreen();
    if (outer_) outer_->setContentsMargins(max ? 0 : 1, max ? 0 : 1, max ? 0 : 1, max ? 0 : 5);
    for (QWidget *w : {shell_, titleBar_}) {
        if (!w) continue;
        w->setProperty("maximized", max);
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
    if (maximize_) {
        const auto glyph = max ? Theme::Glyph::Restore : Theme::Glyph::Maximize;
        maximize_->setProperty("glyph", int(glyph));
        maximize_->setIcon(Theme::icon(glyph, Theme::Muted));
        maximize_->setToolTip(max ? tr("Restore") : tr("Maximize"));
    }
    updateLineStyles(activeRow_);
}

Qt::Edges LyricsView::resizeEdges(const QPoint &pos) const
{
    if (isMaximized() || isFullScreen()) return {};
    constexpr int margin = 6;
    Qt::Edges edges;
    if (pos.x() <= margin) edges |= Qt::LeftEdge;
    else if (pos.x() >= width() - margin) edges |= Qt::RightEdge;
    if (pos.y() <= margin) edges |= Qt::TopEdge;
    else if (pos.y() >= height() - margin) edges |= Qt::BottomEdge;
    return edges;
}

bool LyricsView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == shell_ || watched == titleBar_ || watched == songBar_) {
        const auto type = event->type();
        if (type == QEvent::MouseMove) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (dragging_ && (mouse->buttons() & Qt::LeftButton)) {
                move(mouse->globalPosition().toPoint() - dragOffset_);
                return true;
            }
            const Qt::Edges edges = resizeEdges(mapFromGlobal(mouse->globalPosition().toPoint()));
            if ((edges == (Qt::LeftEdge | Qt::TopEdge)) || (edges == (Qt::RightEdge | Qt::BottomEdge)))
                setCursor(Qt::SizeFDiagCursor);
            else if ((edges == (Qt::RightEdge | Qt::TopEdge)) || (edges == (Qt::LeftEdge | Qt::BottomEdge)))
                setCursor(Qt::SizeBDiagCursor);
            else if (edges & (Qt::LeftEdge | Qt::RightEdge))
                setCursor(Qt::SizeHorCursor);
            else if (edges & (Qt::TopEdge | Qt::BottomEdge))
                setCursor(Qt::SizeVerCursor);
            else
                unsetCursor();
        } else if (type == QEvent::MouseButtonPress) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                const Qt::Edges edges = resizeEdges(mapFromGlobal(mouse->globalPosition().toPoint()));
                if (edges && windowHandle() && windowHandle()->startSystemResize(edges)) return true;
                if (watched == titleBar_ || watched == songBar_) {
                    if (windowHandle() && windowHandle()->startSystemMove()) return true;
                    dragging_ = true;
                    dragOffset_ = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
                    return true;
                }
            }
        } else if (type == QEvent::MouseButtonRelease) {
            dragging_ = false;
        } else if (type == QEvent::MouseButtonDblClick && watched == titleBar_) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                if (isMaximized()) showNormal();
                else showMaximized();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void LyricsView::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) updateShellChrome();
}

void LyricsView::saveGeometrySetting()
{
    QSettings().setValue(QStringLiteral("window/lyrics-geometry"), saveGeometry());
}

void LyricsView::closeEvent(QCloseEvent *event)
{
    saveGeometrySetting();
    QWidget::closeEvent(event);
}

void LyricsView::hideEvent(QHideEvent *event)
{
    saveGeometrySetting();
    QWidget::hideEvent(event);
    emit visibilityChanged(false);
}

void LyricsView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    emit visibilityChanged(true);
}

void LyricsView::setBusy(bool fetching, const QString &message)
{
    emptyFetch_->setEnabled(!fetching);
    moreBtn_->setEnabled(!fetching);
    if (fetching && (data_.isEmpty() || stack_->currentIndex() == 1)) {
        emptyTitle_->setText(message.isEmpty() ? tr("Searching LRCLIB…") : message);
        stack_->setCurrentIndex(1);
    }
}

void LyricsView::setTrack(const Track &track, const QImage &artwork, const LyricsData &data, qint64 positionMs, bool playing)
{
    track_ = track;
    artwork_ = artwork;
    data_ = data;
    activeRow_ = -1;
    setPlaying(playing);

    title_->setText(track_.id >= 0 ? track_.title : tr("Nothing playing"));
    const QString sub = track_.album.isEmpty() || track_.album == QLatin1String("Unknown album")
                            ? track_.artist
                            : QStringLiteral("%1 · %2").arg(track_.artist, track_.album);
    subtitle_->setText(track_.id >= 0 ? sub : QString());

    if (artwork_.isNull()) {
        art_->setPixmap(QPixmap());
        art_->setText(QStringLiteral("♪"));
    } else {
        const qreal ratio = devicePixelRatioF();
        const int side = int(48 * ratio);
        const QImage filled = artwork_.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        QPixmap pm(side, side);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(pm.rect(), 8 * ratio, 8 * ratio);
        p.setClipPath(clip);
        p.drawImage((side - filled.width()) / 2, (side - filled.height()) / 2, filled);
        p.end();
        pm.setDevicePixelRatio(ratio);
        art_->setPixmap(pm);
    }

    sourceBadge_->setText(data_.sourceLabel);
    sourceBadge_->setVisible(!data_.sourceLabel.isEmpty());
    autoBtn_->setVisible(data_.synced);
    syncMinusAct_->setEnabled(data_.synced);
    syncPlusAct_->setEnabled(data_.synced);
    syncResetAct_->setEnabled(data_.synced && data_.offsetMs != 0);
    updateOffsetUi();
    populateList();

    if (data_.synced) setPosition(positionMs);
}

void LyricsView::updateOffsetUi()
{
    if (!data_.synced || data_.offsetMs == 0) {
        offsetBadge_->hide();
        return;
    }
    const double secs = data_.offsetMs / 1000.0;
    offsetBadge_->setText(QStringLiteral("%1%2s")
                              .arg(secs > 0 ? QStringLiteral("+") : QString())
                              .arg(secs, 0, 'f', 1));
    offsetBadge_->show();
}

void LyricsView::populateList()
{
    list_->clear();
    if (track_.id < 0) {
        emptyTitle_->setText(tr("Nothing playing"));
        emptyHint_->setText(tr("Start a song to view or fetch its lyrics."));
        emptyFetch_->hide();
        emptyManual_->hide();
        stack_->setCurrentIndex(1);
        return;
    }
    emptyFetch_->show();
    emptyManual_->show();

    if (data_.instrumental) {
        emptyTitle_->setText(tr("Instrumental track"));
        emptyHint_->setText(tr("Marked as instrumental. You can still search other versions or add notes manually."));
        stack_->setCurrentIndex(1);
        return;
    }
    if (data_.isEmpty()) {
        emptyTitle_->setText(tr("No lyrics saved for this track"));
        emptyHint_->setText(tr("Fetch synced lyrics from LRCLIB (saved locally for offline play) or add your own."));
        stack_->setCurrentIndex(1);
        return;
    }

    stack_->setCurrentIndex(0);
    if (data_.synced) {
        for (const LyricLine &line : data_.lines) {
            auto *item = new QListWidgetItem(line.text.isEmpty() ? QStringLiteral("• • •") : line.text, list_);
            item->setData(Qt::UserRole, line.timeMs);
            item->setTextAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
        }
    } else {
        for (const QString &line : data_.plainText.split(QLatin1Char('\n'))) {
            auto *item = new QListWidgetItem(line, list_);
            item->setData(Qt::UserRole, -1);
            item->setTextAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
        }
    }
    updateLineStyles(activeRow_);
}

void LyricsView::updateLineStyles(int activeRow)
{
    const bool large = isMaximized() || width() >= 680;
    const int basePx = large ? 17 : 15;
    const int activePx = large ? 23 : 19;
    for (int i = 0; i < list_->count(); ++i) {
        auto *item = list_->item(i);
        QFont f = item->font();
        const bool isActive = data_.synced && i == activeRow;
        f.setPixelSize(isActive ? activePx : basePx);
        f.setBold(isActive);
        item->setFont(f);
        if (!data_.synced) {
            item->setForeground(QColor(Theme::Text));
            item->setBackground(Qt::NoBrush);
        } else if (isActive) {
            item->setForeground(QColor(Theme::Highlight));
            item->setBackground(QColor(Theme::PlayingRow));
        } else if (activeRow >= 0 && i < activeRow) {
            item->setForeground(QColor(Theme::Muted));
            item->setBackground(Qt::NoBrush);
        } else {
            item->setForeground(QColor(Theme::Secondary));
            item->setBackground(Qt::NoBrush);
        }
    }
}

void LyricsView::setPosition(qint64 positionMs)
{
    if (!data_.synced || stack_->currentIndex() != 0) return;
    const int row = activeLyricLine(data_, positionMs);
    if (row == activeRow_) return;
    activeRow_ = row;
    updateLineStyles(row);
    if (autoScroll_ && row >= 0 && row < list_->count())
        list_->scrollToItem(list_->item(row), QAbstractItemView::PositionAtCenter);
}

void LyricsView::openEditor()
{
    if (track_.id < 0) return;
    editor_->setPlainText(data_.rawText.isEmpty() ? data_.plainText : data_.rawText);
    stack_->setCurrentIndex(2);
    editor_->setFocus();
}

} // namespace Rootnote
