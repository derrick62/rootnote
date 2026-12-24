// What the person does: add, edit, import, export and remove.
#include "ui/main_window_internal.h"

#include <QClipboard>
#include <QDialog>
#include <QFormLayout>
#include <QPushButton>
#include <QSysInfo>

namespace Rootnote {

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
    m.addAction(tr("Open containing folder"), this, [picked] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(picked.first().path).absolutePath()));
    });
    if (source_ == Source::Playlist) m.addAction(tr("Remove from playlist"), this, &MainWindow::removeSelected);
    m.exec(view_->viewport()->mapToGlobal(pos));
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
    const QVector<int> ids = (playlistId == 0 && !playback_->context().isEmpty())
                                 ? idsOf(playback_->context())
                                 : library_->playlistTrackIds(playlistId);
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
    if (playlistId == 0 || playback_->contextKey() == QStringLiteral("playlist:%1").arg(playlistId))
        playback_->updateContext(library_->tracksByIds(ids));
    if (source_ == Source::Playlist && playlistId == activePlaylist()) refreshTracks();
}

void MainWindow::insertIntoPlaylist(int playlistId, const QVector<int> &ids, int row)
{
    if (playlistId < 0) return;
    QVector<int> list = (playlistId == 0 && !playback_->context().isEmpty())
                            ? idsOf(playback_->context())
                            : library_->playlistTrackIds(playlistId);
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
    if (folder.isEmpty()) return;

    // Remember this folder so auto-detection (QFileSystemWatcher) and manual rescans keep it fresh.
    const QString clean = QDir::cleanPath(folder);
    QStringList folders = musicFolders();
    bool alreadyCovered = false;
    for (const QString &f : folders) {
        const QString existing = QDir::cleanPath(f);
        if (clean == existing || clean.startsWith(existing + QLatin1Char('/'))) {
            alreadyCovered = true;
            break;
        }
    }
    if (!alreadyCovered) {
        folders << clean;
        QSettings().setValue(QStringLiteral("library/folders"), folders);
    }
    watchFolders();
    importInto({folder}, activePlaylist(), -1, false, false);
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

void MainWindow::openSettings(int page)
{
    if (!settings_) {
        SettingsDialog::Hooks hooks;
        hooks.fillColourMenu = [this](QMenu *menu) { buildThemeMenu(menu); };
        hooks.chooseLayout = [this](int preset) {
            QSettings().setValue(QStringLiteral("ui/layout"), preset);
            applyLayout(static_cast<LayoutPreset>(preset));
        };
        hooks.setDense = [this](bool on) {
            QSettings().setValue(QStringLiteral("ui/dense"), on);
            static_cast<TrackDelegate *>(view_->itemDelegate())->dense = on;
            view_->doItemsLayout();
        };
        hooks.setReduceMotion = [this](bool on) {
            reduceMotion_ = on;
            QSettings().setValue(QStringLiteral("ui/reduce-motion"), on);
        };
        hooks.folders = [this] { return musicFolders(); };
        hooks.setFolders = [this](const QStringList &folders) {
            QSettings().setValue(QStringLiteral("library/folders"), folders);
            if (!watcher_->directories().isEmpty()) watcher_->removePaths(watcher_->directories());
            scanLibrary();
        };
        hooks.rescan = [this] { scanLibrary(); };
        hooks.openEqualizer = [this] { openEqualizer(); };
        hooks.previewBanner = [this] { showTrackBanner(true); };
        settings_ = new SettingsDialog(playback_, scrobbler_, hooks, this);
    }
    settings_->showPage(static_cast<SettingsDialog::Page>(page));
}

void MainWindow::showShortcuts()
{
    const QList<QPair<QString, QString>> keys = {
        {tr("Space"), tr("Play or pause")}, {tr("Ctrl+Left / Right"), tr("Previous / next")},
        {tr("Ctrl+S"), tr("Shuffle")}, {tr("Ctrl+D"), tr("Favorite")}, {tr("M"), tr("Mute / unmute")},
        {tr("Ctrl+F / /"), tr("Search (Enter plays top match)")}, {tr("Ctrl+J"), tr("Jump to playing track")},
        {tr("Ctrl+L"), tr("Library mode")}, {tr("Ctrl+P"), tr("Show or hide playlist")},
        {tr("Ctrl+U"), tr("Up next")}, {tr("Ctrl+Y"), tr("Lyrics")}, {tr("Ctrl+E"), tr("Equalizer")},
        {tr("Ctrl+T"), tr("New playlist")}, {tr("Ctrl+O"), tr("Add files")},
        {tr("F5 / Ctrl+R"), tr("Rescan library")}, {tr("Ctrl+Z"), tr("Undo")},
        {tr("Delete"), tr("Remove selected")}, {tr("Ctrl+,"), tr("Settings")}, {tr("Ctrl+Q"), tr("Quit")}};
    QString table = QStringLiteral("<table cellpadding='3'>");
    for (const auto &k : keys)
        table += QStringLiteral("<tr><td><b>%1</b></td><td>%2</td></tr>").arg(k.first, k.second);
    QMessageBox::information(this, tr("Keyboard shortcuts"), table + QStringLiteral("</table>"));
}

void MainWindow::showAbout()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("About Rootnote"));
    dlg.setFixedWidth(440);
    dlg.setStyleSheet(Theme::styleSheet()
                      + QStringLiteral(
                            "#aboutCard{background:%1;border:1px solid %2;border-radius:10px}"
                            "#aboutBadge{background:%3;color:%4;border-radius:6px;padding:2px 8px;font-size:11px;font-weight:600}"
                            "#aboutName{font-size:20px;font-weight:700;color:%5}"
                            "QPushButton{background:%6;color:%5;border:0;border-radius:6px;padding:6px 14px}"
                            "QPushButton:hover{background:%3;color:%4}")
                            .arg(Theme::Surface, Theme::Divider, Theme::PlayingRow, Theme::Highlight, Theme::Text, Theme::Raised));

    auto *outer = new QVBoxLayout(&dlg);
    outer->setContentsMargins(20, 18, 20, 16);
    outer->setSpacing(14);

    // Header: logo + name + version pill + tagline
    auto *head = new QHBoxLayout;
    head->setSpacing(14);
    auto *logo = new QLabel(&dlg);
    logo->setFixedSize(64, 64);
    logo->setPixmap(Theme::appLogo(64, devicePixelRatioF()));
    head->addWidget(logo, 0, Qt::AlignTop);

    auto *titleCol = new QVBoxLayout;
    titleCol->setSpacing(3);
    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(8);
    auto *name = new QLabel(QStringLiteral("Rootnote"), &dlg);
    name->setObjectName(QStringLiteral("aboutName"));
    auto *ver = new QLabel(QStringLiteral("v%1 Beta").arg(QStringLiteral(ROOTNOTE_VERSION)), &dlg);
    ver->setObjectName(QStringLiteral("aboutBadge"));
    nameRow->addWidget(name);
    nameRow->addWidget(ver);
    nameRow->addStretch();
    auto *tagline = new QLabel(tr("Your library. Your sound."), &dlg);
    tagline->setObjectName(QStringLiteral("subtitle"));
    auto *desc = new QLabel(tr("A fast, local-first Linux music player."), &dlg);
    desc->setObjectName(QStringLiteral("subtitle"));
    titleCol->addLayout(nameRow);
    titleCol->addWidget(tagline);
    titleCol->addWidget(desc);
    head->addLayout(titleCol, 1);
    outer->addLayout(head);

    // Developer, links & tech stack card
    auto *card = new QWidget(&dlg);
    card->setObjectName(QStringLiteral("aboutCard"));
    card->setAttribute(Qt::WA_StyledBackground);
    auto *form = new QFormLayout(card);
    form->setContentsMargins(14, 12, 14, 12);
    form->setVerticalSpacing(8);
    form->setHorizontalSpacing(14);

    auto makeLink = [&](const QString &href, const QString &text) {
        auto *l = new QLabel(QStringLiteral("<a href='%1' style='color:%2;text-decoration:none'>%3</a>")
                                 .arg(href, Theme::Highlight, text),
                             card);
        l->setOpenExternalLinks(true);
        l->setTextInteractionFlags(Qt::TextBrowserInteraction);
        return l;
    };

    form->addRow(tr("Developer"), new QLabel(QStringLiteral("Derrick Bwalya"), card));
    form->addRow(tr("GitHub"), makeLink(QStringLiteral("https://github.com/derrick62/rootnote"),
                                        QStringLiteral("github.com/derrick62/rootnote")));
    form->addRow(tr("Issues"), makeLink(QStringLiteral("https://github.com/derrick62/rootnote/issues"),
                                        tr("Report a bug or request a feature")));
    form->addRow(tr("Email"), makeLink(QStringLiteral("mailto:derickbwalya50@gmail.com"),
                                       QStringLiteral("derickbwalya50@gmail.com")));
    auto *stack = new QLabel(QStringLiteral("Qt %1 · GStreamer 1.0 · TagLib · SQLite").arg(QString::fromLatin1(qVersion())), card);
    stack->setObjectName(QStringLiteral("subtitle"));
    stack->setWordWrap(true);
    form->addRow(tr("Powered by"), stack);
    outer->addWidget(card);

    auto *privacy = new QLabel(tr("Local-first — no accounts, no tracking, no background telemetry."), &dlg);
    privacy->setObjectName(QStringLiteral("status"));
    privacy->setWordWrap(true);
    outer->addWidget(privacy);

    // Buttons
    auto *buttons = new QHBoxLayout;
    auto *copyBtn = new QPushButton(tr("Copy system info"), &dlg);
    auto *closeBtn = new QPushButton(tr("Close"), &dlg);
    closeBtn->setDefault(true);
    connect(copyBtn, &QPushButton::clicked, &dlg, [copyBtn] {
        const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP", QStringLiteral("unknown"));
        const QString info = QStringLiteral("Rootnote %1 | Qt %2 | %3 (%4) | Desktop: %5")
                                 .arg(QStringLiteral(ROOTNOTE_VERSION),
                                      QString::fromLatin1(qVersion()),
                                      QSysInfo::prettyProductName(),
                                      QSysInfo::currentCpuArchitecture(),
                                      desktop);
        QApplication::clipboard()->setText(info);
        copyBtn->setText(QObject::tr("Copied!"));
    });
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    buttons->addWidget(copyBtn);
    buttons->addStretch();
    buttons->addWidget(closeBtn);
    outer->addLayout(buttons);

    dlg.exec();
}

} // namespace Rootnote
