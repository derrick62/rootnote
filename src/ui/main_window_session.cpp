// Remembering and restoring where the listener was.
#include "ui/main_window_internal.h"
#include <QSystemTrayIcon>

namespace Rootnote {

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

void MainWindow::restoreSession()
{
    QSettings s;
    reloadTabs(s.value(QStringLiteral("window/playlist"), -1).toInt());
    if (s.value(QStringLiteral("window/expanded"), false).toBool()) {
        expanded_ = true;
        sidebar_->setVisible(true);
        mode_->setChecked(true);
    }
    compactSize_ = s.value(QStringLiteral("window/compact-size"), QSize(580, 440)).toSize()
                       .boundedTo(QSize(760, 680)).expandedTo(QSize(480, 340));
    librarySize_ = s.value(QStringLiteral("window/library-size"), QSize(1100, 700)).toSize()
                       .expandedTo(QSize(880, 560));
    if (s.contains(QStringLiteral("window/compact-pos"))) {
        compactPos_ = s.value(QStringLiteral("window/compact-pos")).toPoint();
        hasCompactPos_ = true;
    }
    if (s.contains(QStringLiteral("window/library-pos"))) {
        libraryPos_ = s.value(QStringLiteral("window/library-pos")).toPoint();
        hasLibraryPos_ = true;
    }
    libraryMaximized_ = s.value(QStringLiteral("window/library-maximized"), false).toBool();
    fullHeight_ = s.value(QStringLiteral("window/full-height"), 440).toInt();

    applyWindowBounds();
    if (!expanded_) {
        QRect r(hasCompactPos_ ? compactPos_ : pos(), compactSize_);
        if (!hasCompactPos_) {
            if (QScreen *scr = QGuiApplication::primaryScreen())
                r.moveCenter(scr->availableGeometry().center());
        }
        setGeometry(clampRectToScreen(r, this));
    } else {
        QRect r(hasLibraryPos_ ? libraryPos_ : pos(), librarySize_);
        if (!hasLibraryPos_) {
            if (QScreen *scr = QGuiApplication::primaryScreen())
                r.moveCenter(scr->availableGeometry().center());
        }
        setGeometry(clampRectToScreen(r, this));
        if (libraryMaximized_) showMaximized();
    }
    updateShellChrome();
    if (s.value(QStringLiteral("window/collapsed"), false).toBool()) {
        setCollapsed(true);
        fullHeight_ = s.value(QStringLiteral("window/full-height"), 440).toInt();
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
    if (expanded_) libraryMaximized_ = isMaximized();
    if (!collapsed_ && !isMaximized() && !isFullScreen()) {
        if (expanded_) {
            librarySize_ = size().expandedTo(QSize(880, 560));
            libraryPos_ = pos();
            hasLibraryPos_ = true;
        } else {
            compactSize_ = size().boundedTo(QSize(760, 680)).expandedTo(QSize(480, 340));
            compactPos_ = pos();
            hasCompactPos_ = true;
        }
    }
    s.setValue(QStringLiteral("window/compact-size"), compactSize_);
    s.setValue(QStringLiteral("window/library-size"), librarySize_);
    if (hasCompactPos_) s.setValue(QStringLiteral("window/compact-pos"), compactPos_);
    if (hasLibraryPos_) s.setValue(QStringLiteral("window/library-pos"), libraryPos_);
    s.setValue(QStringLiteral("window/library-maximized"), libraryMaximized_);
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

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!quitting_ && tray_ && tray_->isVisible()
        && QSettings().value(QStringLiteral("ui/close-to-tray"), false).toBool()) {
        saveSession();
        hide();
        event->ignore();
        return;
    }
    if (lyricsView_) lyricsView_->close();
    if (banner_) banner_->dismiss();
    if (tray_) tray_->hide();
    saveSession();
    QMainWindow::closeEvent(event);
}

} // namespace Rootnote
