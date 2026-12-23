#include "ui/main_window.h"
#include "platform/mpris.h"
#include "platform/scrobbler.h"
#include "ui/convert_dialog.h"
#include "ui/equalizer_dialog.h"
#include "ui/scrobble_dialog.h"
#include "ui/smart_playlist_dialog.h"
#include "ui/tag_editor_dialog.h"
#include "ui/theme.h"
#include "ui/track_view.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QWidgetAction>
#include <QGridLayout>
#include <QColorDialog>
#include <QCursor>
#include <QDir>
#include <QDirIterator>
#include <QFileSystemWatcher>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QRandomGenerator>
#include <QTimer>
#include <QSettings>
#include <QScrollBar>
#include <QShortcut>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace Rootnote {
namespace {

constexpr int artSize = 112;
constexpr int queueWidth = 240;

QToolButton *button(Theme::Glyph glyph, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setProperty("glyph", int(glyph)); // so a theme change can redraw it
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}

QToolButton *textButton(const QString &label, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setText(label);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}

QLabel *label(const QString &name, QWidget *parent)
{
    auto *l = new QLabel(parent);
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText); // song tags must never be read as markup
    return l;
}

QVector<int> idsOf(const QVector<Track> &tracks)
{
    QVector<int> ids;
    for (const Track &t : tracks) ids << t.id;
    return ids;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), library_(new MusicLibrary(this)), playback_(new PlaybackController(this))
{
    setWindowTitle(QStringLiteral("Rootnote"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setAcceptDrops(true);
    setMinimumSize(520, 360);
    resize(720, 480);
    Theme::use(QSettings().value(QStringLiteral("ui/theme")).toString(),
               QSettings().value(QStringLiteral("ui/accent")).toString());
    {
        const QSettings s;
        playback_->setCrossfadeSeconds(s.value(QStringLiteral("playback/crossfade"), 0).toInt());
        playback_->setGaplessEnabled(s.value(QStringLiteral("playback/gapless"), true).toBool());
        const int rg = s.value(QStringLiteral("playback/replaygain"), 0).toInt();
        playback_->setReplayGainMode(static_cast<PlaybackController::ReplayGainMode>(qBound(0, rg, 2)));
        sortField_ = static_cast<SortField>(qBound(0, s.value(QStringLiteral("ui/sort-field"), 0).toInt(), int(SortField::RecentlyAdded)));
        sortAscending_ = s.value(QStringLiteral("ui/sort-asc"), true).toBool();
        EqualizerDialog::loadFromSettings(playback_);
    }
    buildUi();
    buildShortcuts();
    auto *fade = new QTimer(this); // clears a message once it has been up for a while
    connect(fade, &QTimer::timeout, this, [this, last = QString(), age = 0]() mutable {
        age = status_->text() == last ? age + 1 : 0;
        last = status_->text();
        if (age >= 10) status_->clear();
        status_->setVisible(!status_->text().isEmpty());
    });
    fade->start(500);
    watcher_ = new QFileSystemWatcher(this);
    changeTimer_ = new QTimer(this);
    changeTimer_->setSingleShot(true);
    changeTimer_->setInterval(4000); // wait for copying to settle
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, [this] { changeTimer_->start(); });
    connect(changeTimer_, &QTimer::timeout, this, &MainWindow::scanLibrary);
    connect(library_, &MusicLibrary::unsettled, this, [this] { changeTimer_->start(); });
    connect(library_, &MusicLibrary::scanProgress, this, [this](int done, int total) {
        status_->setText(tr("Scanning… %1 of %2").arg(done).arg(total));
    });
    new Mpris(playback_, this);
    scrobbler_ = new Scrobbler(playback_, this);
    scrobbler_->openQueue();
    connect(scrobbler_, &Scrobbler::statusMessage, this, [this](const QString &m) { status_->setText(m); });
    applyLayout(static_cast<LayoutPreset>(qBound(0, QSettings().value(QStringLiteral("ui/layout"), 0).toInt(), int(LayoutPreset::MiniPlayer))));
    applyTheme();

    connect(library_, &MusicLibrary::errorOccurred, this,
            [this](const QString &m) { status_->setText(tr("Library error: %1").arg(m)); });
    connect(library_, &MusicLibrary::importFinished, this, [this](int request, const QVector<int> &ids, int added) {
        status_->setText(ids.isEmpty() ? tr("No supported audio files found") : (added ? tr("New in library: %1").arg(added) : QString()));
        const Pending p = pending_.take(request);
        // External file-manager opens are a fresh temporary listening session.
        // They must not mutate the active saved playlist or inherit its queue.
        if (p.play && p.playlistId < 0 && !ids.isEmpty()) {
            startSession(ids);
            reloadGroups();
            return;
        }
        if (p.playlistId < 0) status_->setText(tr("Library updated"));
        if (p.playlistId >= 0 && !ids.isEmpty()) {
            if (p.replace) savePlaylist(p.playlistId, {});
            const int before = library_->playlistTrackIds(p.playlistId).size();
            const int row = p.row < 0 ? before : qMin(p.row, before);
            insertIntoPlaylist(p.playlistId, ids, row);
            if (p.play)
                playback_->playFrom(library_->tracksByIds(library_->playlistTrackIds(p.playlistId)), row,
                                    QStringLiteral("playlist:%1").arg(p.playlistId));
        }
        reloadGroups();
        refreshTracks();
    });
    connect(playback_, &PlaybackController::currentChanged, this, [this] {
        updateHeader();
        updatePlayingRow();
        refreshLyrics();
    });
    connect(playback_, &PlaybackController::queueChanged, this, &MainWindow::refreshQueue);
    connect(playback_, &PlaybackController::modesChanged, this, &MainWindow::updateModes);
    connect(playback_, &PlaybackController::artworkChanged, this, &MainWindow::updateArtwork);
    connect(playback_, &PlaybackController::errorOccurred, this, [this](const QString &m) { status_->setText(m); });
    connect(playback_, &PlaybackController::stateChanged, this, [this](bool playing) {
        play_->setIcon(Theme::icon(playing ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::OnAccent));
        updateTabDot();
    });
    connect(playback_, &PlaybackController::positionChanged, this, [this](qint64 position, qint64 duration) {
        if (duration <= 0) return;
        total_->setText(formatTime(duration));
        if (seek_->isSliderDown()) return;
        seek_->setMaximum(int(duration));
        seek_->setValue(int(position));
        elapsed_->setText(formatTime(position));
        updateLyricsPosition(position);
    });

    if (library_->open()) restoreSession();
    auto *autosave = new QTimer(this);
    connect(autosave, &QTimer::timeout, this, [this] { if (playback_->isPlaying()) saveSession(); });
    autosave->start(5000);
    connect(playback_, &PlaybackController::stateChanged, this, [this] { saveSession(); });
    auto present = [this] {
        QStringList found;
        for (const QString &folder : musicFolders())
            if (QDir(folder).exists() && !QDir(folder).isEmpty()) found << folder;
        return found;
    };
    auto *drives = new QTimer(this);
    connect(drives, &QTimer::timeout, this, [this, present, last = present()]() mutable {
        const QStringList now = present();
        if (now == last) return;
        last = now;
        scanLibrary();
        refreshTracks();
    });
    drives->start(10000);
    // Deferred so that files given at launch are queued first.
    QTimer::singleShot(0, this, &MainWindow::scanLibrary);
    updateModes();
    updateHeader();
    refreshQueue();
}

void MainWindow::buildUi()
{
    shell_ = new QWidget(this);
    shell_->setObjectName(QStringLiteral("shell"));
    shell_->setAttribute(Qt::WA_StyledBackground);
    shell_->setMouseTracking(true);
    shell_->installEventFilter(this);
    auto *root = shell_;
    outer_ = new QVBoxLayout(root);
    auto *outer = outer_;
    outer->setContentsMargins(1, 1, 1, 5);
    outer->setSpacing(0);

    // Integrated themed title bar with Rootnote logo at far left.
    titleBar_ = new QWidget(root);
    titleBar_->setObjectName(QStringLiteral("titleBar"));
    titleBar_->setAttribute(Qt::WA_StyledBackground);
    titleBar_->setFixedHeight(32);
    titleBar_->setMouseTracking(true);
    titleBar_->installEventFilter(this);
    auto *titleBarLayout = new QHBoxLayout(titleBar_);
    titleBarLayout->setContentsMargins(10, 4, 8, 2);
    titleBarLayout->setSpacing(6);
    auto *winIcon = new QLabel(titleBar_);
    winIcon->setFixedSize(18, 18);
    winIcon->setAlignment(Qt::AlignCenter);
    winIcon->setPixmap(Theme::appLogo(18, devicePixelRatioF()));
    titleBarLayout->addWidget(winIcon);
    winTitle_ = label(QStringLiteral("winTitle"), titleBar_);
    winTitle_->setText(QStringLiteral("Rootnote"));
    titleBarLayout->addWidget(winTitle_);
    titleBarLayout->addStretch();

    auto makeWinBtn = [&](Theme::Glyph glyph, const QString &tip, const char *name) {
        auto *b = button(glyph, tip, titleBar_);
        b->setObjectName(QLatin1String(name));
        b->setIconSize({11, 11});
        b->setFixedSize(28, 24);
        return b;
    };
    minimize_ = makeWinBtn(Theme::Glyph::Minimize, tr("Minimize"), "winBtn");
    maximize_ = makeWinBtn(Theme::Glyph::Maximize, tr("Maximize"), "winBtn");
    closeBtn_ = makeWinBtn(Theme::Glyph::Close, tr("Close"), "winClose");
    connect(minimize_, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maximize_, &QToolButton::clicked, this, [this] {
        if (collapsed_) return;
        if (isMaximized()) showNormal();
        else showMaximized();
    });
    connect(closeBtn_, &QToolButton::clicked, this, &QWidget::close);
    titleBarLayout->addWidget(minimize_);
    titleBarLayout->addWidget(maximize_);
    titleBarLayout->addWidget(closeBtn_);
    outer->addWidget(titleBar_);

    // Header: what is playing comes first.
    auto *header = new QWidget(root);
    header->setObjectName(QStringLiteral("header"));
    header->setAttribute(Qt::WA_StyledBackground);
    header->setMouseTracking(true);
    header->installEventFilter(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(12, 4, 12, 8);
    headerLayout->setSpacing(12);

    artwork_ = label(QStringLiteral("artwork"), header);
    artwork_->setFixedSize(artSize, artSize);
    artwork_->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(artwork_, 0, Qt::AlignTop);

    auto *info = new QVBoxLayout;
    info->setSpacing(4);
    headerLayout->addLayout(info, 1);

    auto *windowRow = new QHBoxLayout;
    windowRow->addStretch();
    info->addLayout(windowRow);
    auto *titleRow = new QHBoxLayout;
    auto *names = new QVBoxLayout;
    names->setSpacing(0);
    title_ = new ElidedLabel(header);
    title_->setObjectName(QStringLiteral("title"));
    subtitle_ = new ElidedLabel(header);
    subtitle_->setObjectName(QStringLiteral("subtitle"));
    for (QLabel *l : {title_, subtitle_}) l->setTextFormat(Qt::PlainText);
    for (QLabel *l : {title_, subtitle_}) l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    names->addWidget(title_);
    names->addWidget(subtitle_);
    titleRow->addLayout(names, 1);
    auto *menuButton = button(Theme::Glyph::Menu, tr("Menu"), header);
    auto *themeButton = button(Theme::Glyph::Palette, tr("Colours"), header);
    collapse_ = button(Theme::Glyph::Collapse, tr("Hide playlist (Ctrl+P)"), header);
    mode_ = button(Theme::Glyph::Library, tr("Library mode (Ctrl+L)"), header);
    mode_->setCheckable(true);
    windowRow->addWidget(mode_);
    windowRow->addWidget(collapse_);
    themeButton->hide(); // colours stay available in the menu
    heart_ = textButton(QStringLiteral("♡"), header);
    heart_->setAccessibleName(tr("Favorite"));
    heart_->setToolTip(tr("Add or remove favorite (Ctrl+D)"));
    connect(heart_, &QToolButton::clicked, this, &MainWindow::toggleFavorite);
    titleRow->addWidget(heart_, 0, Qt::AlignTop);
    windowRow->addWidget(menuButton);
    info->addLayout(titleRow);

    auto *seekRow = new QHBoxLayout;
    elapsed_ = label(QStringLiteral("time"), header);
    total_ = label(QStringLiteral("time"), header);
    seek_ = new SeekSlider(header);
    seek_->setAccessibleName(tr("Position"));
    seekRow->addWidget(elapsed_);
    seekRow->addWidget(seek_, 1);
    seekRow->addWidget(total_);
    info->addLayout(seekRow);

    auto *controls = new QHBoxLayout;
    shuffle_ = button(Theme::Glyph::Shuffle, tr("Shuffle (Ctrl+S)"), header);
    shuffle_->setCheckable(true);
    auto *previous = button(Theme::Glyph::Previous, tr("Previous (Ctrl+Left)"), header);
    play_ = button(Theme::Glyph::Play, tr("Play or pause (Space)"), header);
    play_->setIcon(Theme::icon(Theme::Glyph::Play, Theme::OnAccent));
    play_->setObjectName(QStringLiteral("play"));
    play_->setFixedSize(46, 36);
    auto *next = button(Theme::Glyph::Next, tr("Next (Ctrl+Right)"), header);
    repeat_ = button(Theme::Glyph::Repeat, tr("Repeat"), header);
    repeat_->setCheckable(true);
    volume_ = new SeekSlider(header);
    volume_->setRange(0, 100);
    volume_->setFixedWidth(100);
    volume_->setAccessibleName(tr("Volume"));
    volume_->setToolTip(tr("Volume"));
    controls->addWidget(shuffle_);
    controls->addWidget(previous);
    controls->addWidget(play_);
    controls->addWidget(next);
    controls->addWidget(repeat_);
    controls->addSpacing(24);
    controls->addWidget(volume_);
    controls->addStretch();
    info->addLayout(controls);
    outer->addWidget(header);
    header_ = header;
    body_ = new QWidget(root); // everything that collapses away
    auto *bodyLayout = new QVBoxLayout(body_);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    // Middle: sidebar and groups (library mode), the list, the queue drawer.
    auto *middle = new QHBoxLayout;
    middle->setSpacing(1);
    sidebar_ = new QListWidget(root);
    sidebar_->setObjectName(QStringLiteral("sidebar"));
    sidebar_->addItems({tr("Listening"), tr("All tracks"), tr("Artists"), tr("Albums"), tr("Genres"),
                        tr("Folders"), tr("Favorites"), tr("Recently added")});
    sidebar_->setFixedWidth(170);
    sidebar_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebar_->setCurrentRow(0);
    sidebar_->hide();
    groups_ = new QListWidget(root);
    groups_->setObjectName(QStringLiteral("groups"));
    groups_->setFixedWidth(180);
    groups_->hide();
    middle->addWidget(sidebar_);
    middle->addWidget(groups_);

    auto *center = new QVBoxLayout;
    center->setSpacing(0);
    tabRow_ = new QWidget(root);
    auto *tabLayout = new QHBoxLayout(tabRow_);
    tabLayout->setContentsMargins(0, 0, 4, 0);
    tabs_ = new PlaylistTabs(tabRow_);
    tabs_->setExpanding(false);
    tabs_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    tabs_->setDrawBase(false);
    tabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    addTab_ = textButton(QStringLiteral("+"), tabRow_);
    addTab_->setToolTip(tr("New playlist (Ctrl+T)"));
    tabLayout->addWidget(tabs_);
    tabLayout->addWidget(addTab_);
    tabLayout->addStretch();
    center->addWidget(tabRow_);

    search_ = new QLineEdit(root);
    search_->setPlaceholderText(tr("Search title, artist or album (Esc to close)"));
    search_->setClearButtonEnabled(true);
    search_->hide();
    center->addWidget(search_);

    viewBar_ = new QWidget(root);
    viewBar_->setObjectName(QStringLiteral("viewBar"));
    viewBar_->setAttribute(Qt::WA_StyledBackground);
    auto *barLayout = new QHBoxLayout(viewBar_);
    barLayout->setContentsMargins(10, 4, 6, 4);
    back_ = textButton(tr("‹ Albums"), viewBar_);
    viewTitle_ = new ElidedLabel(viewBar_);
    viewTitle_->setObjectName(QStringLiteral("viewTitle"));
    viewTitle_->setTextFormat(Qt::PlainText);
    auto *playAll = textButton(tr("Play"), viewBar_);
    auto *shuffleAll = textButton(tr("Shuffle"), viewBar_);
    connect(playAll, &QToolButton::clicked, this, [this] { playView(false); });
    connect(shuffleAll, &QToolButton::clicked, this, [this] { playView(true); });
    barLayout->addWidget(back_);
    albumCover_ = new QLabel(viewBar_);
    albumCover_->setFixedSize(72, 72);
    albumCover_->setScaledContents(true);
    albumMeta_ = label(QStringLiteral("summary"), viewBar_);
    barLayout->addWidget(albumCover_);
    barLayout->addWidget(viewTitle_, 1);
    barLayout->addWidget(albumMeta_);
    sortBox_ = new QComboBox(viewBar_);
    sortBox_->setToolTip(tr("Sort tracks"));
    sortBox_->addItem(tr("Sort: Default"), int(SortField::Default));
    sortBox_->addItem(tr("Sort: Title"), int(SortField::Title));
    sortBox_->addItem(tr("Sort: Artist"), int(SortField::Artist));
    sortBox_->addItem(tr("Sort: Album"), int(SortField::Album));
    sortBox_->addItem(tr("Sort: Year"), int(SortField::Year));
    sortBox_->addItem(tr("Sort: Duration"), int(SortField::Duration));
    sortBox_->addItem(tr("Sort: Added"), int(SortField::RecentlyAdded));
    sortBox_->setCurrentIndex(int(sortField_));
    sortDir_ = textButton(sortAscending_ ? QStringLiteral("↑") : QStringLiteral("↓"), viewBar_);
    sortDir_->setToolTip(sortAscending_ ? tr("Ascending") : tr("Descending"));
    auto onSortChanged = [this] {
        sortField_ = static_cast<SortField>(sortBox_->currentData().toInt());
        QSettings().setValue(QStringLiteral("ui/sort-field"), int(sortField_));
        QSettings().setValue(QStringLiteral("ui/sort-asc"), sortAscending_);
        sortDir_->setText(sortAscending_ ? QStringLiteral("↑") : QStringLiteral("↓"));
        sortDir_->setToolTip(sortAscending_ ? tr("Ascending") : tr("Descending"));
        refreshTracks();
        if (playback_->contextKey() == viewKey()) playback_->updateContext(unfiltered_);
    };
    connect(sortBox_, &QComboBox::currentIndexChanged, this, onSortChanged);
    connect(sortDir_, &QToolButton::clicked, this, [this, onSortChanged] {
        sortAscending_ = !sortAscending_;
        onSortChanged();
    });
    barLayout->addWidget(sortBox_);
    barLayout->addWidget(sortDir_);
    barLayout->addWidget(playAll);
    barLayout->addWidget(shuffleAll);
    viewBar_->setMinimumHeight(44);
    viewBar_->hide();
    center->addWidget(viewBar_);

    albums_ = new QListWidget(root);
    albums_->setObjectName(QStringLiteral("albums"));
    albums_->setViewMode(QListView::IconMode);
    albums_->setResizeMode(QListView::Adjust);
    albums_->setMovement(QListView::Static);
    albums_->setIconSize({132, 132});
    albums_->setGridSize({156, 188});
    albums_->setWordWrap(true);
    albums_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    albums_->setDragDropMode(QAbstractItemView::NoDragDrop);
    albums_->hide();
    center->addWidget(albums_, 1);
    coverTimer_ = new QTimer(this);
    connect(coverTimer_, &QTimer::timeout, this, &MainWindow::loadNextCover);

    model_ = new TrackModel(this);
    view_ = new TrackView(root);
    view_->setModel(model_);
    center->addWidget(view_, 1);
    backCard_ = textButton(QString(), root);
    backCard_->setObjectName(QStringLiteral("back"));
    backCard_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    backCard_->hide();
    connect(backCard_, &QToolButton::clicked, this, &MainWindow::goBack);
    center->addWidget(backCard_);
    middle->addLayout(center, 1);

    queuePanel_ = new QWidget(root);
    queuePanel_->setObjectName(QStringLiteral("queuePanel"));
    queuePanel_->setAttribute(Qt::WA_StyledBackground);
    queuePanel_->setFixedWidth(queueWidth);
    auto *queueLayout = new QVBoxLayout(queuePanel_);
    auto *queueHeader = new QHBoxLayout;
    queueHeader->addWidget(new QLabel(tr("Up next"), queuePanel_));
    queueHeader->addStretch();
    auto *clear = textButton(tr("Clear"), queuePanel_);
    queueHeader->addWidget(clear);
    queueLayout->addLayout(queueHeader);
    queueList_ = new QListWidget(queuePanel_);
    queueList_->setObjectName(QStringLiteral("queue"));
    queueList_->setToolTip(tr("Press Delete to remove a queued track"));
    queueLayout->addWidget(queueList_);
    queueList_->setDragDropMode(QAbstractItemView::InternalMove);
    connect(queueList_->model(), &QAbstractItemModel::rowsMoved, this, [this] {
        QVector<Track> order;
        for (int i = 0; i < queueList_->count(); ++i) {
            const int old = queueList_->item(i)->data(Qt::UserRole).toInt();
            if (old < playback_->queue().size()) order << playback_->queue().at(old);
        }
        // Applied after the drop finishes, because it rebuilds the list.
        QTimer::singleShot(0, this, [this, order] { playback_->setQueue(order); });
    });
    queuePanel_->hide();
    middle->addWidget(queuePanel_);

    lyricsPanel_ = new QWidget(root);
    lyricsPanel_->setObjectName(QStringLiteral("lyricsPanel"));
    lyricsPanel_->setAttribute(Qt::WA_StyledBackground);
    lyricsPanel_->setFixedWidth(260);
    auto *lyricsLayout = new QVBoxLayout(lyricsPanel_);
    auto *lyricsHeader = new QHBoxLayout;
    lyricsHeader->addWidget(new QLabel(tr("Lyrics"), lyricsPanel_));
    lyricsHeader->addStretch();
    auto *closeLyrics = textButton(QStringLiteral("×"), lyricsPanel_);
    connect(closeLyrics, &QToolButton::clicked, this, [this] { setLyricsVisible(false); });
    lyricsHeader->addWidget(closeLyrics);
    lyricsLayout->addLayout(lyricsHeader);
    lyricsList_ = new QListWidget(lyricsPanel_);
    lyricsList_->setObjectName(QStringLiteral("lyricsList"));
    lyricsList_->setWordWrap(true);
    lyricsList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(lyricsList_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item || !currentLyrics_.synced) return;
        const qint64 ms = item->data(Qt::UserRole).toLongLong();
        if (ms >= 0) playback_->seek(ms);
    });
    lyricsLayout->addWidget(lyricsList_, 1);
    lyricsPanel_->hide();
    middle->addWidget(lyricsPanel_);

    bodyLayout->addLayout(middle, 1);

    auto *footer = new QWidget(root);
    footer->setObjectName(QStringLiteral("footer"));
    footer->setAttribute(Qt::WA_StyledBackground);
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(12, 4, 8, 4);
    summary_ = label(QStringLiteral("summary"), footer);
    status_ = label(QStringLiteral("status"), footer);
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    queueButton_ = textButton(tr("Queue"), footer);
    queueButton_->setCheckable(true);
    auto *add = textButton(tr("Add"), footer);
    footerLayout->addWidget(summary_);
    footerLayout->addSpacing(12);
    footerLayout->addWidget(status_, 1);
    saveAs_ = textButton(tr("Save as playlist"), footer);
    connect(saveAs_, &QToolButton::clicked, this, [this] {
        const QVector<int> ids = library_->playlistTrackIds(0);
        if (ids.isEmpty()) return;
        const QString name = QInputDialog::getText(this, tr("Save as playlist"), tr("Name")).trimmed();
        if (name.isEmpty()) return;
        const int id = library_->createPlaylist(name);
        if (id < 0 || !library_->setPlaylistTracks(id, ids)) return;
        reloadTabs(0);
        status_->setText(tr("Saved playlist %1").arg(name));
    });
    for (QToolButton *b : {saveAs_, queueButton_, add}) b->setObjectName(QStringLiteral("pill"));
    footerLayout->addWidget(saveAs_);
    footerLayout->addWidget(add);
    bodyLayout->addWidget(footer);
    outer->addWidget(body_, 1);
    // Each control sits next to the thing it affects.
    playAll_ = playAll;
    shuffleAll_ = shuffleAll;
    addButton_ = add;
    add->setText(tr("+ Add"));
    barLayout->insertWidget(barLayout->indexOf(playAll), saveAs_);
    barLayout->insertWidget(barLayout->indexOf(playAll), add);
    center->addWidget(status_);
    center->addWidget(backCard_); // resume action stays at the bottom of the content area
    summary_->hide(); // shown as part of the list heading
    footer->hide();

    side_ = new QWidget(root);
    side_->setFixedWidth(170);
    auto *sideLayout = new QVBoxLayout(side_);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    playlists_ = new QListWidget(side_);
    playlists_->setObjectName(QStringLiteral("sidebar"));
    playlists_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    playlists_->setContextMenuPolicy(Qt::CustomContextMenu);
    playlists_->setAcceptDrops(true);
    playlists_->viewport()->installEventFilter(this);
    auto *newList = textButton(tr("+ New playlist"), side_);
    connect(newList, &QToolButton::clicked, this, &MainWindow::newPlaylist);
    auto *newSmart = textButton(tr("+ Smart playlist"), side_);
    connect(newSmart, &QToolButton::clicked, this, &MainWindow::createSmartPlaylist);
    sideLayout->addWidget(new QLabel(tr("  PLAYLISTS"), side_));
    sideLayout->addWidget(playlists_);
    sideLayout->addWidget(newList);
    sideLayout->addWidget(newSmart);
    sideLayout->addWidget(new QLabel(tr("  BROWSE"), side_));
    sideLayout->addWidget(sidebar_, 1);
    sidebar_->item(0)->setHidden(true); // playlists are listed above instead
    middle->insertWidget(0, side_);
    side_->hide();
    connect(playlists_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item) return;
        const bool isSmart = item->data(Qt::UserRole).toInt() == 1;
        const int target = item->data(Qt::UserRole + 1).toInt();
        QTimer::singleShot(0, this, [this, isSmart, target] {
            if (isSmart) {
                activeSmartId_ = target;
                source_ = Source::SmartPlaylist;
                groups_->hide();
                refreshTracks();
            } else {
                sidebar_->setCurrentRow(0);
                tabs_->setCurrentIndex(target);
            }
        });
    });
    connect(playlists_, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QListWidgetItem *item = playlists_->itemAt(pos);
        if (!item) return;
        const bool isSmart = item->data(Qt::UserRole).toInt() == 1;
        const int target = item->data(Qt::UserRole + 1).toInt();
        if (isSmart) {
            QMenu m(this);
            QAction *edit = m.addAction(tr("Edit rules…"));
            QAction *exp = m.addAction(tr("Export (.m3u8)…"));
            QAction *del = m.addAction(tr("Delete smart playlist"));
            QAction *picked = m.exec(QCursor::pos());
            if (picked == edit) {
                editSmartPlaylist(target);
            } else if (picked == exp) {
                for (const SmartPlaylist &sp : library_->smartPlaylists())
                    if (sp.id == target)
                        exportPlaylist(sp.name, MusicLibrary::evaluateSmartPlaylist(sp, availableTracks()));
            } else if (picked == del) {
                library_->deleteSmartPlaylist(target);
                if (source_ == Source::SmartPlaylist && activeSmartId_ == target) {
                    activeSmartId_ = -1;
                    sidebar_->setCurrentRow(0);
                }
                syncPlaylists();
                refreshTracks();
            }
            return;
        }
        if (target >= 0 && target < tabs_->count())
            emit tabs_->customContextMenuRequested(tabs_->tabRect(target).center());
    });

    setCentralWidget(root);

    // Menus
    auto *addMenu = new QMenu(this);
    addMenu->addAction(tr("Add files…"), this, &MainWindow::chooseFiles);
    addMenu->addAction(tr("Add folder…"), this, &MainWindow::chooseFolder);
    add->setMenu(addMenu);
    add->setPopupMode(QToolButton::InstantPopup);

    auto *menu = new QMenu(this);
    menu->addActions(addMenu->actions());
    menu->addAction(tr("New playlist"), this, &MainWindow::newPlaylist);
    menu->addAction(tr("New smart playlist…"), this, &MainWindow::createSmartPlaylist);
    menu->addAction(tr("Import playlist (.m3u/.m3u8)…"), this, [this] { importM3uPlaylist(); });
    menu->addAction(tr("Export current view (.m3u8)…"), this, [this] {
        const QString name = viewTitle_->text().isEmpty() ? QStringLiteral("playlist") : viewTitle_->text();
        exportPlaylist(name, unfiltered_);
    });
    menu->addAction(tr("Add music folder to library…"), this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Music folder"));
        if (folder.isEmpty()) return;
        QStringList folders = musicFolders();
        if (!folders.contains(folder)) folders << folder;
        QSettings().setValue(QStringLiteral("library/folders"), folders);
        scanLibrary();
    });
    menu->addAction(tr("Rescan library"), this, &MainWindow::scanLibrary);
    menu->addSeparator();
    menu->addAction(tr("Undo (Ctrl+Z)"), this, &MainWindow::undo);
    menu->addAction(tr("Library mode"), this, [this] { setExpanded(!expanded_); });
    menu->addAction(tr("Search"), this, [this] { showSearch(true); });
    menu->addSeparator();
    menu->addAction(tr("Equalizer… (Ctrl+E)"), this, &MainWindow::openEqualizer);

    auto *crossfadeMenu = menu->addMenu(tr("Crossfade"));
    auto *cfGroup = new QActionGroup(crossfadeMenu);
    for (int secs : {0, 2, 4, 6, 8}) {
        QAction *a = crossfadeMenu->addAction(secs == 0 ? tr("Off") : tr("%1 s").arg(secs));
        a->setCheckable(true);
        a->setChecked(playback_->crossfadeSeconds() == secs);
        cfGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, secs] {
            playback_->setCrossfadeSeconds(secs);
            QSettings().setValue(QStringLiteral("playback/crossfade"), secs);
            status_->setText(secs == 0 ? tr("Crossfade off") : tr("Crossfade: %1 s").arg(secs));
        });
    }

    QAction *gaplessAct = menu->addAction(tr("Gapless playback"));
    gaplessAct->setCheckable(true);
    gaplessAct->setChecked(playback_->isGaplessEnabled());
    connect(gaplessAct, &QAction::toggled, this, [this](bool on) {
        playback_->setGaplessEnabled(on);
        QSettings().setValue(QStringLiteral("playback/gapless"), on);
        status_->setText(on ? tr("Gapless playback on") : tr("Gapless playback off"));
    });

    auto *rgMenu = menu->addMenu(tr("ReplayGain"));
    auto *rgGroup = new QActionGroup(rgMenu);
    const QList<QPair<PlaybackController::ReplayGainMode, QString>> rgModes = {
        {PlaybackController::ReplayGainMode::Off, tr("Off")},
        {PlaybackController::ReplayGainMode::Track, tr("Track")},
        {PlaybackController::ReplayGainMode::Album, tr("Album")},
    };
    for (const auto &entry : rgModes) {
        QAction *a = rgMenu->addAction(entry.second);
        a->setCheckable(true);
        a->setChecked(playback_->replayGainMode() == entry.first);
        rgGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, mode = entry.first, label = entry.second] {
            playback_->setReplayGainMode(mode);
            QSettings().setValue(QStringLiteral("playback/replaygain"), int(mode));
            status_->setText(tr("ReplayGain: %1").arg(label));
        });
    }

    menu->addSeparator();
    menu->addAction(tr("Lyrics (Ctrl+Y)"), this, [this] { setLyricsVisible(!lyricsPanel_->isVisible()); });
    menu->addAction(tr("Scrobbling…"), this, &MainWindow::openScrobbling);

    auto *layoutMenu = menu->addMenu(tr("Layout"));
    auto *layoutGroup = new QActionGroup(layoutMenu);
    const QList<QPair<LayoutPreset, QString>> layouts = {
        {LayoutPreset::Classic, tr("Classic")},
        {LayoutPreset::CompactDense, tr("Compact Dense")},
        {LayoutPreset::Spacious, tr("Spacious")},
        {LayoutPreset::MiniPlayer, tr("Mini Player")},
    };
    const int savedLayout = QSettings().value(QStringLiteral("ui/layout"), 0).toInt();
    for (const auto &entry : layouts) {
        QAction *a = layoutMenu->addAction(entry.second);
        a->setCheckable(true);
        a->setChecked(savedLayout == int(entry.first));
        layoutGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, preset = entry.first, label = entry.second] {
            applyLayout(preset);
            QSettings().setValue(QStringLiteral("ui/layout"), int(preset));
            status_->setText(tr("Layout: %1").arg(label));
        });
    }

    auto *themes = new QMenu(tr("Colours"), this);
    buildThemeMenu(themes);
    menu->addMenu(themes);
    themeButton->setMenu(themes);
    themeButton->setPopupMode(QToolButton::InstantPopup);
    menu->addAction(tr("Show or hide playlist"), this, [this] { setCollapsed(!collapsed_); });
    QAction *denseRows = menu->addAction(tr("Dense track list"));
    denseRows->setCheckable(true);
    auto setDense = [this](bool on) {
        static_cast<TrackDelegate *>(view_->itemDelegate())->dense = on;
        view_->doItemsLayout();
        QSettings().setValue(QStringLiteral("ui/dense"), on);
    };
    connect(denseRows, &QAction::toggled, this, setDense);
    denseRows->setChecked(QSettings().value(QStringLiteral("ui/dense"), false).toBool());
    QAction *motion = menu->addAction(tr("Reduce motion"));
    motion->setCheckable(true);
    reduceMotion_ = QSettings().value(QStringLiteral("ui/reduce-motion"), false).toBool();
    motion->setChecked(reduceMotion_);
    connect(motion, &QAction::toggled, this, [this](bool on) {
        reduceMotion_ = on;
        QSettings().setValue(QStringLiteral("ui/reduce-motion"), on);
    });
    menu->addSeparator();
    menu->addAction(tr("Quit"), this, &QWidget::close);
    menuButton->setMenu(menu);
    menuButton->setPopupMode(QToolButton::InstantPopup);

    // Wiring
    connect(mode_, &QToolButton::clicked, this, [this] { setExpanded(!expanded_); });
    connect(back_, &QToolButton::clicked, this, [this] {
        openAlbum_.clear();
        refreshTracks();
    });
    connect(albums_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        openAlbum_ = item->data(Qt::UserRole).toString();
        search_->clear();
        refreshTracks();
    });
    connect(albums_, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        openAlbum_ = item->data(Qt::UserRole).toString();
        refreshTracks();
    });
    connect(collapse_, &QToolButton::clicked, this, [this] { setCollapsed(!collapsed_); });
    connect(play_, &QToolButton::clicked, this, &MainWindow::playOrPause);
    connect(previous, &QToolButton::clicked, playback_, &PlaybackController::previous);
    connect(next, &QToolButton::clicked, playback_, &PlaybackController::next);
    connect(shuffle_, &QToolButton::clicked, playback_, &PlaybackController::setShuffle);
    connect(repeat_, &QToolButton::clicked, this, [this] {
        using R = PlaybackController::Repeat;
        const R mode = playback_->repeat();
        playback_->setRepeat(mode == R::Off ? R::All : mode == R::All ? R::One : R::Off);
    });
    connect(volume_, &QSlider::valueChanged, playback_, &PlaybackController::setVolume);
    connect(seek_, &QSlider::sliderMoved, this, [this](int v) { elapsed_->setText(formatTime(v)); });
    connect(seek_, &QSlider::sliderReleased, this, [this] { playback_->seek(seek_->value()); });
    connect(seek_, &QSlider::actionTriggered, this, [this](int action) {
        if (action != QAbstractSlider::SliderMove) playback_->seek(seek_->sliderPosition()); // keyboard, wheel
    });
    connect(search_, &QLineEdit::textChanged, this, &MainWindow::refreshTracks);
    connect(tabs_, &QTabBar::currentChanged, this, &MainWindow::refreshTracks);
    connect(tabs_, &QTabBar::tabBarClicked, this, [this](int tab) {
        if (tab >= 0 && source_ != Source::Playlist) sidebar_->setCurrentRow(0);
    });
    connect(addTab_, &QToolButton::clicked, this, &MainWindow::newPlaylist);
    connect(sidebar_, &QListWidget::currentRowChanged, this, [this](int row) {
        source_ = static_cast<Source>(row);
        openAlbum_.clear();
        reloadGroups();
        refreshTracks();
    });
    connect(groups_, &QListWidget::currentRowChanged, this, &MainWindow::refreshTracks);
    connect(view_, &QListView::activated, this, [this](const QModelIndex &i) { playRow(i.row()); });
    connect(view_, &QWidget::customContextMenuRequested, this, &MainWindow::showContextMenu);
    connect(view_, &TrackView::rowsMoved, this, &MainWindow::moveRows);
    connect(view_, &TrackView::filesDropped, this, [this](const QStringList &paths, int row) {
        QStringList media;
        for (const QString &p : paths) {
            const QString ext = QFileInfo(p).suffix().toLower();
            if (ext == QLatin1String("m3u") || ext == QLatin1String("m3u8")) importM3uPlaylist(p);
            else media << p;
        }
        if (!media.isEmpty())
            importInto(media, source_ == Source::Playlist ? activePlaylist() : -1, search_->text().isEmpty() ? row : -1, false, false);
    });
    connect(view_, &TrackView::idsDropped, this, [this](const QVector<int> &ids, int row) {
        insertIntoPlaylist(activePlaylist(), ids, search_->text().isEmpty() ? row : -1);
    });
    connect(tabs_, &PlaylistTabs::filesDroppedOnTab, this, [this](int tab, const QStringList &paths) {
        importInto(paths, tabs_->tabData(tab).toInt(), -1, false, false);
    });
    connect(tabs_, &PlaylistTabs::idsDroppedOnTab, this, [this](int tab, const QVector<int> &ids) {
        insertIntoPlaylist(tabs_->tabData(tab).toInt(), ids, -1);
    });
    connect(tabs_, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const int tab = tabs_->tabAt(pos);
        if (tab < 0) return;
        const int id = tabs_->tabData(tab).toInt();
        QMenu m(this);
        QAction *rename = m.addAction(tr("Rename…"));
        QAction *exp = m.addAction(tr("Export (.m3u8)…"));
        QAction *remove = m.addAction(tr("Delete playlist"));
        rename->setEnabled(id != 0);
        remove->setEnabled(id != 0 && tabs_->count() > 2);
        QAction *picked = m.exec(QCursor::pos());
        if (picked == exp) {
            exportPlaylist(tabs_->tabText(tab), library_->tracksByIds(library_->playlistTrackIds(id)));
        } else if (picked == rename) {
            const QString name = QInputDialog::getText(this, tr("Rename playlist"), tr("Name"), QLineEdit::Normal,
                                                       tabs_->tabText(tab)).trimmed();
            if (!name.isEmpty()) {
                library_->renamePlaylist(id, name);
                reloadTabs(activePlaylist()); // shows the name actually stored
            }
        } else if (picked == remove
                   && QMessageBox::question(this, tr("Delete playlist"),
                                            tr("Delete \"%1\"? The music files are not touched.").arg(tabs_->tabText(tab)))
                          == QMessageBox::Yes) {
            library_->deletePlaylist(id);
            undo_.clear();
            reloadTabs(-1);
        }
    });
    connect(queueButton_, &QToolButton::toggled, this, &MainWindow::setQueueVisible);
    connect(clear, &QToolButton::clicked, this, [this] {
        rememberQueue();
        playback_->clearQueue();
    });
}

// A grid of swatches, plus the person's own accent colour.
void MainWindow::buildThemeMenu(QMenu *menu)
{
    auto *grid = new QWidget(menu);
    auto *layout = new QGridLayout(grid);
    layout->setContentsMargins(6, 6, 6, 2);
    int i = 0;
    for (const Theme::Palette &p : Theme::palettes()) {
        const QString name = QString::fromLatin1(p.name);
        auto *swatch = new QToolButton(grid);
        swatch->setIcon(Theme::swatch(p));
        swatch->setIconSize({36, 36});
        swatch->setText(name);
        swatch->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        swatch->setFixedWidth(78);
        swatch->setCursor(Qt::PointingHandCursor);
        connect(swatch, &QToolButton::clicked, this, [this, menu, name] {
            chooseTheme(name);
            menu->close();
        });
        layout->addWidget(swatch, i / 3, i % 3);
        ++i;
    }
    auto *holder = new QWidgetAction(menu);
    holder->setDefaultWidget(grid);
    menu->addAction(holder);
    menu->addSeparator();
    menu->addAction(tr("Pick my own accent colour…"), this, [this] {
        const QColor picked = QColorDialog::getColor(QColor(Theme::Accent), this, tr("Accent colour"));
        if (picked.isValid())
            chooseTheme(QSettings().value(QStringLiteral("ui/theme")).toString(), picked.name());
    });
}

void MainWindow::chooseTheme(const QString &name, const QString &accent)
{
    QSettings s;
    s.setValue(QStringLiteral("ui/theme"), name);
    s.setValue(QStringLiteral("ui/accent"), accent); // a new theme clears a custom accent
    Theme::use(name, accent);
    applyTheme();
}

// Shrinks the window to the player alone. Playback is not touched.
void MainWindow::setCollapsed(bool collapsed)
{
    if (collapsed == collapsed_) return;
    collapsed_ = collapsed;
    if (collapsed) {
        if (isMaximized() || isFullScreen()) showNormal();
        fullHeight_ = height();
        body_->hide();
        const int h = titleBar_->sizeHint().height() + header_->sizeHint().height() + 2;
        setMinimumHeight(h);
        setMaximumHeight(h);
        resize(width(), h);
    } else {
        setMaximumHeight(QWIDGETSIZE_MAX);
        setMinimumHeight(360);
        body_->show();
        resize(width(), fullHeight_);
    }
    collapse_->setProperty("glyph", int(collapsed ? Theme::Glyph::Expand : Theme::Glyph::Collapse));
    collapse_->setIcon(Theme::icon(collapsed ? Theme::Glyph::Expand : Theme::Glyph::Collapse, Theme::Muted));
    collapse_->setToolTip(collapsed ? tr("Show playlist (Ctrl+P)") : tr("Hide playlist (Ctrl+P)"));
    updateShellChrome();
}

void MainWindow::updateShellChrome()
{
    const bool max = isMaximized() || isFullScreen();
    if (outer_) outer_->setContentsMargins(max ? 0 : 1, max ? 0 : 1, max ? 0 : 1, max ? 0 : (collapsed_ ? 1 : 5));
    for (QWidget *w : {shell_, titleBar_, header_}) {
        if (!w) continue;
        w->setProperty("maximized", max);
        w->setProperty("collapsed", collapsed_);
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
    if (maximize_) {
        const auto glyph = max ? Theme::Glyph::Restore : Theme::Glyph::Maximize;
        maximize_->setProperty("glyph", int(glyph));
        maximize_->setIcon(Theme::icon(glyph, Theme::Muted));
        maximize_->setToolTip(max ? tr("Restore") : tr("Maximize"));
        maximize_->setEnabled(!collapsed_);
    }
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) updateShellChrome();
}

Qt::Edges MainWindow::resizeEdges(const QPoint &pos) const
{
    if (isMaximized() || isFullScreen()) return {};
    constexpr int margin = 6;
    Qt::Edges edges;
    if (pos.x() <= margin) edges |= Qt::LeftEdge;
    else if (pos.x() >= width() - margin) edges |= Qt::RightEdge;
    if (!collapsed_) {
        if (pos.y() <= margin) edges |= Qt::TopEdge;
        else if (pos.y() >= height() - margin) edges |= Qt::BottomEdge;
    }
    return edges;
}

void MainWindow::applyLayout(LayoutPreset preset)
{
    layoutPreset_ = preset;
    const bool dense = (preset == LayoutPreset::CompactDense);
    static_cast<TrackDelegate *>(view_->itemDelegate())->dense = dense;
    view_->doItemsLayout();

    artSize_ = preset == LayoutPreset::Spacious ? 144
             : preset == LayoutPreset::CompactDense ? 88
             : preset == LayoutPreset::MiniPlayer ? 64
             : 112;
    artwork_->setFixedSize(artSize_, artSize_);
    if (auto *hl = qobject_cast<QHBoxLayout *>(header_->layout())) {
        const int pad = preset == LayoutPreset::Spacious ? 14 : preset == LayoutPreset::CompactDense ? 8 : 12;
        hl->setContentsMargins(pad, 4, pad, preset == LayoutPreset::Spacious ? 12 : 8);
    }
    if (playback_->hasTrack()) updateArtwork(coverFor(playback_->current().path));
    setCollapsed(preset == LayoutPreset::MiniPlayer);
    applyTheme();
}

void MainWindow::applyTheme()
{
    const int titlePx = layoutPreset_ == LayoutPreset::Spacious ? 20
                      : layoutPreset_ == LayoutPreset::MiniPlayer ? 15 : 18;
    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral("QToolButton#pill, QToolButton#back { background: %1; border-radius: 7px; padding: 5px 14px; }"
                                   "QToolButton#back { margin: 4px 8px; padding: 5px 10px; text-align: left; }")
                        .arg(QColor(Theme::Raised).name())
                  + QStringLiteral("QLabel#title { font-size: %1px; font-weight: 600; }").arg(titlePx));
    for (QToolButton *b : findChildren<QToolButton *>())
        if (b->property("glyph").isValid())
            b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()), Theme::Text));
    for (QToolButton *b : {mode_, collapse_, minimize_, maximize_, closeBtn_})
        if (b) b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()), Theme::Muted));
    for (QToolButton *b : findChildren<QToolButton *>())
        if (b->property("glyph").isValid() && b->property("glyph").toInt() == int(Theme::Glyph::Menu))
            b->setIcon(Theme::icon(Theme::Glyph::Menu, Theme::Muted));
    play_->setIcon(Theme::icon(playback_->isPlaying() ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::OnAccent));
    updateShellChrome();
    updateModes();
    if (eqDialog_) eqDialog_->refreshTheme();
    view_->viewport()->update();
    if (albums_->isVisible()) reloadAlbums(); // placeholders use theme colours
}

void MainWindow::buildShortcuts()
{
    auto add = [this](const QKeySequence &key, auto slot) {
        connect(new QShortcut(key, this), &QShortcut::activated, this, slot);
    };
    add(Qt::CTRL | Qt::Key_P, [this] { setCollapsed(!collapsed_); });
    add(Qt::CTRL | Qt::Key_Z, [this] { undo(); });
    add(Qt::CTRL | Qt::Key_D, [this] { toggleFavorite(); });
    add(Qt::Key_Space, [this] { playOrPause(); });
    add(Qt::CTRL | Qt::Key_Right, [this] { playback_->next(); });
    add(Qt::CTRL | Qt::Key_Left, [this] { playback_->previous(); });
    add(Qt::CTRL | Qt::Key_F, [this] { showSearch(true); });
    add(Qt::Key_Escape, [this] { showSearch(false); });
    add(Qt::CTRL | Qt::Key_L, [this] { setExpanded(!expanded_); });
    add(Qt::CTRL | Qt::Key_U, [this] { setCollapsed(false); queueButton_->toggle(); });
    add(Qt::CTRL | Qt::Key_T, [this] { newPlaylist(); });
    add(Qt::CTRL | Qt::Key_O, [this] { chooseFiles(); });
    add(Qt::CTRL | Qt::Key_S, [this] { playback_->setShuffle(!playback_->shuffle()); });
    add(Qt::CTRL | Qt::Key_E, [this] { openEqualizer(); });
    add(Qt::CTRL | Qt::Key_Y, [this] { setLyricsVisible(!lyricsPanel_->isVisible()); });
    add(Qt::CTRL | Qt::Key_Q, [this] { close(); });

    auto *remove = new QShortcut(QKeySequence::Delete, view_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, &MainWindow::removeSelected);
    auto *unqueue = new QShortcut(QKeySequence::Delete, queueList_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(unqueue, &QShortcut::activated, this, [this] {
        rememberQueue();
        playback_->removeQueued(queueList_->currentRow());
    });
}

// ---- views -----------------------------------------------------------------

int MainWindow::activePlaylist() const
{
    return tabs_->currentIndex() < 0 ? -1 : tabs_->tabData(tabs_->currentIndex()).toInt();
}

QString MainWindow::viewKey() const
{
    if (source_ == Source::Playlist) return QStringLiteral("playlist:%1").arg(activePlaylist());
    if (source_ == Source::SmartPlaylist) return QStringLiteral("smart:%1").arg(activeSmartId_);
    const QString group = currentGroup();
    return QStringLiteral("library:%1:%2").arg(int(source_)).arg(group);
}

void MainWindow::reloadTabs(int selectId)
{
    {
        const QSignalBlocker blocker(tabs_);
        while (tabs_->count()) tabs_->removeTab(0);
        // Playlist 0 is the current session; it is not a saved playlist.
        tabs_->setTabData(tabs_->addTab(tr("Now playing")), 0);
        for (const Playlist &p : library_->playlists()) {
            const int i = tabs_->addTab(p.name);
            tabs_->setTabData(i, p.id);
            if (p.id == selectId) tabs_->setCurrentIndex(i);
        }
    }
    refreshTracks();
}

static QString groupOf(const Track &t, int source)
{
    switch (source) {
    case 2: return t.artist.toCaseFolded();
    // Without an album artist tag, the folder keeps a compilation together.
    case 3: return (t.albumArtist.isEmpty() ? QFileInfo(t.path).absolutePath() : t.albumArtist.toCaseFolded())
                   + QLatin1Char('\n') + t.album.toCaseFolded();
    case 4: return t.genre.isEmpty() ? QStringLiteral("unknown genre") : t.genre.toCaseFolded();
    case 5: return QFileInfo(t.path).absolutePath();
    }
    return {};
}

// Library tabs leave out files that are gone. Nothing is deleted.
QVector<Track> MainWindow::availableTracks() const
{
    QVector<Track> out;
    for (const Track &t : library_->tracks())
        if (QFileInfo::exists(t.path)) out << t;
    return out;
}

void MainWindow::reloadGroups()
{
    const bool grouped = source_ > Source::Artists && source_ <= Source::Folders && source_ != Source::Albums;
    const QSignalBlocker blocker(groups_);
    const QString previous = groups_->currentItem() ? groups_->currentItem()->data(Qt::UserRole).toString() : QString();
    groups_->clear();
    groups_->setVisible(grouped);
    if (!grouped) return;
    QHash<QString, int> counts, names;
    QHash<QString, QString> labels;
    for (const Track &t : availableTracks()) {
        const QString key = groupOf(t, int(source_));
        if (++counts[key] > 1) continue;
        labels[key] = source_ == Source::Artists ? t.artist
                    : source_ == Source::Genres ? (t.genre.isEmpty() ? tr("Unknown genre") : t.genre)
                    : QDir(key).dirName();
        ++names[labels[key]];
    }
    QStringList keys = counts.keys();
    std::sort(keys.begin(), keys.end(), [&labels](const QString &a, const QString &b) {
        return labels.value(a).compare(labels.value(b), Qt::CaseInsensitive) < 0;
    });
    for (const QString &key : keys) {
        QString shown = labels.value(key);
        if (source_ == Source::Folders && names.value(shown) > 1) // same name twice: show the parent
            shown = QDir(QFileInfo(key).absolutePath()).dirName() + QLatin1Char('/') + shown;
        auto *item = new QListWidgetItem(QStringLiteral("%1  (%2)").arg(shown).arg(counts.value(key)), groups_);
        item->setData(Qt::UserRole, key);
        item->setData(Qt::UserRole + 1, shown);
        item->setToolTip(source_ == Source::Folders ? key : shown);
        if (key == previous) groups_->setCurrentItem(item);
    }
    if (!groups_->currentItem() && groups_->count()) groups_->setCurrentRow(0);
}

QVector<Track> MainWindow::sourceTracks() const
{
    if (source_ == Source::Playlist) return library_->tracksByIds(library_->playlistTrackIds(activePlaylist()));
    if (source_ == Source::SmartPlaylist) {
        for (const SmartPlaylist &sp : library_->smartPlaylists())
            if (sp.id == activeSmartId_)
                return MusicLibrary::evaluateSmartPlaylist(sp, availableTracks());
        return {};
    }
    QVector<Track> out;
    if (source_ == Source::Recent) {
        for (const Track &t : library_->recentTracks())
            if (QFileInfo::exists(t.path)) out << t;
    } else {
        const QVector<Track> all = availableTracks();
        if (source_ == Source::AllTracks) {
            out = all;
        } else {
            const QString group = currentGroup();
            for (const Track &t : all)
                if (source_ == Source::Favorites ? t.favorite : groupOf(t, int(source_)) == group) out << t;
            if (source_ == Source::Albums)
                std::stable_sort(out.begin(), out.end(), [](const Track &a, const Track &b) { return a.trackNo < b.trackNo; });
        }
    }
    if (sortField_ != SortField::Default) sortTracks(out, sortField_, sortAscending_);
    return out;
}

QString MainWindow::currentGroup() const
{
    if (source_ == Source::Albums || source_ == Source::Artists) return openAlbum_;
    return groups_->currentItem() ? groups_->currentItem()->data(Qt::UserRole).toString() : QString();
}

// Artists are round and albums square, so the two grids read differently.
static QPixmap rounded(const QPixmap &source)
{
    QPixmap out(source.size());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath circle;
    circle.addEllipse(out.rect());
    p.setClipPath(circle);
    p.drawPixmap(0, 0, source);
    return out;
}

void MainWindow::reloadAlbums()
{
    struct Album { QString key, name, artist, path; };
    QHash<QString, Album> found;
    for (const Track &t : availableTracks()) {
        const bool artists = source_ == Source::Artists;
        const QString key = groupOf(t, int(source_));
        const QString by = artists || t.albumArtist.isEmpty() ? t.artist : t.albumArtist;
        auto it = found.find(key);
        if (it == found.end()) found.insert(key, {key, artists ? t.artist : t.album, by, t.path});
        else if (it->artist.compare(by, Qt::CaseInsensitive) != 0) it->artist = tr("Various artists");
    }
    QVector<Album> list(found.begin(), found.end());
    std::sort(list.begin(), list.end(), [](const Album &a, const Album &b) {
        const int byName = a.name.compare(b.name, Qt::CaseInsensitive);
        return byName != 0 ? byName < 0 : a.key < b.key;
    });

    albums_->clear();
    coverQueue_.clear();
    const QString filter = search_->text().trimmed();
    QPixmap blank(132, 132);
    blank.fill(QColor(Theme::Raised));
    QPainter(&blank).drawPixmap(46, 46, Theme::icon(Theme::Glyph::Library, Theme::Muted).pixmap(40, 40));
    if (source_ == Source::Artists) blank = rounded(blank);
    for (const Album &a : list) {
        if (!filter.isEmpty() && !QString(a.name + QLatin1Char(' ') + a.artist).contains(filter, Qt::CaseInsensitive))
            continue;
        auto *item = new QListWidgetItem(covers_.value(a.key, QIcon(blank)),
                                         source_ == Source::Artists ? a.name : QStringLiteral("%1\n%2").arg(a.name, a.artist), albums_);
        item->setData(Qt::UserRole, a.key);
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        item->setToolTip(item->text());
        if (!covers_.contains(a.key)) coverQueue_.insert(a.key, a.path);
    }
    summary_->setText(source_ == Source::Artists ? tr("Artists: %1").arg(albums_->count())
                                                 : tr("Albums: %1").arg(albums_->count()));
    coverTimer_->start(0);
}

// One cover per turn of the event loop keeps the window responsive.
void MainWindow::loadNextCover()
{
    if (coverQueue_.isEmpty()) {
        coverTimer_->stop();
        return;
    }
    const QString key = coverQueue_.constBegin().key();
    const QImage image = coverFor(coverQueue_.take(key));
    if (image.isNull()) return;
    const QImage filled = image.scaled(132, 132, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QPixmap square = QPixmap::fromImage(filled.copy((filled.width() - 132) / 2, (filled.height() - 132) / 2, 132, 132));
    const QIcon icon(key.contains(QLatin1Char('\n')) ? square : rounded(square));
    covers_.insert(key, icon);
    for (int i = 0; i < albums_->count(); ++i)
        if (albums_->item(i)->data(Qt::UserRole).toString() == key) albums_->item(i)->setIcon(icon);
}

void MainWindow::playView(bool shuffled)
{
    if (model_->rowCount() == 0) return;
    playback_->clearQueue();
    playback_->setShuffle(shuffled);
    playRow(shuffled ? int(QRandomGenerator::global()->bounded(model_->rowCount())) : 0);
}

void MainWindow::refreshTracks()
{
    if (!expanded_ && source_ == Source::Playlist && tabs_->currentIndex() > 0) {
        const QSignalBlocker blocker(tabs_);
        tabs_->setCurrentIndex(0);
    }
    unfiltered_ = sourceTracks();
    if (unfiltered_.isEmpty() && !openAlbum_.isEmpty()) {
        openAlbum_.clear();
        unfiltered_ = sourceTracks();
    }
    const QString filter = search_->text().trimmed();
    QVector<Track> visible;
    sourceRows_.clear();
    qint64 seconds = 0;
    for (int i = 0; i < unfiltered_.size(); ++i) {
        const Track &t = unfiltered_.at(i);
        const QString haystack = t.title + QLatin1Char(' ') + t.artist + QLatin1Char(' ') + t.album;
        if (!filter.isEmpty() && !haystack.contains(filter, Qt::CaseInsensitive)) continue;
        visible << t;
        sourceRows_ << i;
        seconds += t.durationSeconds;
    }
    const bool sameView = lastView_ == viewKey();
    lastView_ = viewKey();
    QVector<int> selected = sameView ? idsOf(selectedTracks()) : QVector<int>();
    const int scrolled = view_->verticalScrollBar()->value();
    model_->setTracks(visible);
    for (int i = 0; i < visible.size(); ++i)
        if (selected.removeOne(visible.at(i).id))
            view_->selectionModel()->select(model_->index(i), QItemSelectionModel::Select);
    if (sameView) view_->verticalScrollBar()->setValue(scrolled);
    // Compact mode keeps the Now playing tab; Library mode lists playlists in the sidebar.
    tabRow_->setVisible(!expanded_);
    addTab_->hide();
    for (int i = 0; i < tabs_->count(); ++i) tabs_->setTabVisible(i, i == 0);
    auto *home = static_cast<QHBoxLayout *>(expanded_ ? viewBar_->layout() : tabRow_->layout());
    if (addButton_->parentWidget() != home->parentWidget())
        home->insertWidget(expanded_ ? home->indexOf(playAll_) : -1, addButton_);
    side_->setVisible(expanded_);
    if (expanded_) search_->show();
    view_->setEditable(source_ == Source::Playlist);
    view_->setPlaceholder(!filter.isEmpty() ? tr("Nothing matches \"%1\"").arg(filter)
                          : source_ == Source::Playlist ? tr("Drop music here\nor press Add to choose files and folders")
                          : source_ == Source::Recent ? tr("Nothing added yet\nAdd a music folder from the menu")
                                                        : tr("No music found\nAdd a music folder from the menu"));
    summary_->setText(visible.size() == 1 ? tr("1 track · %1").arg(formatTime(seconds * 1000))
                                          : tr("%1 tracks · %2").arg(visible.size()).arg(formatTime(seconds * 1000)));
    const bool grid = (source_ == Source::Albums || source_ == Source::Artists) && openAlbum_.isEmpty();
    const bool sortable = expanded_ && source_ != Source::Playlist && source_ != Source::SmartPlaylist && !grid;
    viewBar_->setVisible(expanded_);
    sortBox_->setVisible(sortable);
    sortDir_->setVisible(sortable && sortField_ != SortField::Default);
    addButton_->setVisible(source_ == Source::Playlist);
    playAll_->setVisible(source_ != Source::Playlist && !grid);
    shuffleAll_->setVisible(source_ != Source::Playlist && !grid);
    back_->setVisible(source_ == Source::Albums || source_ == Source::Artists);
    back_->setText(source_ == Source::Artists ? tr("‹ Artists") : tr("‹ Albums"));
    model_->setNumbered(source_ == Source::Albums && !openAlbum_.isEmpty());
    if (source_ == Source::SmartPlaylist) {
        QString smartName = tr("Smart playlist");
        for (const SmartPlaylist &sp : library_->smartPlaylists())
            if (sp.id == activeSmartId_) { smartName = QStringLiteral("✦ ") + sp.name; break; }
        viewTitle_->setText(smartName);
    } else if (source_ == Source::Albums && !openAlbum_.isEmpty())
        viewTitle_->setText(unfiltered_.isEmpty() ? QString() : unfiltered_.first().album);
    else if (source_ == Source::Folders && groups_->currentItem())
        viewTitle_->setText(groups_->currentItem()->data(Qt::UserRole + 1).toString());
    else if (source_ == Source::Artists)
        viewTitle_->setText(unfiltered_.isEmpty() ? QString() : unfiltered_.first().artist);
    else if (source_ == Source::Genres)
        viewTitle_->setText(groups_->currentItem() ? groups_->currentItem()->data(Qt::UserRole + 1).toString() : QString());
    else if (sidebar_->currentItem())
        viewTitle_->setText(sidebar_->currentItem()->text());
    saveAs_->setVisible(expanded_ && source_ == Source::Playlist && activePlaylist() == 0 && !unfiltered_.isEmpty());
    const bool album = (source_ == Source::Albums || source_ == Source::Artists) && !openAlbum_.isEmpty() && !unfiltered_.isEmpty();
    albumCover_->setVisible(false);
    albumMeta_->setVisible(album);
    if (album) {
        const Track &first = unfiltered_.first();
        QString by = first.albumArtist.isEmpty() ? first.artist : first.albumArtist;
        qint64 total = 0;
        for (const Track &t : unfiltered_) {
            total += t.durationSeconds;
            if (first.albumArtist.isEmpty() && t.artist != first.artist) by = tr("Various artists");
        }
        albumMeta_->setText(tr("%1 · %2 tracks · %3").arg(by).arg(unfiltered_.size()).arg(formatTime(total * 1000))
                            + (first.year > 0 ? QStringLiteral(" · %1").arg(first.year) : QString()));
        const bool artist = source_ == Source::Artists;
        if (artist) {
            QStringList names;
            for (const Track &t : unfiltered_) names << t.album.toCaseFolded();
            names.removeDuplicates();
            albumMeta_->setText(tr("Albums: %1 · Tracks: %2 · %3").arg(names.size()).arg(unfiltered_.size()).arg(formatTime(total * 1000)));
        }
        const QImage cover = coverFor(first.path);
        if (!cover.isNull()) {
            const QPixmap picture = QPixmap::fromImage(
                cover.scaled(144, 144, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).copy(0, 0, 144, 144));
            albumCover_->setPixmap(artist ? rounded(picture) : picture);
            albumCover_->setVisible(true);
        }
    }
    view_->setVisible(!grid);
    albums_->setVisible(grid);
    if (grid) reloadAlbums();
    if (source_ == Source::Favorites && visible.isEmpty() && filter.isEmpty())
        view_->setPlaceholder(tr("Right-click a track and choose Add to favorites"));
    const QString heading = source_ == Source::Playlist ? tabs_->tabText(tabs_->currentIndex()) : viewTitle_->text();
    viewTitle_->setText(grid ? summary_->text() : heading + QStringLiteral(" · ") + summary_->text());
    syncPlaylists();
    updateHeart();
    updatePlayingRow();
    updateBackCard();
    updateTabDot();
}

void MainWindow::updatePlayingRow()
{
    int row = -1;
    if (playback_->hasTrack()) {
        const int listIndex = playback_->contextKey() == viewKey() ? playback_->currentIndex() : -1;
        row = sourceRows_.indexOf(listIndex);
        if (listIndex < 0) {
            for (int i = 0; i < model_->tracks().size(); ++i)
                if (model_->tracks().at(i).id == playback_->current().id) { row = i; break; }
        }
    }
    model_->setPlayingRow(row);
}

void MainWindow::updateHeader()
{
    const bool has = playback_->hasTrack();
    const Track &t = playback_->current();
    title_->setText(has ? t.title : tr("Nothing playing"));
    static const QRegularExpression site(QStringLiteral("^\\s*(https?://)?(www\\.)?[\\w-]+\\.(com|net|org|info|zm|co\\.zm)/?\\s*$"),
                                         QRegularExpression::CaseInsensitiveOption);
    subtitle_->setText(has ? (site.match(t.album).hasMatch() || t.album == QStringLiteral("Unknown album") ? t.artist : QStringLiteral("%1 · %2").arg(t.artist, t.album)) : tr("Double-click a track to start"));
    updateHeart();
    title_->setToolTip(title_->text());
    subtitle_->setToolTip(subtitle_->text());
    setWindowTitle(has ? QStringLiteral("%1 — Rootnote").arg(t.title) : QStringLiteral("Rootnote"));
    elapsed_->setText(formatTime(0));
    total_->setText(formatTime(has ? t.durationSeconds * 1000LL : 0));
    seek_->setRange(0, has ? t.durationSeconds * 1000 : 0);
    seek_->setValue(0);

    const QImage art = has ? coverFor(t.path) : QImage();
    updateArtwork(art);
}

void MainWindow::updateArtwork(const QImage &image)
{
    if (image.isNull()) {
        artwork_->setPixmap(QPixmap());
        artwork_->setText(QStringLiteral("♪"));
        return;
    }
    const qreal ratio = devicePixelRatioF();
    const int side = int(artSize_ * ratio);
    const QImage filled = image.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap square(side, side);
    square.fill(Qt::transparent);
    QPainter p(&square);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath corners;
    corners.addRoundedRect(square.rect(), 8 * ratio, 8 * ratio);
    p.setClipPath(corners);
    p.drawImage((side - filled.width()) / 2, (side - filled.height()) / 2, filled);
    p.end();
    square.setDevicePixelRatio(ratio);
    artwork_->setPixmap(square);
}

void MainWindow::updateModes()
{
    using R = PlaybackController::Repeat;
    const R mode = playback_->repeat();
    shuffle_->setChecked(playback_->shuffle());
    shuffle_->setIcon(Theme::icon(Theme::Glyph::Shuffle, playback_->shuffle() ? Theme::Highlight : Theme::Secondary));
    repeat_->setChecked(mode != R::Off);
    repeat_->setIcon(Theme::icon(mode == R::One ? Theme::Glyph::RepeatOne : Theme::Glyph::Repeat,
                                 mode == R::Off ? Theme::Secondary : Theme::Highlight));
    repeat_->setToolTip(mode == R::Off ? tr("Repeat: off") : mode == R::All ? tr("Repeat: all") : tr("Repeat: one"));
}

void MainWindow::refreshQueue()
{
    queueList_->clear();
    for (const Track &t : playback_->queue()) {
        auto *item = new QListWidgetItem(QStringLiteral("%1 — %2").arg(t.title, t.artist), queueList_);
        item->setData(Qt::UserRole, queueList_->count() - 1);
    }
    const int count = playback_->queue().size();
    queueButton_->setText(count ? tr("Queue (%1)").arg(count) : tr("Queue"));
}

// ---- actions ---------------------------------------------------------------

void MainWindow::playRow(int row)
{
    if (row < 0 || row >= sourceRows_.size()) return;
    // The whole list is the context, so Next ignores the search filter.
    playback_->playFrom(unfiltered_, sourceRows_.at(row), viewKey());
}

void MainWindow::playOrPause()
{
    if (playback_->hasTrack() || !playback_->queue().isEmpty()) playback_->togglePlay();
    else playRow(view_->currentIndex().isValid() ? view_->currentIndex().row() : 0);
}

QVector<Track> MainWindow::selectedTracks() const
{
    QModelIndexList rows = view_->selectionModel()->selectedIndexes();
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
    QVector<Track> out;
    for (const QModelIndex &i : rows) out << model_->tracks().at(i.row());
    return out;
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    const QModelIndex at = view_->indexAt(pos);
    const QVector<Track> picked = selectedTracks();
    if (!at.isValid() || picked.isEmpty()) return;
    QMenu m(this);
    m.addAction(tr("Play"), this, [this, at] { playRow(at.row()); });
    m.addAction(tr("Play now"), this, [this, picked] { startSession(idsOf(picked)); });
    m.addAction(tr("Play next"), this, [this, picked] {
        for (int i = picked.size() - 1; i >= 0; --i) playback_->playNext(picked.at(i));
    });
    m.addAction(tr("Add to queue"), this, [this, picked] {
        for (const Track &t : picked) playback_->enqueue(t);
    });
    QMenu *to = m.addMenu(tr("Add to playlist"));
    for (const Playlist &p : library_->playlists())
        to->addAction(p.name, this, [this, p, picked] { insertIntoPlaylist(p.id, idsOf(picked), -1); });
    const bool allFavorite = std::all_of(picked.begin(), picked.end(), [](const Track &t) { return t.favorite; });
    m.addAction(allFavorite ? tr("Remove from favorites") : tr("Add to favorites"), this, [this, picked, allFavorite] {
        for (const Track &t : picked) library_->setFavorite(t.id, !allFavorite);
        refreshTracks();
    });
    m.addAction(tr("Edit tags…"), this, &MainWindow::editSelectedTags);
    m.addAction(tr("Convert…"), this, &MainWindow::convertSelectedTracks);
    if (source_ == Source::Playlist) m.addAction(tr("Remove from playlist"), this, &MainWindow::removeSelected);
    m.exec(view_->viewport()->mapToGlobal(pos));
}

void MainWindow::startSession(const QVector<int> &ids)
{
    if (ids != library_->playlistTrackIds(0)) rememberSession();
    if (!library_->setPlaylistTracks(0, ids)) return;
    playback_->clearQueue();
    search_->clear();
    sidebar_->setCurrentRow(0);
    tabs_->setCurrentIndex(0);
    refreshTracks();
    playback_->playFrom(library_->tracksByIds(ids), 0, QStringLiteral("playlist:0"));
}

// Where the listener was, kept across restarts.
void MainWindow::rememberSession()
{
    if (!playback_->hasTrack()) return;
    QStringList list, queued;
    for (const Track &t : playback_->context()) list << QString::number(t.id);
    for (const Track &t : playback_->queue()) queued << QString::number(t.id);
    QSettings s;
    s.setValue(QStringLiteral("back/key"), playback_->contextKey());
    s.setValue(QStringLiteral("back/list"), list);
    s.setValue(QStringLiteral("back/queue"), queued);
    s.setValue(QStringLiteral("back/track"), playback_->current().id);
    s.setValue(QStringLiteral("back/position"), playback_->position());
}

void MainWindow::updateBackCard()
{
    const QSettings s;
    const QVector<Track> found = library_->tracksByIds({s.value(QStringLiteral("back/track"), -1).toInt()});
    backCard_->setVisible(source_ == Source::Playlist && (!expanded_ || activePlaylist() == 0) && !found.isEmpty()
                          && QFileInfo::exists(found.first().path)
                          && !(playback_->hasTrack() && playback_->current().id == found.first().id));
    if (found.isEmpty()) return;
    const QString key = s.value(QStringLiteral("back/key")).toString();
    QString from = tr("your last session");
    for (const Playlist &p : library_->playlists())
        if (key == QStringLiteral("playlist:%1").arg(p.id)) from = p.name;
    QString text = tr("↩  Back to %1 · %2 · %3").arg(from, found.first().title,
                       formatTime(s.value(QStringLiteral("back/position")).toLongLong()));
    backCard_->setText(text.replace(QLatin1Char('&'), QStringLiteral("&&")));
}

void MainWindow::goBack()
{
    const QSettings s;
    QString key = s.value(QStringLiteral("back/key")).toString();
    const int track = s.value(QStringLiteral("back/track"), -1).toInt();
    const qint64 position = s.value(QStringLiteral("back/position")).toLongLong();
    QVector<int> ids, queued;
    for (const QString &id : s.value(QStringLiteral("back/list")).toStringList()) ids << id.toInt();
    for (const QString &id : s.value(QStringLiteral("back/queue")).toStringList()) queued << id.toInt();
    int playlist = key.startsWith(QStringLiteral("playlist:")) ? key.section(':', 1).toInt() : -1;
    if (playlist > 0 && library_->playlistTrackIds(playlist).contains(track))
        ids = library_->playlistTrackIds(playlist);
    if (!expanded_ && playlist > 0) { // compact mode only shows Now playing
        playlist = 0;
        key = QStringLiteral("playlist:0");
    }
    rememberSession(); // so the card can bring you back again
    if (playlist == 0) library_->setPlaylistTracks(0, ids);
    const QVector<Track> list = library_->tracksByIds(ids);
    const int index = idsOf(list).indexOf(track);
    if (index < 0) return;
    const bool sameFile = playback_->current().path == list.at(index).path;
    playback_->setQueue(library_->tracksByIds(queued));
    playback_->restore(list, index, key, position);
    if (sameFile) playback_->seek(position);
    playback_->togglePlay();
    if (playlist >= 0) reloadTabs(playlist);
    else refreshTracks();
}

// A dot marks the current session while music is playing.
void MainWindow::updateTabDot()
{
    if (!tabs_->count()) return;
    QPixmap dot(12, 12);
    dot.fill(Qt::transparent);
    if (playback_->isPlaying()) {
        QPainter p(&dot);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(Theme::Accent));
        p.drawEllipse(2, 2, 8, 8);
    }
    tabs_->setTabIcon(0, QIcon(dot));
}

void MainWindow::updateHeart()
{
    const QVector<Track> found = playback_->hasTrack() ? library_->tracksByIds({playback_->current().id}) : QVector<Track>();
    const bool favorite = !found.isEmpty() && found.first().favorite;
    heart_->setEnabled(!found.isEmpty());
    heart_->setText(favorite ? QStringLiteral("♥") : QStringLiteral("♡"));
}

void MainWindow::toggleFavorite()
{
    if (!playback_->hasTrack()) return;
    const QVector<Track> found = library_->tracksByIds({playback_->current().id});
    if (found.isEmpty()) return;
    library_->setFavorite(found.first().id, !found.first().favorite);
    refreshTracks();
}

// The sidebar list mirrors the (hidden) playlist tabs plus smart playlists.
void MainWindow::syncPlaylists()
{
    playlists_->clear();
    int selectRow = -1;
    for (int i = 0; i < tabs_->count(); ++i) {
        auto *item = new QListWidgetItem(tabs_->tabText(i), playlists_);
        item->setData(Qt::UserRole, 0);
        item->setData(Qt::UserRole + 1, i);
        if (source_ == Source::Playlist && i == tabs_->currentIndex()) selectRow = playlists_->count() - 1;
    }
    for (const SmartPlaylist &sp : library_->smartPlaylists()) {
        auto *item = new QListWidgetItem(QStringLiteral("✦ ") + sp.name, playlists_);
        item->setData(Qt::UserRole, 1);
        item->setData(Qt::UserRole + 1, sp.id);
        if (source_ == Source::SmartPlaylist && sp.id == activeSmartId_) selectRow = playlists_->count() - 1;
    }
    if (selectRow >= 0) playlists_->setCurrentRow(selectRow);
    playlists_->setFixedHeight(qMin(playlists_->count(), 8) * qMax(playlists_->sizeHintForRow(0), 24) + 6);
}

// Dropping music on a playlist in the sidebar adds it there.
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    const auto type = event->type();
    if (playlists_ && watched == playlists_->viewport()
        && (type == QEvent::DragEnter || type == QEvent::DragMove || type == QEvent::Drop)) {
        auto *drop = static_cast<QDropEvent *>(event);
        acceptCopy(drop);
        QListWidgetItem *item = playlists_->itemAt(drop->position().toPoint());
        if (type == QEvent::Drop && item && item->data(Qt::UserRole).toInt() == 0) {
            const int tabIdx = item->data(Qt::UserRole + 1).toInt();
            const int id = tabs_->tabData(tabIdx).toInt();
            if (drop->mimeData()->hasFormat(idsMime)) insertIntoPlaylist(id, draggedIds(drop->mimeData()), -1);
            else importInto(localPaths(drop->mimeData()), id, -1, false, false);
        }
        return true;
    }

    if (watched == shell_ || watched == titleBar_ || watched == header_) {
        if (type == QEvent::MouseMove) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (dragging_ && (mouse->buttons() & Qt::LeftButton)) {
                move(mouse->globalPosition().toPoint() - dragOffset_);
                return true;
            }
            const QPoint winPos = mapFromGlobal(mouse->globalPosition().toPoint());
            const Qt::Edges edges = resizeEdges(winPos);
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
                const QPoint winPos = mapFromGlobal(mouse->globalPosition().toPoint());
                const Qt::Edges edges = resizeEdges(winPos);
                if (edges && windowHandle() && windowHandle()->startSystemResize(edges)) return true;
                if (watched == titleBar_ || watched == header_) {
                    if (windowHandle() && windowHandle()->startSystemMove()) return true;
                    dragging_ = true;
                    dragOffset_ = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
                    return true;
                }
            }
        } else if (type == QEvent::MouseButtonRelease) {
            dragging_ = false;
        } else if (type == QEvent::MouseButtonDblClick && watched == titleBar_ && !collapsed_) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                if (isMaximized()) showNormal();
                else showMaximized();
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

QStringList MainWindow::musicFolders() const
{
    QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (music == QDir::homePath()) music.clear(); // never scan the whole home folder by default
    return QSettings().value(QStringLiteral("library/folders"),
                             music.isEmpty() ? QStringList() : QStringList{music}).toStringList();
}

void MainWindow::watchFolders()
{
    QStringList dirs;
    for (const QString &folder : musicFolders()) {
        if (!QFileInfo(folder).isDir()) continue;
        dirs << folder;
        QDirIterator it(folder, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) dirs << it.next();
    }
    if (!dirs.isEmpty()) watcher_->addPaths(dirs);
}

void MainWindow::rememberPlaylist(int playlistId)
{
    const QVector<int> ids = library_->playlistTrackIds(playlistId);
    undo_.push_back([this, playlistId, ids] { savePlaylist(playlistId, ids); });
    if (undo_.size() > 30) undo_.removeFirst();
}

void MainWindow::rememberQueue()
{
    const auto queued = playback_->queue();
    undo_.push_back([this, queued] { playback_->setQueue(queued); });
    if (undo_.size() > 30) undo_.removeFirst();
}

void MainWindow::undo()
{
    if (undo_.isEmpty()) return;
    undo_.takeLast()();
    status_->setText(tr("Undone"));
}

void MainWindow::scanLibrary()
{
    watchFolders();
    QStringList paths = musicFolders();
    for (const Track &t : library_->tracks()) paths << t.path;
    if (paths.isEmpty()) return;
    status_->setText(tr("Scanning…"));
    pending_.insert(library_->importPaths(paths, true), {-1, -1, false, false});
}

void MainWindow::savePlaylist(int playlistId, const QVector<int> &ids)
{
    if (!library_->setPlaylistTracks(playlistId, ids)) return;
    if (playback_->contextKey() == QStringLiteral("playlist:%1").arg(playlistId))
        playback_->updateContext(library_->tracksByIds(ids));
    if (source_ == Source::Playlist && playlistId == activePlaylist()) refreshTracks();
}

void MainWindow::insertIntoPlaylist(int playlistId, const QVector<int> &ids, int row)
{
    if (playlistId < 0) return;
    QVector<int> list = library_->playlistTrackIds(playlistId);
    int at = row < 0 ? list.size() : qMin(row, int(list.size()));
    for (int id : ids) list.insert(at++, id);
    savePlaylist(playlistId, list);
}

void MainWindow::moveRows(const QVector<int> &rows, int target)
{
    if (source_ != Source::Playlist || !search_->text().isEmpty()) {
        status_->setText(tr("Clear the search to reorder"));
        return;
    }
    const QVector<int> old = idsOf(unfiltered_);
    QVector<int> moved, result;
    int insertAt = 0;
    for (int i = 0; i < old.size(); ++i) {
        if (rows.contains(i)) {
            moved << old.at(i);
        } else {
            result << old.at(i);
            if (i < target) ++insertAt;
        }
    }
    for (int id : moved) result.insert(insertAt++, id);
    rememberPlaylist(activePlaylist());
    savePlaylist(activePlaylist(), result);
}

void MainWindow::removeSelected()
{
    if (source_ != Source::Playlist) return;
    QVector<int> remove;
    for (const QModelIndex &i : view_->selectionModel()->selectedIndexes()) remove << sourceRows_.at(i.row());
    QVector<int> keep;
    for (int i = 0; i < unfiltered_.size(); ++i)
        if (!remove.contains(i)) keep << unfiltered_.at(i).id;
    rememberPlaylist(activePlaylist());
    savePlaylist(activePlaylist(), keep);
}

void MainWindow::importInto(const QStringList &paths, int playlistId, int row, bool play, bool replace)
{
    if (paths.isEmpty()) return;
    status_->setText(tr("Scanning…"));
    pending_.insert(library_->importPaths(paths), {playlistId, row, play, replace});
}

void MainWindow::openPaths(const QStringList &paths)
{
    // Opening from the file manager always means: start a fresh session now.
    // Saved playlists remain unchanged and the current queue is discarded.
    // Some file managers send one launch per file, so gather them briefly.
    const bool waiting = !opening_.isEmpty();
    opening_ << paths;
    if (waiting) return;
    QTimer::singleShot(400, this, [this] {
        importInto(opening_, -1, -1, true, false);
        opening_.clear();
    });
}

void MainWindow::chooseFiles()
{
    importInto(QFileDialog::getOpenFileNames(this, tr("Add music"), QString(),
                                             tr("Audio (*.mp3 *.flac *.ogg *.wav *.m4a *.aac *.opus *.m4b *.aiff *.mp4 *.m4v *.mkv *.webm *.mov *.avi)")),
               activePlaylist(), -1, false, false);
}

void MainWindow::chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Add music folder"));
    if (!folder.isEmpty()) importInto({folder}, activePlaylist(), -1, false, false);
}

void MainWindow::newPlaylist()
{
    setExpanded(true); // playlists are managed in Library mode
    const QString name = QInputDialog::getText(this, tr("New playlist"), tr("Name")).trimmed();
    if (name.isEmpty()) return;
    const int id = library_->createPlaylist(name);
    if (expanded_) sidebar_->setCurrentRow(0);
    reloadTabs(id);
}

void MainWindow::showSearch(bool visible)
{
    if (visible) setCollapsed(false);
    search_->setVisible(visible || expanded_);
    if (visible) {
        search_->setFocus();
        search_->selectAll();
    } else {
        search_->clear();
        view_->setFocus();
    }
}

void MainWindow::openEqualizer()
{
    if (!eqDialog_) eqDialog_ = new EqualizerDialog(playback_, this);
    eqDialog_->refreshTheme();
    eqDialog_->show();
    eqDialog_->raise();
    eqDialog_->activateWindow();
}

void MainWindow::editSelectedTags()
{
    const QVector<Track> picked = selectedTracks();
    if (picked.isEmpty()) return;
    TagEditorDialog dlg(picked, this);
    if (dlg.exec() != QDialog::Accepted) return;
    QString err;
    if (!library_->updateTrackTags(idsOf(picked), dlg.result(), &err)) {
        status_->setText(err.isEmpty() ? tr("Failed to update tags") : err);
        return;
    }
    covers_.clear();
    reloadGroups();
    refreshTracks();
    if (playback_->hasTrack()) {
        for (const Track &t : picked) {
            if (t.id == playback_->current().id) {
                const QVector<Track> updated = library_->tracksByIds({t.id});
                if (!updated.isEmpty()) updateArtwork(coverFor(updated.first().path));
                updateHeader();
                break;
            }
        }
    }
    status_->setText(picked.size() == 1 ? tr("Updated tags") : tr("Updated tags for %1 tracks").arg(picked.size()));
}

void MainWindow::createSmartPlaylist()
{
    SmartPlaylistDialog dlg({}, this);
    if (dlg.exec() != QDialog::Accepted) return;
    const int id = library_->createSmartPlaylist(dlg.result());
    if (id < 0) return;
    activeSmartId_ = id;
    source_ = Source::SmartPlaylist;
    setExpanded(true);
    syncPlaylists();
    refreshTracks();
}

void MainWindow::editSmartPlaylist(int id)
{
    for (const SmartPlaylist &sp : library_->smartPlaylists()) {
        if (sp.id != id) continue;
        SmartPlaylistDialog dlg(sp, this);
        if (dlg.exec() != QDialog::Accepted) return;
        library_->updateSmartPlaylist(dlg.result());
        syncPlaylists();
        refreshTracks();
        return;
    }
}

void MainWindow::importM3uPlaylist(const QString &filePath)
{
    const QString path = filePath.isEmpty()
                             ? QFileDialog::getOpenFileName(this, tr("Import playlist"), QString(),
                                                            tr("Playlists (*.m3u *.m3u8)"))
                             : filePath;
    if (path.isEmpty()) return;
    const M3uImportResult res = MusicLibrary::parseM3u(path);
    if (!res.error.isEmpty()) {
        status_->setText(tr("Import failed: %1").arg(res.error));
        return;
    }
    if (res.existingPaths.isEmpty()) {
        status_->setText(tr("No existing audio files found in playlist (%1 missing)").arg(res.missingCount));
        return;
    }
    const QString name = QFileInfo(path).completeBaseName();
    const int id = library_->createPlaylist(name.isEmpty() ? tr("Imported playlist") : name);
    if (id < 0) return;
    reloadTabs(id);
    importInto(res.existingPaths, id, -1, false, true);
    status_->setText(res.missingCount > 0
                         ? tr("Imported %1 tracks (%2 missing)").arg(res.existingPaths.size()).arg(res.missingCount)
                         : tr("Imported %1 tracks").arg(res.existingPaths.size()));
}

void MainWindow::exportPlaylist(const QString &defaultName, const QVector<Track> &tracks)
{
    if (tracks.isEmpty()) {
        status_->setText(tr("Nothing to export"));
        return;
    }
    QString suggested = defaultName;
    suggested.remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")));
    if (suggested.trimmed().isEmpty()) suggested = QStringLiteral("playlist");
    const QString dest = QFileDialog::getSaveFileName(this, tr("Export playlist"),
                                                      suggested + QStringLiteral(".m3u8"),
                                                      tr("M3U8 Playlists (*.m3u8);;M3U Playlists (*.m3u)"));
    if (dest.isEmpty()) return;
    QString err;
    if (!MusicLibrary::exportM3u8(dest, tracks, &err)) {
        status_->setText(tr("Export failed: %1").arg(err));
        return;
    }
    status_->setText(tr("Exported %1 tracks to %2").arg(tracks.size()).arg(QFileInfo(dest).fileName()));
}

void MainWindow::setLyricsVisible(bool visible)
{
    if (visible) setCollapsed(false);
    lyricsPanel_->setVisible(visible);
    if (visible) refreshLyrics();
}

void MainWindow::refreshLyrics()
{
    if (!lyricsList_) return;
    lyricsList_->clear();
    activeLyricRow_ = -1;
    currentLyrics_ = playback_->hasTrack() ? loadLyricsForTrack(playback_->current().path) : LyricsData{};
    if (currentLyrics_.isEmpty()) {
        auto *empty = new QListWidgetItem(tr("No lyrics found for this track"), lyricsList_);
        empty->setForeground(QColor(Theme::Muted));
        empty->setData(Qt::UserRole, -1);
        return;
    }
    if (currentLyrics_.synced) {
        for (const LyricLine &line : currentLyrics_.lines) {
            auto *item = new QListWidgetItem(line.text.isEmpty() ? QStringLiteral("♪") : line.text, lyricsList_);
            item->setData(Qt::UserRole, line.timeMs);
            item->setForeground(QColor(Theme::Secondary));
        }
        updateLyricsPosition(playback_->position());
    } else {
        for (const QString &line : currentLyrics_.plainText.split(QLatin1Char('\n'))) {
            auto *item = new QListWidgetItem(line, lyricsList_);
            item->setData(Qt::UserRole, -1);
        }
    }
}

void MainWindow::updateLyricsPosition(qint64 positionMs)
{
    if (!lyricsPanel_ || !lyricsPanel_->isVisible() || !currentLyrics_.synced) return;
    const int row = activeLyricLine(currentLyrics_, positionMs);
    if (row == activeLyricRow_) return;
    if (activeLyricRow_ >= 0 && activeLyricRow_ < lyricsList_->count()) {
        auto *prev = lyricsList_->item(activeLyricRow_);
        QFont f = prev->font();
        f.setBold(false);
        prev->setFont(f);
        prev->setForeground(QColor(Theme::Secondary));
    }
    activeLyricRow_ = row;
    if (row >= 0 && row < lyricsList_->count()) {
        auto *cur = lyricsList_->item(row);
        QFont f = cur->font();
        f.setBold(true);
        cur->setFont(f);
        cur->setForeground(QColor(Theme::Highlight));
        lyricsList_->scrollToItem(cur, QAbstractItemView::PositionAtCenter);
    }
}

void MainWindow::convertSelectedTracks()
{
    const QVector<Track> picked = selectedTracks();
    if (picked.isEmpty()) return;
    ConvertDialog dlg(picked, this);
    if (dlg.exec() == QDialog::Accepted && dlg.shouldImportConverted() && !dlg.convertedFiles().isEmpty()) {
        importInto(dlg.convertedFiles(), -1, -1, false, false);
        status_->setText(tr("Converted and imported %1 file(s)").arg(dlg.convertedFiles().size()));
    }
}

void MainWindow::openScrobbling()
{
    ScrobbleDialog dlg(scrobbler_, this);
    dlg.exec();
}

// Only presentation changes here, so playback carries on untouched.
void MainWindow::setExpanded(bool expanded)
{
    if (expanded == expanded_) return;
    setCollapsed(false);
    expanded_ = expanded;
    sidebar_->setVisible(expanded);
    mode_->setChecked(expanded);
    if (expanded) {
        compactSize_ = size();
        resize(qMax(width(), 1080), qMax(height(), 660));
    } else {
        // Compact mode is intentionally Now playing only. Saved playlists
        // remain available as soon as Library mode is reopened.
        sidebar_->setCurrentRow(0);
        tabs_->setCurrentIndex(0);
        search_->clear();
        search_->hide();
        groups_->hide();
        openAlbum_.clear();
        resize(compactSize_);
    }
    refreshTracks();
}

void MainWindow::setQueueVisible(bool visible)
{
    const int duration = reduceMotion_ || !isVisible() ? 0 : 200;
    if (visible) queuePanel_->show();
    auto *animation = new QVariantAnimation(this);
    animation->setDuration(duration);
    animation->setEasingCurve(QEasingCurve::InOutCubic);
    animation->setStartValue(visible ? 0 : queuePanel_->width());
    animation->setEndValue(visible ? queueWidth : 0);
    connect(animation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &v) { queuePanel_->setFixedWidth(v.toInt()); });
    connect(animation, &QVariantAnimation::finished, this, [this] {
        if (!queueButton_->isChecked()) queuePanel_->hide();
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

// ---- session ---------------------------------------------------------------

void MainWindow::restoreSession()
{
    QSettings s;
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    reloadTabs(s.value(QStringLiteral("window/playlist"), -1).toInt());
    if (s.value(QStringLiteral("window/expanded"), false).toBool()) {
        expanded_ = true;
        sidebar_->setVisible(true);
        mode_->setChecked(true);
    }
    compactSize_ = s.value(QStringLiteral("window/compact-size"), QSize(720, 480)).toSize();
    fullHeight_ = s.value(QStringLiteral("window/full-height"), 480).toInt();
    if (s.value(QStringLiteral("window/collapsed"), false).toBool()) {
        setCollapsed(true);
        fullHeight_ = s.value(QStringLiteral("window/full-height"), 480).toInt();
    }
    volume_->setValue(s.value(QStringLiteral("playback/volume"), 80).toInt());
    playback_->setVolume(volume_->value());
    playback_->setShuffle(s.value(QStringLiteral("playback/shuffle"), false).toBool());
    playback_->setRepeat(static_cast<PlaybackController::Repeat>(s.value(QStringLiteral("playback/repeat"), 0).toInt()));

    QVector<int> queued;
    for (const QString &id : s.value(QStringLiteral("playback/queue-ids")).toStringList()) queued << id.toInt();
    playback_->setQueue(library_->tracksByIds(queued));

    // Restore the last track, paused where it stopped.
    const int id = s.value(QStringLiteral("playback/track"), -1).toInt();
    QString key = s.value(QStringLiteral("playback/context")).toString();
    QVector<Track> list;
    if (key.startsWith(QStringLiteral("playlist:")))
        list = library_->tracksByIds(library_->playlistTrackIds(key.section(':', 1).toInt()));
    int index = idsOf(list).indexOf(id);
    if (index < 0) {
        QVector<int> saved;
        for (const QString &v : s.value(QStringLiteral("playback/list")).toStringList()) saved << v.toInt();
        list = library_->tracksByIds(saved);
        index = idsOf(list).indexOf(id);
    }
    if (index < 0) { // played from the queue
        list = library_->tracksByIds({id});
        key.clear();
        index = 0;
    }
    if (index < list.size()) {
        playback_->restore(list, index, key, s.value(QStringLiteral("playback/position"), 0).toLongLong());
        elapsed_->setText(formatTime(playback_->position()));
        seek_->setValue(int(playback_->position()));
    }
}

void MainWindow::saveSession()
{
    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    s.setValue(QStringLiteral("window/expanded"), expanded_);
    s.setValue(QStringLiteral("window/compact-size"), compactSize_);
    s.setValue(QStringLiteral("window/collapsed"), collapsed_);
    s.setValue(QStringLiteral("window/full-height"), collapsed_ ? fullHeight_ : height());
    s.setValue(QStringLiteral("window/playlist"), activePlaylist());
    s.setValue(QStringLiteral("playback/volume"), playback_->volume());
    s.setValue(QStringLiteral("playback/shuffle"), playback_->shuffle());
    s.setValue(QStringLiteral("playback/repeat"), int(playback_->repeat()));
    QStringList queued;
    for (const Track &t : playback_->queue()) queued << QString::number(t.id);
    s.setValue(QStringLiteral("playback/queue-ids"), queued);
    s.setValue(QStringLiteral("playback/context"), playback_->contextKey());
    QStringList listed;
    for (const Track &t : playback_->context()) listed << QString::number(t.id);
    s.setValue(QStringLiteral("playback/list"), listed);
    s.setValue(QStringLiteral("playback/track"), playback_->current().id);
    s.setValue(QStringLiteral("playback/position"), playback_->position());
    s.remove(QStringLiteral("playback/queue")); // old title-only queue
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) acceptCopy(event);
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls()) return;
    acceptCopy(event);
    const QStringList paths = localPaths(event->mimeData());
    if (paths.isEmpty()) status_->setText(tr("Those files are not on this computer"));
    importInto(paths, source_ == Source::Playlist ? activePlaylist() : -1, -1, false, false);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSession();
    QMainWindow::closeEvent(event);
}

} // namespace Rootnote
