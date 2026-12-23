#include "ui/main_window.h"
#include "ui/theme.h"
#include "ui/track_view.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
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
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QSettings>
#include <QShortcut>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace Rootnote {
namespace {

constexpr int artSize = 96;
constexpr int queueWidth = 240;

QToolButton *button(Theme::Glyph glyph, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setIcon(Theme::icon(glyph, Theme::Text));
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
    setMinimumSize(520, 360);
    resize(720, 480);
    buildUi();
    buildShortcuts();
    setStyleSheet(Theme::styleSheet());

    connect(library_, &MusicLibrary::errorOccurred, this,
            [this](const QString &m) { status_->setText(tr("Library error: %1").arg(m)); });
    connect(library_, &MusicLibrary::importFinished, this, [this](int request, const QVector<int> &ids, int added) {
        status_->setText(added == 1 ? tr("1 new track") : tr("%1 new tracks").arg(added));
        const Pending p = pending_.take(request);
        if (p.playlistId >= 0 && !ids.isEmpty()) {
            if (p.replace) savePlaylist(p.playlistId, {});
            const int before = library_->playlistTrackIds(p.playlistId).size();
            const int row = p.row < 0 ? before : qMin(p.row, before);
            insertIntoPlaylist(p.playlistId, ids, row);
            if (p.play)
                playback_->playFrom(library_->tracksByIds(library_->playlistTrackIds(p.playlistId)), row,
                                    QStringLiteral("playlist:%1").arg(p.playlistId));
        }
        if (source_ != Source::Playlist) reloadGroups();
        refreshTracks();
    });
    connect(playback_, &PlaybackController::currentChanged, this, [this] {
        updateHeader();
        updatePlayingRow();
    });
    connect(playback_, &PlaybackController::queueChanged, this, &MainWindow::refreshQueue);
    connect(playback_, &PlaybackController::modesChanged, this, &MainWindow::updateModes);
    connect(playback_, &PlaybackController::artworkChanged, this, &MainWindow::updateArtwork);
    connect(playback_, &PlaybackController::errorOccurred, this, [this](const QString &m) { status_->setText(m); });
    connect(playback_, &PlaybackController::stateChanged, this, [this](bool playing) {
        play_->setIcon(Theme::icon(playing ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::Background));
    });
    connect(playback_, &PlaybackController::positionChanged, this, [this](qint64 position, qint64 duration) {
        if (duration <= 0) return;
        total_->setText(formatTime(duration));
        if (seek_->isSliderDown()) return;
        seek_->setMaximum(int(duration));
        seek_->setValue(int(position));
        elapsed_->setText(formatTime(position));
    });

    if (library_->open()) restoreSession();
    updateModes();
    updateHeader();
    refreshQueue();
}

void MainWindow::buildUi()
{
    auto *root = new QWidget(this);
    auto *outer = new QVBoxLayout(root);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Header: what is playing comes first.
    auto *header = new QWidget(root);
    header->setObjectName(QStringLiteral("header"));
    header->setAttribute(Qt::WA_StyledBackground);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(12, 10, 12, 8);
    headerLayout->setSpacing(12);

    artwork_ = label(QStringLiteral("artwork"), header);
    artwork_->setFixedSize(artSize, artSize);
    artwork_->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(artwork_, 0, Qt::AlignTop);

    auto *info = new QVBoxLayout;
    info->setSpacing(4);
    headerLayout->addLayout(info, 1);

    auto *titleRow = new QHBoxLayout;
    auto *names = new QVBoxLayout;
    names->setSpacing(0);
    title_ = label(QStringLiteral("title"), header);
    subtitle_ = label(QStringLiteral("subtitle"), header);
    for (QLabel *l : {title_, subtitle_}) l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    names->addWidget(title_);
    names->addWidget(subtitle_);
    titleRow->addLayout(names, 1);
    auto *menuButton = button(Theme::Glyph::Menu, tr("Menu"), header);
    titleRow->addWidget(menuButton, 0, Qt::AlignTop);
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
    play_->setIcon(Theme::icon(Theme::Glyph::Play, Theme::Background));
    play_->setObjectName(QStringLiteral("play"));
    play_->setFixedSize(36, 36);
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
    controls->addStretch();
    controls->addWidget(volume_);
    info->addLayout(controls);
    outer->addWidget(header);

    // Middle: sidebar and groups (library mode), the list, the queue drawer.
    auto *middle = new QHBoxLayout;
    middle->setSpacing(1);
    sidebar_ = new QListWidget(root);
    sidebar_->setObjectName(QStringLiteral("sidebar"));
    sidebar_->addItems({tr("Playlists"), tr("All tracks"), tr("Artists"), tr("Albums"), tr("Genres"),
                        tr("Folders"), tr("Favorites"), tr("Recently added")});
    sidebar_->setFixedWidth(150);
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
    auto *addTab = textButton(QStringLiteral("+"), tabRow_);
    addTab->setToolTip(tr("New playlist (Ctrl+T)"));
    tabLayout->addWidget(tabs_);
    tabLayout->addWidget(addTab);
    tabLayout->addStretch();
    center->addWidget(tabRow_);

    search_ = new QLineEdit(root);
    search_->setPlaceholderText(tr("Search title, artist or album (Esc to close)"));
    search_->setClearButtonEnabled(true);
    search_->hide();
    center->addWidget(search_);

    model_ = new TrackModel(this);
    view_ = new TrackView(root);
    view_->setModel(model_);
    center->addWidget(view_, 1);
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
    queuePanel_->hide();
    middle->addWidget(queuePanel_);
    outer->addLayout(middle, 1);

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
    footerLayout->addWidget(queueButton_);
    footerLayout->addWidget(add);
    outer->addWidget(footer);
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
    menu->addAction(tr("Rescan library"), this, [this] {
        QStringList paths;
        for (const Track &t : library_->tracks()) paths << t.path;
        status_->setText(tr("Scanning…"));
        importInto(paths, -1, -1, false, false);
    });
    menu->addSeparator();
    menu->addAction(tr("Library mode"), this, [this] { setExpanded(!expanded_); });
    menu->addAction(tr("Search"), this, [this] { showSearch(true); });
    auto *opening = menu->addMenu(tr("When opening files"));
    auto *policy = new QActionGroup(this);
    const QString chosen = QSettings().value(QStringLiteral("open/policy"), QStringLiteral("play")).toString();
    const QList<QPair<QString, QString>> policies = {{tr("Add to playlist and play"), QStringLiteral("play")},
                                                     {tr("Add to playlist only"), QStringLiteral("append")},
                                                     {tr("Replace playlist and play"), QStringLiteral("replace")}};
    for (const auto &p : policies) {
        QAction *a = opening->addAction(p.first);
        a->setCheckable(true);
        a->setChecked(p.second == chosen);
        policy->addAction(a);
        const QString value = p.second;
        connect(a, &QAction::triggered, this, [value] { QSettings().setValue(QStringLiteral("open/policy"), value); });
    }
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
    connect(addTab, &QToolButton::clicked, this, &MainWindow::newPlaylist);
    connect(sidebar_, &QListWidget::currentRowChanged, this, [this](int row) {
        source_ = static_cast<Source>(row);
        reloadGroups();
        refreshTracks();
    });
    connect(groups_, &QListWidget::currentRowChanged, this, &MainWindow::refreshTracks);
    connect(view_, &QListView::activated, this, [this](const QModelIndex &i) { playRow(i.row()); });
    connect(view_, &QWidget::customContextMenuRequested, this, &MainWindow::showContextMenu);
    connect(view_, &TrackView::rowsMoved, this, &MainWindow::moveRows);
    connect(view_, &TrackView::filesDropped, this, [this](const QStringList &paths, int row) {
        importInto(paths, activePlaylist(), search_->text().isEmpty() ? row : -1, false, false);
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
        QAction *remove = m.addAction(tr("Delete playlist"));
        remove->setEnabled(tabs_->count() > 1);
        QAction *picked = m.exec(tabs_->mapToGlobal(pos));
        if (picked == rename) {
            const QString name = QInputDialog::getText(this, tr("Rename playlist"), tr("Name"), QLineEdit::Normal,
                                                       tabs_->tabText(tab)).trimmed();
            if (!name.isEmpty()) {
                library_->renamePlaylist(id, name);
                tabs_->setTabText(tab, name);
            }
        } else if (picked == remove
                   && QMessageBox::question(this, tr("Delete playlist"),
                                            tr("Delete \"%1\"? The music files are not touched.").arg(tabs_->tabText(tab)))
                          == QMessageBox::Yes) {
            library_->deletePlaylist(id);
            reloadTabs(-1);
        }
    });
    connect(queueButton_, &QToolButton::toggled, this, &MainWindow::setQueueVisible);
    connect(clear, &QToolButton::clicked, playback_, &PlaybackController::clearQueue);
}

void MainWindow::buildShortcuts()
{
    auto add = [this](const QKeySequence &key, auto slot) {
        connect(new QShortcut(key, this), &QShortcut::activated, this, slot);
    };
    add(Qt::Key_Space, [this] { playOrPause(); });
    add(Qt::CTRL | Qt::Key_Right, [this] { playback_->next(); });
    add(Qt::CTRL | Qt::Key_Left, [this] { playback_->previous(); });
    add(Qt::CTRL | Qt::Key_F, [this] { showSearch(true); });
    add(Qt::Key_Escape, [this] { showSearch(false); });
    add(Qt::CTRL | Qt::Key_L, [this] { setExpanded(!expanded_); });
    add(Qt::CTRL | Qt::Key_U, [this] { queueButton_->toggle(); });
    add(Qt::CTRL | Qt::Key_T, [this] { newPlaylist(); });
    add(Qt::CTRL | Qt::Key_O, [this] { chooseFiles(); });
    add(Qt::CTRL | Qt::Key_S, [this] { playback_->setShuffle(!playback_->shuffle()); });
    add(Qt::CTRL | Qt::Key_Q, [this] { close(); });

    auto *remove = new QShortcut(QKeySequence::Delete, view_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, &MainWindow::removeSelected);
    auto *unqueue = new QShortcut(QKeySequence::Delete, queueList_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(unqueue, &QShortcut::activated, this, [this] { playback_->removeQueued(queueList_->currentRow()); });
}

// ---- views -----------------------------------------------------------------

int MainWindow::activePlaylist() const
{
    return tabs_->currentIndex() < 0 ? -1 : tabs_->tabData(tabs_->currentIndex()).toInt();
}

QString MainWindow::viewKey() const
{
    if (source_ == Source::Playlist) return QStringLiteral("playlist:%1").arg(activePlaylist());
    const QString group = groups_->currentItem() ? groups_->currentItem()->data(Qt::UserRole).toString() : QString();
    return QStringLiteral("library:%1:%2").arg(int(source_)).arg(group);
}

void MainWindow::reloadTabs(int selectId)
{
    {
        const QSignalBlocker blocker(tabs_);
        while (tabs_->count()) tabs_->removeTab(0);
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
    case 2: return t.artist;
    case 3: return t.album;
    case 4: return t.genre.isEmpty() ? QStringLiteral("Unknown genre") : t.genre;
    case 5: return QFileInfo(t.path).absolutePath();
    }
    return {};
}

void MainWindow::reloadGroups()
{
    const bool grouped = source_ >= Source::Artists && source_ <= Source::Folders;
    const QSignalBlocker blocker(groups_);
    const QString previous = groups_->currentItem() ? groups_->currentItem()->data(Qt::UserRole).toString() : QString();
    groups_->clear();
    groups_->setVisible(grouped);
    if (!grouped) return;
    QStringList names;
    for (const Track &t : library_->tracks()) names << groupOf(t, int(source_));
    names.removeDuplicates();
    names.sort(Qt::CaseInsensitive);
    for (const QString &name : names) {
        auto *item = new QListWidgetItem(source_ == Source::Folders ? QDir(name).dirName() : name, groups_);
        item->setData(Qt::UserRole, name);
        item->setToolTip(name);
        if (name == previous) groups_->setCurrentItem(item);
    }
    if (!groups_->currentItem() && groups_->count()) groups_->setCurrentRow(0);
}

QVector<Track> MainWindow::sourceTracks() const
{
    if (source_ == Source::Playlist) return library_->tracksByIds(library_->playlistTrackIds(activePlaylist()));
    if (source_ == Source::Recent) return library_->recentTracks();
    const QVector<Track> all = library_->tracks();
    if (source_ == Source::AllTracks) return all;
    const QString group = groups_->currentItem() ? groups_->currentItem()->data(Qt::UserRole).toString() : QString();
    QVector<Track> out;
    for (const Track &t : all)
        if (source_ == Source::Favorites ? t.favorite : groupOf(t, int(source_)) == group) out << t;
    return out;
}

void MainWindow::refreshTracks()
{
    unfiltered_ = sourceTracks();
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
    model_->setTracks(visible);
    tabRow_->setVisible(source_ == Source::Playlist || expanded_);
    view_->setEditable(source_ == Source::Playlist);
    view_->setPlaceholder(!filter.isEmpty() ? tr("Nothing matches \"%1\"").arg(filter)
                          : source_ == Source::Playlist ? tr("Drop music here\nor press Add to choose files and folders")
                                                        : tr("Nothing here yet"));
    summary_->setText(visible.size() == 1 ? tr("1 track · %1").arg(formatTime(seconds * 1000))
                                          : tr("%1 tracks · %2").arg(visible.size()).arg(formatTime(seconds * 1000)));
    updatePlayingRow();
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
    fullTitle_ = has ? t.title : tr("Nothing playing");
    fullSubtitle_ = has ? QStringLiteral("%1 · %2").arg(t.artist, t.album) : tr("Double-click a track to start");
    title_->setToolTip(fullTitle_);
    subtitle_->setToolTip(fullSubtitle_);
    title_->setText(title_->fontMetrics().elidedText(fullTitle_, Qt::ElideRight, title_->width()));
    subtitle_->setText(subtitle_->fontMetrics().elidedText(fullSubtitle_, Qt::ElideRight, subtitle_->width()));
    setWindowTitle(has ? QStringLiteral("%1 — Rootnote").arg(t.title) : QStringLiteral("Rootnote"));
    elapsed_->setText(formatTime(0));
    total_->setText(formatTime(has ? t.durationSeconds * 1000LL : 0));
    seek_->setRange(0, has ? t.durationSeconds * 1000 : 0);
    seek_->setValue(0);

    // Folder artwork now; embedded artwork replaces it when the player reports it.
    QImage art;
    if (has) {
        const QDir dir = QFileInfo(t.path).absoluteDir();
        for (const char *name : {"cover.jpg", "cover.png", "folder.jpg", "folder.png", "front.jpg"})
            if (art.load(dir.filePath(QString::fromLatin1(name)))) break;
    }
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
    const int side = int(artSize * ratio);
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
    for (const Track &t : playback_->queue()) queueList_->addItem(QStringLiteral("%1 — %2").arg(t.title, t.artist));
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
    if (source_ == Source::Playlist) m.addAction(tr("Remove from playlist"), this, &MainWindow::removeSelected);
    m.exec(view_->viewport()->mapToGlobal(pos));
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
    const QString policy = QSettings().value(QStringLiteral("open/policy"), QStringLiteral("play")).toString();
    importInto(paths, activePlaylist(), -1, policy != QStringLiteral("append"), policy == QStringLiteral("replace"));
}

void MainWindow::chooseFiles()
{
    importInto(QFileDialog::getOpenFileNames(this, tr("Add music"), QString(),
                                             tr("Audio (*.mp3 *.flac *.ogg *.wav *.m4a *.aac)")),
               activePlaylist(), -1, false, false);
}

void MainWindow::chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Add music folder"));
    if (!folder.isEmpty()) importInto({folder}, activePlaylist(), -1, false, false);
}

void MainWindow::newPlaylist()
{
    const QString name = QInputDialog::getText(this, tr("New playlist"), tr("Name")).trimmed();
    if (name.isEmpty()) return;
    const int id = library_->createPlaylist(name);
    if (expanded_) sidebar_->setCurrentRow(0);
    reloadTabs(id);
}

void MainWindow::showSearch(bool visible)
{
    search_->setVisible(visible);
    if (visible) {
        search_->setFocus();
        search_->selectAll();
    } else {
        search_->clear();
        view_->setFocus();
    }
}

// Only presentation changes here, so playback carries on untouched.
void MainWindow::setExpanded(bool expanded)
{
    if (expanded == expanded_) return;
    expanded_ = expanded;
    sidebar_->setVisible(expanded);
    if (expanded) {
        resize(qMax(width(), 1080), qMax(height(), 660));
    } else {
        sidebar_->setCurrentRow(0); // back to the playlists
        groups_->hide();
        resize(720, 480);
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
    if (index < 0) { // played from a library view or the queue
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
    s.setValue(QStringLiteral("window/playlist"), activePlaylist());
    s.setValue(QStringLiteral("playback/volume"), playback_->volume());
    s.setValue(QStringLiteral("playback/shuffle"), playback_->shuffle());
    s.setValue(QStringLiteral("playback/repeat"), int(playback_->repeat()));
    QStringList queued;
    for (const Track &t : playback_->queue()) queued << QString::number(t.id);
    s.setValue(QStringLiteral("playback/queue-ids"), queued);
    s.setValue(QStringLiteral("playback/context"), playback_->contextKey());
    s.setValue(QStringLiteral("playback/track"), playback_->current().id);
    s.setValue(QStringLiteral("playback/position"), playback_->position());
    s.remove(QStringLiteral("playback/queue")); // old title-only queue
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSession();
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (title_) {
        title_->setText(title_->fontMetrics().elidedText(fullTitle_, Qt::ElideRight, title_->width()));
        subtitle_->setText(subtitle_->fontMetrics().elidedText(fullSubtitle_, Qt::ElideRight, subtitle_->width()));
    }
}

} // namespace Rootnote
