// The now-playing header, queue and lyrics.
#include "ui/main_window_internal.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSystemTrayIcon>
#include <QUrlQuery>

namespace Rootnote {

void MainWindow::playView(bool shuffled)
{
    if (model_->rowCount() == 0) return;
    playback_->clearQueue();
    playback_->setShuffle(shuffled);
    playRow(shuffled ? int(QRandomGenerator::global()->bounded(model_->rowCount())) : 0);
}

void MainWindow::updatePlayingRow()
{
    int row = -1;
    if (playback_->hasTrack()) {
        const bool isNowPlaying = source_ == Source::Playlist && activePlaylist() == 0 && !playback_->context().isEmpty();
        const int listIndex = (playback_->contextKey() == viewKey() || isNowPlaying) ? playback_->currentIndex() : -1;
        row = sourceRows_.indexOf(listIndex);
        if (listIndex < 0) {
            for (int i = 0; i < model_->tracks().size(); ++i)
                if (model_->tracks().at(i).id == playback_->current().id) { row = i; break; }
        }
    }
    model_->setPlayingRow(row);
    if (row >= 0 && source_ == Source::Playlist && activePlaylist() == 0)
        view_->scrollTo(model_->index(row), QAbstractItemView::EnsureVisible);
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
    queueButton_->setText(count ? tr("Queue · %1").arg(count) : tr("Queue"));
    queueButton_->setVisible(count > 0 || queueButton_->isChecked());
}

void MainWindow::placeQueueButton()
{
    auto *home = static_cast<QHBoxLayout *>(expanded_ ? viewBar_->layout() : tabRow_->layout());
    if (queueButton_->parentWidget() != home->parentWidget())
        home->insertWidget(expanded_ ? home->indexOf(playAll_) : home->count(), queueButton_);
    queueButton_->setVisible(!playback_->queue().isEmpty() || queueButton_->isChecked());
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
    heart_->setStyleSheet(QStringLiteral("color: %1;").arg(favorite ? Theme::Highlight : Theme::Muted));
}

void MainWindow::toggleFavorite()
{
    if (!playback_->hasTrack()) return;
    const QVector<Track> found = library_->tracksByIds({playback_->current().id});
    if (found.isEmpty()) return;
    library_->setFavorite(found.first().id, !found.first().favorite);
    refreshTracks();
}

void MainWindow::refreshLyrics()
{
    if (!lyricsView_) return;
    const Track t = playback_->hasTrack() ? playback_->current() : Track{};
    const LyricsData data = t.id >= 0 ? loadLyricsForTrack(t.path) : LyricsData{};
    lyricsView_->setTrack(t, t.id >= 0 ? coverFor(t.path) : QImage(), data, playback_->position(), playback_->isPlaying());

    // Automatically fetch synced lyrics when the Lyrics window is open and the track
    // either has no lyrics yet or only has unsynced/plain lyrics (e.g. embedded USLT / .txt).
    if (lyricsView_->isVisible() && t.id >= 0 && !data.synced && !data.instrumental
        && QSettings().value(QStringLiteral("ui/lyrics-autofetch"), true).toBool()
        && !lyricsAutoFetched_.contains(t.path)) {
        lyricsAutoFetched_.insert(t.path);
        fetchLyricsForCurrent(false, /*upgradeOnly=*/!data.isEmpty());
    }
}

void MainWindow::updateLyricsPosition(qint64 positionMs)
{
    if (!lyricsView_ || !lyricsView_->isVisible()) return;
    lyricsView_->setPosition(positionMs);
}

void MainWindow::saveLyricsManual(const QString &content, bool synced)
{
    if (!playback_->hasTrack()) return;
    QString err;
    const QString saved = saveLyricsForTrack(playback_->current().path, content, synced, &err);
    if (saved.isEmpty()) {
        status_->setText(err.isEmpty() ? tr("Could not save lyrics") : err);
        return;
    }
    refreshLyrics();
    status_->setText(synced ? tr("Saved synced lyrics") : tr("Saved lyrics"));
}

void MainWindow::nudgeLyricsOffset(int newOffsetMs)
{
    if (!playback_->hasTrack() || !lyricsView_) return;
    const LyricsData &cur = lyricsView_->lyrics();
    if (!cur.synced || cur.rawText.isEmpty()) return;
    const QString updated = applyLrcOffset(cur.rawText, newOffsetMs);
    QString err;
    if (saveLyricsForTrack(playback_->current().path, updated, true, &err).isEmpty()) {
        status_->setText(err.isEmpty() ? tr("Could not save timing offset") : err);
        return;
    }
    refreshLyrics();
    const double secs = newOffsetMs / 1000.0;
    status_->setText(tr("Lyrics offset: %1%2 s")
                         .arg(secs > 0 ? QStringLiteral("+") : QString())
                         .arg(secs, 0, 'f', 1));
}

void MainWindow::fetchLyricsForCurrent(bool pickVersion, bool upgradeOnly)
{
    if (!playback_->hasTrack()) {
        status_->setText(tr("Play a track to fetch lyrics"));
        return;
    }
    const Track track = playback_->current();
    if (!lyricsNet_) lyricsNet_ = new QNetworkAccessManager(this);
    if (lyricsView_ && !upgradeOnly) lyricsView_->setBusy(true, tr("Searching LRCLIB…"));
    if (!upgradeOnly) status_->setText(tr("Fetching lyrics for %1…").arg(track.title));

    auto applyMatch = [this, track, upgradeOnly](const LrclibMatch &m) {
        const bool synced = !m.syncedLyrics.isEmpty();
        if (upgradeOnly && !synced) return; // Keep existing plain lyrics if online has no synced version.
        const QString text = synced ? m.syncedLyrics
                           : !m.plainLyrics.isEmpty() ? m.plainLyrics
                           : m.instrumental ? QStringLiteral("[Instrumental]") : QString();
        if (text.isEmpty()) {
            if (!upgradeOnly) status_->setText(tr("No lyrics found online"));
            return;
        }
        QString err;
        const QString saved = saveLyricsForTrack(track.path, text, synced, &err);
        if (saved.isEmpty()) {
            if (!upgradeOnly) status_->setText(err.isEmpty() ? tr("Could not save lyrics") : err);
            return;
        }
        if (playback_->hasTrack() && playback_->current().path == track.path) refreshLyrics();
        status_->setText(m.instrumental ? tr("Marked as instrumental")
                         : synced ? tr("Saved synced lyrics") : tr("Saved lyrics"));
    };

    auto runSearch = [this, track, pickVersion, upgradeOnly, applyMatch](const LrclibMatch &plainFallback = {}) {
        QUrl url(QStringLiteral("https://lrclib.net/api/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("track_name"), track.title);
        if (!track.artist.isEmpty() && track.artist != QLatin1String("Unknown artist"))
            q.addQueryItem(QStringLiteral("artist_name"), track.artist);
        url.setQuery(q);
        QNetworkRequest req(url);
        req.setRawHeader("User-Agent", "Rootnote/0.2.0 (https://github.com/derrick62/rootnote)");
        QNetworkReply *reply = lyricsNet_->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, track, pickVersion, upgradeOnly, applyMatch, plainFallback] {
            const QByteArray data = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
            reply->deleteLater();
            if (lyricsView_ && !upgradeOnly) lyricsView_->setBusy(false);
            const QVector<LrclibMatch> matches = parseLrclibMatches(data);
            if (matches.isEmpty()) {
                if (!upgradeOnly && (!plainFallback.plainLyrics.isEmpty() || plainFallback.instrumental)) {
                    applyMatch(plainFallback);
                    return;
                }
                if (!upgradeOnly) {
                    status_->setText(tr("No lyrics found online"));
                    if (playback_->hasTrack() && playback_->current().path == track.path) refreshLyrics();
                }
                return;
            }
            if (!pickVersion) {
                // Prefer the synced match closest to the track's actual duration so timing stays accurate.
                int bestIdx = -1;
                int bestDiff = std::numeric_limits<int>::max();
                for (int i = 0; i < matches.size(); ++i) {
                    if (matches[i].syncedLyrics.isEmpty()) continue;
                    const int diff = (track.durationSeconds > 0 && matches[i].duration > 0)
                                         ? qAbs(matches[i].duration - track.durationSeconds)
                                         : 0;
                    if (diff < bestDiff) {
                        bestDiff = diff;
                        bestIdx = i;
                    }
                }
                if (bestIdx >= 0) { applyMatch(matches[bestIdx]); return; }
                if (upgradeOnly) return;
                if (!plainFallback.plainLyrics.isEmpty() || plainFallback.instrumental) {
                    applyMatch(plainFallback);
                    return;
                }
                applyMatch(matches.first());
                return;
            }
            QStringList labels;
            for (const LrclibMatch &m : matches) {
                const QString kind = !m.syncedLyrics.isEmpty() ? tr("Synced")
                                   : m.instrumental ? tr("Instrumental") : tr("Plain");
                const QString dur = m.duration > 0
                                        ? QStringLiteral("%1:%2").arg(m.duration / 60).arg(m.duration % 60, 2, 10, QLatin1Char('0'))
                                        : QStringLiteral("--:--");
                labels << QStringLiteral("%1 — %2 (%3 · %4)").arg(m.trackName, m.artistName, dur, kind);
            }
            bool ok = false;
            const QString chosen = QInputDialog::getItem(this, tr("Choose lyrics version"),
                                                         tr("Matches from LRCLIB:"), labels, 0, false, &ok);
            const int idx = labels.indexOf(chosen);
            if (ok && idx >= 0 && idx < matches.size()) applyMatch(matches.at(idx));
        });
    };

    if (pickVersion) {
        runSearch();
        return;
    }

    QUrl url(QStringLiteral("https://lrclib.net/api/get"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("track_name"), track.title);
    if (!track.artist.isEmpty() && track.artist != QLatin1String("Unknown artist"))
        q.addQueryItem(QStringLiteral("artist_name"), track.artist);
    if (!track.album.isEmpty() && track.album != QLatin1String("Unknown album"))
        q.addQueryItem(QStringLiteral("album_name"), track.album);
    if (track.durationSeconds > 0)
        q.addQueryItem(QStringLiteral("duration"), QString::number(track.durationSeconds));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "Rootnote/0.2.0 (https://github.com/derrick62/rootnote)");
    QNetworkReply *reply = lyricsNet_->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, applyMatch, runSearch] {
        const bool ok = reply->error() == QNetworkReply::NoError;
        const QByteArray data = ok ? reply->readAll() : QByteArray();
        reply->deleteLater();
        const QVector<LrclibMatch> matches = parseLrclibMatches(data);
        if (!matches.isEmpty()) {
            const LrclibMatch &m = matches.first();
            if (!m.syncedLyrics.isEmpty() || m.instrumental) {
                if (lyricsView_) lyricsView_->setBusy(false);
                applyMatch(m);
                return;
            }
            // Exact match had plain lyrics only — check search for a synced version before falling back.
            runSearch(m);
            return;
        }
        runSearch();
    });
}

void MainWindow::showTrackBanner(bool forcePreview)
{
    if (!forcePreview) {
        if (!playback_->hasTrack()) return;
        const auto mode = static_cast<TrackBanner::Mode>(
            qBound(0, QSettings().value(QStringLiteral("ui/track-banner"), 0).toInt(), 2));
        if (mode == TrackBanner::Mode::Off) return;
        if (mode == TrackBanner::Mode::Unfocused && isActiveWindow() && !isMinimized()) return;
    }

    if (!banner_) {
        banner_ = new TrackBanner(nullptr);
        connect(banner_, &TrackBanner::clicked, this, [this] {
            showNormal();
            raise();
            activateWindow();
        });
        connect(banner_, &TrackBanner::previousRequested, playback_, &PlaybackController::previous);
        connect(banner_, &TrackBanner::playPauseRequested, this, &MainWindow::playOrPause);
        connect(banner_, &TrackBanner::nextRequested, playback_, &PlaybackController::next);
        connect(this, &QObject::destroyed, banner_, &QObject::deleteLater);
    }
    if (playback_->hasTrack()) {
        const Track &t = playback_->current();
        banner_->present(t, coverFor(t.path), playback_->isPlaying(), reduceMotion_, this);
    } else {
        Track sample;
        sample.title = tr("Sample Track Preview");
        sample.artist = tr("Rootnote");
        sample.album = tr("Preview Banner");
        sample.durationSeconds = 215;
        banner_->present(sample, QImage(), true, reduceMotion_, this);
    }
}

void MainWindow::toggleMute()
{
    if (!volume_) return;
    if (muted_ || volume_->value() == 0) {
        muted_ = false;
        const int target = preMuteVolume_ > 0 ? preMuteVolume_ : 80;
        volume_->setValue(target);
        status_->setText(tr("Unmuted (%1%)").arg(target));
    } else {
        preMuteVolume_ = volume_->value();
        muted_ = true;
        volume_->setValue(0);
        status_->setText(tr("Muted"));
    }
    updateMuteIcon();
}

void MainWindow::updateMuteIcon()
{
    if (!mute_) return;
    const bool isMuted = muted_ || (volume_ && volume_->value() == 0);
    const auto glyph = isMuted ? Theme::Glyph::VolumeMuted : Theme::Glyph::Volume;
    mute_->setProperty("glyph", int(glyph));
    mute_->setIcon(Theme::icon(glyph, isMuted ? Theme::Highlight : Theme::Secondary));
    mute_->setToolTip(isMuted ? tr("Unmute (M)") : tr("Mute (M)"));
}

void MainWindow::jumpToPlayingTrack()
{
    if (!playback_->hasTrack()) return;
    setCollapsed(false);
    // If the playing track is already in the visible list, scroll straight to it.
    for (int i = 0; i < model_->tracks().size(); ++i) {
        if (model_->tracks().at(i).id == playback_->current().id) {
            const QModelIndex idx = model_->index(i);
            view_->setCurrentIndex(idx);
            view_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
            view_->setFocus();
            return;
        }
    }
    // Otherwise jump directly to Now playing where the active session lives.
    search_->clear();
    source_ = Source::Playlist;
    sidebar_->setCurrentRow(0);
    tabs_->setCurrentIndex(0);
    refreshTracks();
    for (int i = 0; i < model_->tracks().size(); ++i) {
        if (model_->tracks().at(i).id == playback_->current().id) {
            const QModelIndex idx = model_->index(i);
            view_->setCurrentIndex(idx);
            view_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
            view_->setFocus();
            break;
        }
    }
}

void MainWindow::setSleepTimer(int minutes, bool afterTrack)
{
    cancelSleepTimer();
    if (afterTrack) {
        sleepAfterTrack_ = true;
        status_->setText(tr("Sleep timer: pause after current track"));
        return;
    }
    if (minutes <= 0) return;
    if (!sleepTimer_) {
        sleepTimer_ = new QTimer(this);
        sleepTimer_->setSingleShot(true);
        connect(sleepTimer_, &QTimer::timeout, this, [this] {
            if (!playback_->isPlaying()) {
                cancelSleepTimer();
                return;
            }
            sleepRestoreVolume_ = playback_->volume();
            if (!sleepFadeTimer_) {
                sleepFadeTimer_ = new QTimer(this);
                sleepFadeTimer_->setInterval(200);
                connect(sleepFadeTimer_, &QTimer::timeout, this, &MainWindow::stepSleepFade);
            }
            sleepFadeTimer_->start();
        });
    }
    const int waitMs = qMax(0, minutes * 60000 - 5000);
    sleepTimer_->start(waitMs);
    status_->setText(tr("Sleep timer set for %1 minutes").arg(minutes));
}

void MainWindow::stepSleepFade()
{
    const int cur = playback_->volume();
    const int step = qMax(1, sleepRestoreVolume_ / 25); // 25 steps * 200ms = ~5s smooth fade
    if (cur <= step) {
        sleepFadeTimer_->stop();
        playback_->pause();
        if (sleepRestoreVolume_ >= 0) {
            playback_->setVolume(sleepRestoreVolume_);
            if (volume_) {
                const QSignalBlocker b(volume_);
                volume_->setValue(sleepRestoreVolume_);
            }
            sleepRestoreVolume_ = -1;
        }
        status_->setText(tr("Sleep timer finished — playback paused"));
    } else {
        playback_->setVolume(cur - step);
    }
}

void MainWindow::cancelSleepTimer()
{
    const bool wasActive = sleepAfterTrack_
                           || (sleepTimer_ && sleepTimer_->isActive())
                           || (sleepFadeTimer_ && sleepFadeTimer_->isActive());
    sleepAfterTrack_ = false;
    if (sleepTimer_) sleepTimer_->stop();
    if (sleepFadeTimer_) sleepFadeTimer_->stop();
    if (sleepRestoreVolume_ >= 0) {
        playback_->setVolume(sleepRestoreVolume_);
        sleepRestoreVolume_ = -1;
    }
    if (wasActive && status_) status_->setText(tr("Sleep timer cancelled"));
}

void MainWindow::setupTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    tray_ = new QSystemTrayIcon(QIcon(Theme::appLogo(32, devicePixelRatioF())), this);
    auto *menu = new QMenu(this);
    trayNowPlaying_ = menu->addAction(tr("Nothing playing"));
    trayNowPlaying_->setEnabled(false);
    menu->addSeparator();
    trayPlayPause_ = menu->addAction(tr("Play"), this, &MainWindow::playOrPause);
    menu->addAction(tr("Next"), playback_, &PlaybackController::next);
    menu->addAction(tr("Previous"), playback_, &PlaybackController::previous);
    menu->addSeparator();
    menu->addAction(tr("Show / Hide Rootnote"), this, [this] {
        if (isVisible() && !isMinimized()) {
            hide();
        } else {
            showNormal();
            raise();
            activateWindow();
        }
    });
    menu->addAction(tr("Quit"), this, &MainWindow::quitApp);
    tray_->setContextMenu(menu);
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (isVisible() && !isMinimized()) {
                hide();
            } else {
                showNormal();
                raise();
                activateWindow();
            }
        }
    });
    tray_->show();
    updateTray();
}

void MainWindow::updateTray()
{
    if (!tray_) return;
    const bool has = playback_->hasTrack();
    const bool playing = playback_->isPlaying();
    const QString label = has ? QStringLiteral("%1 · %2").arg(playback_->current().title, playback_->current().artist)
                              : tr("Nothing playing");
    tray_->setToolTip(has ? QStringLiteral("Rootnote — %1").arg(label) : QStringLiteral("Rootnote"));
    if (trayNowPlaying_) trayNowPlaying_->setText(label);
    if (trayPlayPause_) trayPlayPause_->setText(playing ? tr("Pause") : tr("Play"));
}

void MainWindow::quitApp()
{
    quitting_ = true;
    close();
}

} // namespace Rootnote
