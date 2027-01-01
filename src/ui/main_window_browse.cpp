// The library and playlist views: what is listed and how.
#include "ui/main_window_internal.h"

namespace Rootnote {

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

// Library tabs leave out files that are gone and video containers (which only appear in Now playing / Favorites).
QVector<Track> MainWindow::availableTracks() const
{
    QVector<Track> out;
    for (const Track &t : library_->tracks())
        if (!MusicLibrary::isVideoContainer(t.path) && fileExists(t.path)) out << t;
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
    if (source_ == Source::Playlist) {
        if (activePlaylist() == 0 && !playback_->context().isEmpty())
            return playback_->context();
        return library_->tracksByIds(library_->playlistTrackIds(activePlaylist()));
    }
    if (source_ == Source::SmartPlaylist) {
        for (const SmartPlaylist &sp : library_->smartPlaylists())
            if (sp.id == activeSmartId_)
                return MusicLibrary::evaluateSmartPlaylist(sp, availableTracks());
        return {};
    }
    QVector<Track> out;
    if (source_ == Source::Recent) {
        for (const Track &t : library_->recentTracks())
            if (!MusicLibrary::isVideoContainer(t.path) && fileExists(t.path)) out << t;
    } else if (source_ == Source::Favorites) {
        // Favorites intentionally include favorited video containers as well as audio tracks.
        for (const Track &t : library_->tracks())
            if (t.favorite && fileExists(t.path)) out << t;
    } else {
        const QVector<Track> all = availableTracks();
        if (source_ == Source::AllTracks) {
            out = all;
        } else {
            const QString group = currentGroup();
            for (const Track &t : all)
                if (groupOf(t, int(source_)) == group) out << t;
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
    blank = source_ == Source::Artists ? rounded(blank) : softened(blank, 8);
    for (const Album &a : list) {
        if (!filter.isEmpty() && !QString(a.name + QLatin1Char(' ') + a.artist).contains(filter, Qt::CaseInsensitive))
            continue;
        auto *item = new QListWidgetItem(covers_.value(a.key, QIcon(blank)),
                                         source_ == Source::Artists ? a.name : QStringLiteral("%1\n%2").arg(a.name, a.artist), albums_);
        item->setData(Qt::UserRole, a.key);
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        item->setToolTip(item->text());
        if (!covers_.contains(a.key) && !coverMissing_.contains(a.key)) coverQueue_.insert(a.key, a.path);
    }
    summary_->setText(source_ == Source::Artists ? tr("Artists: %1").arg(albums_->count())
                                                 : tr("Albums: %1").arg(albums_->count()));
    coverTimer_->start(0);
}

// Covers are read one at a time on a worker thread, so scrolling stays smooth.
void MainWindow::loadNextCover()
{
    coverTimer_->stop();
    if (coverThread_ || coverQueue_.isEmpty()) return;
    const QString key = coverQueue_.constBegin().key();
    const QString path = coverQueue_.take(key);
    auto image = std::make_shared<QImage>();
    coverThread_ = QThread::create([image, path] {
        const QImage full = coverFor(path);
        if (full.isNull()) return;
        const QImage filled = full.scaled(132, 132, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        *image = filled.copy((filled.width() - 132) / 2, (filled.height() - 132) / 2, 132, 132);
    });
    connect(coverThread_, &QThread::finished, this, [this, key, image] {
        coverThread_->deleteLater();
        coverThread_ = nullptr;
        if (image->isNull()) {
            coverMissing_.insert(key);
        } else {
            const QPixmap square = QPixmap::fromImage(*image);
            // Album keys hold a line break; artist keys do not.
            const QIcon icon(key.contains(QLatin1Char('\n')) ? softened(square, 8) : rounded(square));
            covers_.insert(key, icon);
            for (int i = 0; i < albums_->count(); ++i)
                if (albums_->item(i)->data(Qt::UserRole).toString() == key) albums_->item(i)->setIcon(icon);
        }
        loadNextCover();
    });
    coverThread_->start();
}

MainWindow::~MainWindow()
{
    if (coverThread_) coverThread_->wait();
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
    placeQueueButton();
    auto *home = static_cast<QHBoxLayout *>(expanded_ ? viewBar_->layout() : tabRow_->layout());
    if (addButton_->parentWidget() != home->parentWidget())
        home->insertWidget(expanded_ ? home->indexOf(playAll_) : -1, addButton_);
    side_->setVisible(expanded_);
    if (expanded_) search_->show();
    view_->setEditable(source_ == Source::Playlist);
    // Inside one album every row would repeat the same name.
    static_cast<TrackDelegate *>(view_->itemDelegate())->columns = expanded_ && source_ != Source::Albums;
    view_->setPlaceholder(!filter.isEmpty() ? tr("Nothing matches \"%1\"").arg(filter)
                          : source_ == Source::Playlist ? tr("Drop music here\nor press Add to choose files and folders")
                          : source_ == Source::Recent ? tr("Nothing added yet\nAdd a music folder in Settings")
                                                        : tr("No music found\nAdd a music folder in Settings"));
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
    back_->setVisible((source_ == Source::Albums || source_ == Source::Artists) && !openAlbum_.isEmpty());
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
            albumCover_->setPixmap(artist ? rounded(picture) : softened(picture, 12));
            albumCover_->setVisible(true);
        }
    }
    const bool showFirstRun = emptyCard_ && !grid && source_ == Source::Playlist && activePlaylist() == 0
                              && visible.isEmpty() && filter.isEmpty() && library_->tracks().isEmpty();
    if (emptyCard_) emptyCard_->setVisible(showFirstRun);
    view_->setVisible(!grid && !showFirstRun);
    albums_->setVisible(grid);
    if (grid) reloadAlbums();
    if (source_ == Source::Favorites && visible.isEmpty() && filter.isEmpty())
        view_->setPlaceholder(tr("Right-click a track and choose Add to favorites"));
    const QString heading = source_ == Source::Playlist ? tabs_->tabText(tabs_->currentIndex()) : viewTitle_->text();
    viewTitle_->setText(grid ? summary_->text() : album ? heading : heading + QStringLiteral(" · ") + summary_->text());
    syncPlaylists();
    updateHeart();
    updatePlayingRow();
    updateBackCard();
    updateTabDot();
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

} // namespace Rootnote
