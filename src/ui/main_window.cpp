// Start-up and the wiring between library, playback and window.
#include "ui/main_window_internal.h"

namespace Rootnote {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), library_(new MusicLibrary(this)), playback_(new PlaybackController(this))
{
    setWindowTitle(QStringLiteral("Rootnote"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setAcceptDrops(true);
    setMinimumSize(480, 340);
    setMaximumSize(760, 680);
    resize(580, 440);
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
#ifdef ROOTNOTE_HAS_MPRIS
    new Mpris(playback_, this);
#endif
#ifdef ROOTNOTE_HAS_WIN_MEDIA_KEYS
    new WinMediaKeys(playback_, this);
#endif
    setupTray();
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
        existsCache().clear();
        coverMissing_.clear(); // new artwork may have arrived
        // External file-manager opens are a fresh temporary listening session.
        // They must not mutate the active saved playlist or inherit its queue.
        if (p.play && p.playlistId < 0 && !ids.isEmpty()) {
            startSession(ids);
            reloadGroups();
            return;
        }
        if (p.playlistId < 0)
            status_->setText(added > 0 ? tr("Library updated · %1 new").arg(added) : tr("Library up to date"));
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
        if (sleepAfterTrack_) {
            sleepAfterTrack_ = false;
            playback_->pause();
            status_->setText(tr("Sleep timer finished — playback paused"));
        }
        updateHeader();
        if (source_ == Source::Playlist && activePlaylist() == 0) refreshTracks();
        else updatePlayingRow();
        refreshLyrics();
        updateBackCard(); // offer the way back as soon as something else plays
        updateTray();
        if (playback_->isPlaying()) showTrackBanner();
    });
    connect(playback_, &PlaybackController::queueChanged, this, &MainWindow::refreshQueue);
    connect(playback_, &PlaybackController::modesChanged, this, &MainWindow::updateModes);
    connect(playback_, &PlaybackController::artworkChanged, this, &MainWindow::updateArtwork);
    connect(playback_, &PlaybackController::errorOccurred, this, [this](const QString &m) { status_->setText(m); });
    connect(playback_, &PlaybackController::outputLost, this,
            [this] { status_->setText(tr("Audio output disconnected — playback paused")); });
    connect(playback_, &PlaybackController::stateChanged, this, [this](bool playing) {
        play_->setIcon(Theme::icon(playing ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::OnAccent));
        updateTabDot();
        updateTray();
        if (banner_) banner_->setPlaying(playing);
        if (lyricsView_) lyricsView_->setPlaying(playing);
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
        existsCache().clear();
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

} // namespace Rootnote
