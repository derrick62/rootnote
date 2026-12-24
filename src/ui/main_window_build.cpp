// Builds the widgets, menu and keyboard shortcuts.
#include "ui/main_window_internal.h"

namespace Rootnote {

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
    artwork_->setCursor(Qt::PointingHandCursor);
    artwork_->setToolTip(tr("Jump to playing track (Ctrl+J)"));
    artwork_->installEventFilter(this);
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
    title_->setCursor(Qt::PointingHandCursor);
    title_->installEventFilter(this);
    subtitle_ = new ElidedLabel(header);
    subtitle_->setObjectName(QStringLiteral("subtitle"));
    for (QLabel *l : {title_, subtitle_}) l->setTextFormat(Qt::PlainText);
    for (QLabel *l : {title_, subtitle_}) l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    names->addWidget(title_);
    names->addWidget(subtitle_);
    titleRow->addLayout(names, 1);
    auto *menuButton = button(Theme::Glyph::Menu, tr("Menu"), header);
    collapse_ = button(Theme::Glyph::Collapse, tr("Hide playlist (Ctrl+P)"), header);
    mode_ = button(Theme::Glyph::Library, tr("Library mode (Ctrl+L)"), header);
    mode_->setCheckable(true);
    lyricsBtn_ = button(Theme::Glyph::Lyrics, tr("Lyrics (Ctrl+Y)"), header);
    lyricsBtn_->setCheckable(true);
    connect(lyricsBtn_, &QToolButton::toggled, this, &MainWindow::setLyricsVisible);
    windowRow->addWidget(lyricsBtn_);
    windowRow->addWidget(mode_);
    windowRow->addWidget(collapse_);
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
    seek_->wheelStep = 5000;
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
    mute_ = button(Theme::Glyph::Volume, tr("Mute / unmute (M)"), header);
    mute_->setFixedSize(28, 28);
    mute_->setIconSize({15, 15});
    connect(mute_, &QToolButton::clicked, this, &MainWindow::toggleMute);
    volume_ = new SeekSlider(header);
    volume_->wheelStep = 5;
    volume_->setRange(0, 100);
    volume_->setFixedWidth(100);
    volume_->setAccessibleName(tr("Volume"));
    volume_->setToolTip(tr("Volume (scroll to adjust)"));
    controls->addWidget(shuffle_);
    controls->addWidget(previous);
    controls->addWidget(play_);
    controls->addWidget(next);
    controls->addWidget(repeat_);
    controls->addSpacing(18);
    controls->addWidget(mute_);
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
    auto *tabRefresh = button(Theme::Glyph::Refresh, tr("Rescan library (F5)"), tabRow_);
    connect(tabRefresh, &QToolButton::clicked, this, &MainWindow::scanLibrary);
    tabLayout->addWidget(tabRefresh);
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
    auto *heading = new QVBoxLayout;
    heading->setSpacing(2);
    heading->addStretch();
    heading->addWidget(viewTitle_);
    heading->addWidget(albumMeta_);
    heading->addStretch();
    barLayout->addLayout(heading, 1);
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
    auto *viewRefresh = button(Theme::Glyph::Refresh, tr("Rescan library (F5)"), viewBar_);
    connect(viewRefresh, &QToolButton::clicked, this, &MainWindow::scanLibrary);
    barLayout->addWidget(sortBox_);
    barLayout->addWidget(sortDir_);
    barLayout->addWidget(viewRefresh);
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

    emptyCard_ = new QWidget(root);
    auto *emptyLayout = new QVBoxLayout(emptyCard_);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    emptyLayout->setSpacing(10);
    emptyLayout->addStretch();
    auto *emptyNote = new QLabel(QStringLiteral("♪"), emptyCard_);
    emptyNote->setAlignment(Qt::AlignCenter);
    emptyNote->setStyleSheet(QStringLiteral("font-size: 32px;"));
    auto *emptyHeading = new QLabel(tr("Your library is empty"), emptyCard_);
    emptyHeading->setObjectName(QStringLiteral("viewTitle"));
    emptyHeading->setAlignment(Qt::AlignCenter);
    auto *emptySub = new QLabel(tr("Scan your music folder or open audio files to start listening."), emptyCard_);
    emptySub->setObjectName(QStringLiteral("subtitle"));
    emptySub->setAlignment(Qt::AlignCenter);
    emptySub->setWordWrap(true);
    auto *emptyActions = new QHBoxLayout;
    emptyActions->addStretch();
    auto *scanBtn = textButton(tr("Scan music folder…"), emptyCard_);
    scanBtn->setObjectName(QStringLiteral("pill"));
    auto *openBtn = textButton(tr("Open files…"), emptyCard_);
    openBtn->setObjectName(QStringLiteral("pill"));
    connect(scanBtn, &QToolButton::clicked, this, &MainWindow::chooseFolder);
    connect(openBtn, &QToolButton::clicked, this, &MainWindow::chooseFiles);
    emptyActions->addWidget(scanBtn);
    emptyActions->addWidget(openBtn);
    emptyActions->addStretch();
    emptyLayout->addWidget(emptyNote);
    emptyLayout->addWidget(emptyHeading);
    emptyLayout->addWidget(emptySub);
    emptyLayout->addSpacing(4);
    emptyLayout->addLayout(emptyActions);
    emptyLayout->addStretch();
    emptyCard_->hide();
    center->addWidget(emptyCard_, 1);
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

    lyricsView_ = new LyricsView(nullptr);
    connect(lyricsView_, &LyricsView::seekRequested, playback_, &PlaybackController::seek);
    connect(lyricsView_, &LyricsView::previousRequested, playback_, &PlaybackController::previous);
    connect(lyricsView_, &LyricsView::playPauseRequested, this, &MainWindow::playOrPause);
    connect(lyricsView_, &LyricsView::nextRequested, playback_, &PlaybackController::next);
    connect(lyricsView_, &LyricsView::fetchRequested, this, [this] { fetchLyricsForCurrent(false); });
    connect(lyricsView_, &LyricsView::searchMatchesRequested, this, [this] { fetchLyricsForCurrent(true); });
    connect(lyricsView_, &LyricsView::saveManualRequested, this, &MainWindow::saveLyricsManual);
    connect(lyricsView_, &LyricsView::offsetChanged, this, &MainWindow::nudgeLyricsOffset);
    connect(lyricsView_, &LyricsView::visibilityChanged, this, [this](bool vis) {
        if (!lyricsBtn_) return;
        const QSignalBlocker b(lyricsBtn_);
        lyricsBtn_->setChecked(vis);
        lyricsBtn_->setIcon(Theme::icon(Theme::Glyph::Lyrics, vis ? Theme::Highlight : Theme::Muted));
    });
    connect(this, &QObject::destroyed, lyricsView_, &QObject::deleteLater);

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
        const QVector<int> ids = !playback_->context().isEmpty()
                                     ? idsOf(playback_->context())
                                     : library_->playlistTrackIds(0);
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
    queueButton_->hide();
    bodyLayout->addWidget(footer);
    outer->addWidget(body_, 1);
    // Each control sits next to the thing it affects.
    playAll_ = playAll;
    shuffleAll_ = shuffleAll;
    addButton_ = add;
    add->setText(tr("+ Add"));
    barLayout->insertWidget(barLayout->indexOf(playAll), saveAs_);
    barLayout->insertWidget(barLayout->indexOf(playAll), queueButton_);
    barLayout->insertWidget(barLayout->indexOf(playAll), add);
    center->addWidget(status_);
    center->addWidget(backCard_); // resume action stays at the bottom of the content area
    summary_->hide(); // shown as part of the list heading
    footer->hide();

    side_ = new QWidget(root);
    side_->setFixedWidth(170);
    side_->setObjectName(QStringLiteral("sidePanel"));
    side_->setAttribute(Qt::WA_StyledBackground);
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
    auto openPlaylistMenu = [this](int tab) {
        if (tab < 0 || tab >= tabs_->count()) return;
        const int id = tabs_->tabData(tab).toInt();
        QMenu m(this);
        QAction *rename = m.addAction(tr("Rename…"));
        QAction *exp = m.addAction(tr("Export (.m3u8)…"));
        QAction *remove = m.addAction(tr("Delete playlist"));
        rename->setEnabled(id != 0);
        remove->setEnabled(id != 0);
        QAction *picked = m.exec(QCursor::pos());
        if (picked == exp) {
            exportPlaylist(tabs_->tabText(tab), library_->tracksByIds(library_->playlistTrackIds(id)));
        } else if (picked == rename) {
            const QString name = QInputDialog::getText(this, tr("Rename playlist"), tr("Name"), QLineEdit::Normal,
                                                       tabs_->tabText(tab)).trimmed();
            if (!name.isEmpty()) {
                library_->renamePlaylist(id, name);
                reloadTabs(activePlaylist()); // shows the name actually stored
                syncPlaylists();
            }
        } else if (picked == remove
                   && QMessageBox::question(this, tr("Delete playlist"),
                                            tr("Delete \"%1\"? The music files are not touched.").arg(tabs_->tabText(tab)))
                          == QMessageBox::Yes) {
            library_->deletePlaylist(id);
            undo_.clear();
            reloadTabs(0);
            syncPlaylists();
        }
    };
    connect(playlists_, &QWidget::customContextMenuRequested, this, [this, openPlaylistMenu](const QPoint &pos) {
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
            } else if (picked == del
                       && QMessageBox::question(this, tr("Delete smart playlist"),
                                                tr("Delete this smart playlist? Its rules are lost; the music files are not touched."))
                              == QMessageBox::Yes) {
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
        openPlaylistMenu(target);
    });

    setCentralWidget(root);

    // Menus
    auto *addMenu = new QMenu(this);
    addMenu->addAction(tr("Add files…"), this, &MainWindow::chooseFiles);
    addMenu->addAction(tr("Add folder…"), this, &MainWindow::chooseFolder);
    add->setMenu(addMenu);
    add->setPopupMode(QToolButton::InstantPopup);

    // The menu holds actions. Anything set once and left alone lives in Settings.
    auto *menu = new QMenu(this);
    menu->addActions(addMenu->actions());
    menu->addAction(tr("Rescan library (F5)"), this, &MainWindow::scanLibrary);
    QMenu *lists = menu->addMenu(tr("Playlists"));
    lists->addAction(tr("New playlist"), this, &MainWindow::newPlaylist);
    lists->addAction(tr("New smart playlist…"), this, &MainWindow::createSmartPlaylist);
    lists->addSeparator();
    lists->addAction(tr("Import (.m3u/.m3u8)…"), this, [this] { importM3uPlaylist(); });
    lists->addAction(tr("Export current view (.m3u8)…"), this, [this] {
        const QString name = viewTitle_->text().isEmpty() ? QStringLiteral("playlist") : viewTitle_->text();
        exportPlaylist(name, unfiltered_);
    });
    menu->addAction(tr("Undo (Ctrl+Z)"), this, &MainWindow::undo);
    menu->addSeparator();
    menu->addAction(tr("Library mode (Ctrl+L)"), this, [this] { setExpanded(!expanded_); });
    menu->addAction(tr("Show or hide playlist (Ctrl+P)"), this, [this] { setCollapsed(!collapsed_); });
    menu->addAction(tr("Search (Ctrl+F)"), this, [this] { showSearch(true); });
    menu->addAction(tr("Up next (Ctrl+U)"), this, [this] { setCollapsed(false); queueButton_->toggle(); });
    menu->addAction(tr("Lyrics (Ctrl+Y)"), this, [this] { setLyricsVisible(!lyricsView_->isVisible()); });
    menu->addAction(tr("Equalizer… (Ctrl+E)"), this, &MainWindow::openEqualizer);
    auto *sleepMenu = menu->addMenu(tr("Sleep timer"));
    sleepMenu->addAction(tr("Off"), this, &MainWindow::cancelSleepTimer);
    for (int mins : {15, 30, 45, 60})
        sleepMenu->addAction(tr("%1 minutes").arg(mins), this, [this, mins] { setSleepTimer(mins, false); });
    sleepMenu->addAction(tr("After current track"), this, [this] { setSleepTimer(0, true); });
    menu->addSeparator();
    menu->addAction(tr("Settings… (Ctrl+,)"), this, [this] { openSettings(0); });
    menu->addAction(tr("Keyboard shortcuts"), this, &MainWindow::showShortcuts);
    menu->addAction(tr("About Rootnote"), this, &MainWindow::showAbout);
    menu->addSeparator();
    menu->addAction(tr("Quit"), this, &MainWindow::quitApp);
    reduceMotion_ = QSettings().value(QStringLiteral("ui/reduce-motion"), false).toBool();
    static_cast<TrackDelegate *>(view_->itemDelegate())->dense =
        QSettings().value(QStringLiteral("ui/dense"), false).toBool();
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
    connect(volume_, &QSlider::valueChanged, this, [this](int v) {
        if (v > 0 && muted_) muted_ = false;
        if (v == 0 && !muted_) muted_ = true;
        playback_->setVolume(v);
        updateMuteIcon();
    });
    connect(seek_, &SeekSlider::wheelStepped, playback_, &PlaybackController::seek);
    connect(seek_, &QSlider::sliderMoved, this, [this](int v) { elapsed_->setText(formatTime(v)); });
    connect(seek_, &QSlider::sliderReleased, this, [this] { playback_->seek(seek_->value()); });
    connect(seek_, &QSlider::actionTriggered, this, [this](int action) {
        if (action != QAbstractSlider::SliderMove) playback_->seek(seek_->sliderPosition()); // keyboard, wheel
    });
    searchTimer_ = new QTimer(this);
    searchTimer_->setSingleShot(true);
    searchTimer_->setInterval(120);
    connect(searchTimer_, &QTimer::timeout, this, &MainWindow::refreshTracks);
    connect(search_, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.isEmpty()) refreshTracks(); // clearing is immediate
        else searchTimer_->start();
    });
    connect(search_, &QLineEdit::returnPressed, this, [this] {
        if (model_->rowCount() > 0) {
            playRow(0);
            view_->setFocus();
        }
    });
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
    connect(tabs_, &QWidget::customContextMenuRequested, this, [this, openPlaylistMenu](const QPoint &pos) {
        openPlaylistMenu(tabs_->tabAt(pos));
    });
    connect(queueButton_, &QToolButton::toggled, this, &MainWindow::setQueueVisible);
    connect(clear, &QToolButton::clicked, this, [this] {
        rememberQueue();
        playback_->clearQueue();
    });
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
    add(Qt::Key_Slash, [this] {
        if (!qobject_cast<QLineEdit *>(QApplication::focusWidget())) showSearch(true);
    });
    add(Qt::Key_M, [this] {
        if (!qobject_cast<QLineEdit *>(QApplication::focusWidget())) toggleMute();
    });
    add(Qt::CTRL | Qt::Key_J, [this] { jumpToPlayingTrack(); });
    add(Qt::Key_Escape, [this] { showSearch(false); });
    add(Qt::CTRL | Qt::Key_L, [this] { setExpanded(!expanded_); });
    add(Qt::CTRL | Qt::Key_U, [this] { setCollapsed(false); queueButton_->toggle(); });
    add(Qt::CTRL | Qt::Key_T, [this] { newPlaylist(); });
    add(Qt::CTRL | Qt::Key_O, [this] { chooseFiles(); });
    add(Qt::Key_F5, [this] { scanLibrary(); });
    add(Qt::CTRL | Qt::Key_R, [this] { scanLibrary(); });
    add(Qt::CTRL | Qt::Key_S, [this] { playback_->setShuffle(!playback_->shuffle()); });
    add(Qt::CTRL | Qt::Key_E, [this] { openEqualizer(); });
    add(Qt::CTRL | Qt::Key_Y, [this] { setLyricsVisible(!lyricsView_->isVisible()); });
    add(Qt::CTRL | Qt::Key_Q, [this] { quitApp(); });
    add(Qt::CTRL | Qt::Key_Comma, [this] { openSettings(0); });

    auto *remove = new QShortcut(QKeySequence::Delete, view_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, &MainWindow::removeSelected);
    auto *unqueue = new QShortcut(QKeySequence::Delete, queueList_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(unqueue, &QShortcut::activated, this, [this] {
        rememberQueue();
        playback_->removeQueued(queueList_->currentRow());
    });
}

// ---- views -----------------------------------------------------------------

} // namespace Rootnote
