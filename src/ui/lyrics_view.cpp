#include "ui/lyrics_view.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace Rootnote {
namespace {

QToolButton *chipBtn(const QString &text, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setAutoRaise(true);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

} // namespace

LyricsView::LyricsView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("lyricsPanel"));
    setAttribute(Qt::WA_StyledBackground);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(10, 8, 10, 10);
    outer->setSpacing(8);

    // Top control strip
    auto *bar = new QHBoxLayout;
    bar->setSpacing(4);
    auto *heading = new QLabel(tr("Lyrics"), this);
    heading->setObjectName(QStringLiteral("viewTitle"));
    sourceBadge_ = new QLabel(this);
    sourceBadge_->setObjectName(QStringLiteral("lyricsBadge"));
    sourceBadge_->hide();

    bar->addWidget(heading);
    bar->addWidget(sourceBadge_);
    bar->addStretch();

    offsetGroup_ = new QWidget(this);
    auto *offLayout = new QHBoxLayout(offsetGroup_);
    offLayout->setContentsMargins(0, 0, 0, 0);
    offLayout->setSpacing(2);
    offsetMinus_ = chipBtn(QStringLiteral("-0.5s"), tr("Show lyrics 0.5s later"), offsetGroup_);
    offsetLabel_ = new QLabel(QStringLiteral("0.0s"), offsetGroup_);
    offsetLabel_->setObjectName(QStringLiteral("subtitle"));
    offsetPlus_ = chipBtn(QStringLiteral("+0.5s"), tr("Show lyrics 0.5s earlier"), offsetGroup_);
    offLayout->addWidget(offsetMinus_);
    offLayout->addWidget(offsetLabel_);
    offLayout->addWidget(offsetPlus_);
    offsetGroup_->hide();
    bar->addWidget(offsetGroup_);

    autoBtn_ = chipBtn(tr("Auto"), tr("Auto-scroll synced lyrics"), this);
    autoBtn_->setCheckable(true);
    autoScroll_ = QSettings().value(QStringLiteral("ui/lyrics-autoscroll"), true).toBool();
    autoBtn_->setChecked(autoScroll_);

    fetchBtn_ = chipBtn(tr("Fetch"), tr("Fetch & save lyrics from LRCLIB"), this);
    matchesBtn_ = chipBtn(tr("Versions…"), tr("Search other lyric versions on LRCLIB"), this);
    editBtn_ = chipBtn(tr("Edit"), tr("Edit or paste lyrics locally"), this);
    stageBtn_ = chipBtn(tr("Stage"), tr("Toggle immersive lyrics view"), this);
    stageBtn_->setCheckable(true);
    stageBtn_->hide();
    closeBtn_ = chipBtn(QStringLiteral("×"), tr("Close lyrics (Ctrl+Y)"), this);

    bar->addWidget(autoBtn_);
    bar->addWidget(fetchBtn_);
    bar->addWidget(matchesBtn_);
    bar->addWidget(editBtn_);
    bar->addWidget(stageBtn_);
    bar->addWidget(closeBtn_);
    outer->addLayout(bar);

    // Content row: optional Stage artwork column + main stacked surface
    auto *content = new QHBoxLayout;
    content->setSpacing(20);

    stagePane_ = new QWidget(this);
    stagePane_->setFixedWidth(250);
    auto *stageCol = new QVBoxLayout(stagePane_);
    stageCol->setContentsMargins(12, 16, 4, 16);
    stageCol->setSpacing(10);
    stageCol->addStretch();
    stageArt_ = new QLabel(stagePane_);
    stageArt_->setObjectName(QStringLiteral("artwork"));
    stageArt_->setFixedSize(216, 216);
    stageArt_->setAlignment(Qt::AlignCenter);
    stageTitle_ = new QLabel(stagePane_);
    stageTitle_->setObjectName(QStringLiteral("viewTitle"));
    stageTitle_->setWordWrap(true);
    stageTitle_->setAlignment(Qt::AlignCenter);
    stageSub_ = new QLabel(stagePane_);
    stageSub_->setObjectName(QStringLiteral("subtitle"));
    stageSub_->setWordWrap(true);
    stageSub_->setAlignment(Qt::AlignCenter);
    stageCol->addWidget(stageArt_, 0, Qt::AlignHCenter);
    stageCol->addWidget(stageTitle_);
    stageCol->addWidget(stageSub_);
    stageCol->addStretch();
    stagePane_->hide();
    content->addWidget(stagePane_);

    stack_ = new QStackedWidget(this);

    // Page 0: Lyrics reading surface
    list_ = new QListWidget(stack_);
    list_->setObjectName(QStringLiteral("lyricsList"));
    list_->setWordWrap(true);
    list_->setSpacing(4);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setSelectionMode(QAbstractItemView::NoSelection);
    list_->setFocusPolicy(Qt::NoFocus);
    stack_->addWidget(list_);

    // Page 1: Empty / Instrumental state
    auto *emptyPage = new QWidget(stack_);
    auto *emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(18, 24, 18, 24);
    emptyLayout->setSpacing(10);
    emptyLayout->addStretch();
    auto *emptyGlyph = new QLabel(QStringLiteral("♪"), emptyPage);
    emptyGlyph->setAlignment(Qt::AlignCenter);
    emptyGlyph->setStyleSheet(QStringLiteral("font-size: 30px;"));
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

    // Page 2: Inline editor
    auto *editPage = new QWidget(stack_);
    auto *editLayout = new QVBoxLayout(editPage);
    editLayout->setContentsMargins(0, 0, 0, 0);
    editLayout->setSpacing(8);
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

    content->addWidget(stack_, 1);
    outer->addLayout(content, 1);

    // Wiring
    connect(autoBtn_, &QToolButton::toggled, this, [this](bool on) {
        autoScroll_ = on;
        QSettings().setValue(QStringLiteral("ui/lyrics-autoscroll"), on);
        if (on && activeRow_ >= 0 && activeRow_ < list_->count())
            list_->scrollToItem(list_->item(activeRow_), QAbstractItemView::PositionAtCenter);
    });
    connect(offsetMinus_, &QToolButton::clicked, this, [this] { emit offsetChanged(data_.offsetMs - 500); });
    connect(offsetPlus_, &QToolButton::clicked, this, [this] { emit offsetChanged(data_.offsetMs + 500); });
    connect(fetchBtn_, &QToolButton::clicked, this, &LyricsView::fetchRequested);
    connect(emptyFetch_, &QPushButton::clicked, this, &LyricsView::fetchRequested);
    connect(matchesBtn_, &QToolButton::clicked, this, &LyricsView::searchMatchesRequested);
    connect(editBtn_, &QToolButton::clicked, this, &LyricsView::openEditor);
    connect(emptyManual_, &QPushButton::clicked, this, &LyricsView::openEditor);
    connect(stageBtn_, &QToolButton::toggled, this, [this](bool on) {
        setStageMode(on);
        emit stageToggled(on);
    });
    connect(closeBtn_, &QToolButton::clicked, this, &LyricsView::closeRequested);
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

    refreshTheme();
}

void LyricsView::refreshTheme()
{
    setStyleSheet(QStringLiteral(
                      "#lyricsPanel{background:%1;border-left:1px solid %2}"
                      "#lyricsBadge{background:%3;color:%4;border-radius:5px;padding:2px 7px;font-size:11px}"
                      "#lyricsList{background:transparent;border:0;outline:0;padding:8px 10px}"
                      "#lyricsList::item{border-radius:8px;padding:7px 10px}"
                      "#lyricsList::item:hover{background:%3}"
                      "#lyricsEditor{background:%5;color:%6;border:1px solid %2;border-radius:8px;padding:8px}"
                      "QPushButton{background:%3;color:%6;border:0;border-radius:6px;padding:6px 14px}"
                      "QPushButton:hover{background:%7;color:%8}")
                      .arg(Theme::Surface, Theme::Divider, Theme::Raised, Theme::Secondary,
                           Theme::Background, Theme::Text, Theme::PlayingRow, Theme::Highlight));
    updateLineStyles(activeRow_);
}

void LyricsView::setStageAvailable(bool available)
{
    stageAvailable_ = available;
    stageBtn_->setVisible(available);
    if (!available && stageMode_) setStageMode(false);
}

void LyricsView::setStageMode(bool stage)
{
    stageMode_ = stage && stageAvailable_;
    {
        const QSignalBlocker b(stageBtn_);
        stageBtn_->setChecked(stageMode_);
    }
    stagePane_->setVisible(stageMode_);
    updateLineStyles(activeRow_);
}

void LyricsView::setBusy(bool fetching, const QString &message)
{
    fetchBtn_->setEnabled(!fetching);
    emptyFetch_->setEnabled(!fetching);
    matchesBtn_->setEnabled(!fetching);
    if (fetching && (data_.isEmpty() || stack_->currentIndex() == 1)) {
        emptyTitle_->setText(message.isEmpty() ? tr("Searching LRCLIB…") : message);
        stack_->setCurrentIndex(1);
    }
}

void LyricsView::setTrack(const Track &track, const QImage &artwork, const LyricsData &data, qint64 positionMs)
{
    track_ = track;
    artwork_ = artwork;
    data_ = data;
    activeRow_ = -1;

    // Update Stage left pane
    stageTitle_->setText(track_.id >= 0 ? track_.title : tr("Nothing playing"));
    const QString sub = track_.album.isEmpty() || track_.album == QLatin1String("Unknown album")
                            ? track_.artist
                            : QStringLiteral("%1 · %2").arg(track_.artist, track_.album);
    stageSub_->setText(track_.id >= 0 ? sub : QString());
    if (artwork_.isNull()) {
        stageArt_->setPixmap(QPixmap());
        stageArt_->setText(QStringLiteral("♪"));
    } else {
        const qreal ratio = devicePixelRatioF();
        const int side = int(216 * ratio);
        const QImage filled = artwork_.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        QPixmap pm(side, side);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(pm.rect(), 12 * ratio, 12 * ratio);
        p.setClipPath(clip);
        p.drawImage((side - filled.width()) / 2, (side - filled.height()) / 2, filled);
        p.end();
        pm.setDevicePixelRatio(ratio);
        stageArt_->setPixmap(pm);
    }

    sourceBadge_->setText(data_.sourceLabel);
    sourceBadge_->setVisible(!data_.sourceLabel.isEmpty());
    offsetGroup_->setVisible(data_.synced);
    autoBtn_->setVisible(data_.synced);
    updateOffsetUi();
    populateList();

    if (data_.synced) setPosition(positionMs);
}

void LyricsView::updateOffsetUi()
{
    if (data_.offsetMs == 0) {
        offsetLabel_->setText(QStringLiteral("0.0s"));
    } else {
        const double secs = data_.offsetMs / 1000.0;
        offsetLabel_->setText(QStringLiteral("%1%2s")
                                  .arg(secs > 0 ? QStringLiteral("+") : QString())
                                  .arg(secs, 0, 'f', 1));
    }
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
    const int basePx = stageMode_ ? 16 : 13;
    const int activePx = stageMode_ ? 21 : 16;
    for (int i = 0; i < list_->count(); ++i) {
        auto *item = list_->item(i);
        QFont f = item->font();
        const bool isActive = data_.synced && i == activeRow;
        f.setPixelSize(isActive ? activePx : basePx);
        f.setBold(isActive);
        item->setFont(f);
        if (!data_.synced) {
            item->setForeground(QColor(Theme::Text));
        } else if (isActive) {
            item->setForeground(QColor(Theme::Highlight));
        } else if (activeRow >= 0 && i < activeRow) {
            item->setForeground(QColor(Theme::Muted));
        } else {
            item->setForeground(QColor(Theme::Secondary));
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
