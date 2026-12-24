// The now-playing header, queue and lyrics.
#include "ui/main_window_internal.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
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
    lyricsView_->setTrack(t, t.id >= 0 ? coverFor(t.path) : QImage(), data, playback_->position());

    // Opt-in auto-fetch when the Lyrics panel is open and no local lyrics exist yet.
    if (lyricsPanel_ && lyricsPanel_->isVisible() && t.id >= 0 && data.isEmpty()
        && QSettings().value(QStringLiteral("ui/lyrics-autofetch"), false).toBool()
        && !lyricsAutoFetched_.contains(t.path)) {
        lyricsAutoFetched_.insert(t.path);
        fetchLyricsForCurrent(false);
    }
}

void MainWindow::updateLyricsPosition(qint64 positionMs)
{
    if (!lyricsPanel_ || !lyricsPanel_->isVisible() || !lyricsView_) return;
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

void MainWindow::fetchLyricsForCurrent(bool pickVersion)
{
    if (!playback_->hasTrack()) {
        status_->setText(tr("Play a track to fetch lyrics"));
        return;
    }
    const Track track = playback_->current();
    if (!lyricsNet_) lyricsNet_ = new QNetworkAccessManager(this);
    if (lyricsView_) lyricsView_->setBusy(true, tr("Searching LRCLIB…"));
    status_->setText(tr("Fetching lyrics for %1…").arg(track.title));

    auto applyMatch = [this, track](const LrclibMatch &m) {
        const bool synced = !m.syncedLyrics.isEmpty();
        const QString text = synced ? m.syncedLyrics
                           : !m.plainLyrics.isEmpty() ? m.plainLyrics
                           : m.instrumental ? QStringLiteral("[Instrumental]") : QString();
        if (text.isEmpty()) {
            status_->setText(tr("No lyrics found online"));
            return;
        }
        QString err;
        const QString saved = saveLyricsForTrack(track.path, text, synced, &err);
        if (saved.isEmpty()) {
            status_->setText(err.isEmpty() ? tr("Could not save lyrics") : err);
            return;
        }
        if (playback_->hasTrack() && playback_->current().path == track.path) refreshLyrics();
        status_->setText(m.instrumental ? tr("Marked as instrumental")
                         : synced ? tr("Saved synced lyrics") : tr("Saved lyrics"));
    };

    auto runSearch = [this, track, pickVersion, applyMatch]() {
        QUrl url(QStringLiteral("https://lrclib.net/api/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("track_name"), track.title);
        if (!track.artist.isEmpty() && track.artist != QLatin1String("Unknown artist"))
            q.addQueryItem(QStringLiteral("artist_name"), track.artist);
        url.setQuery(q);
        QNetworkRequest req(url);
        req.setRawHeader("User-Agent", "Rootnote/0.2.0 (https://github.com/derick/rootnote)");
        QNetworkReply *reply = lyricsNet_->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, track, pickVersion, applyMatch] {
            const QByteArray data = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
            reply->deleteLater();
            if (lyricsView_) lyricsView_->setBusy(false);
            const QVector<LrclibMatch> matches = parseLrclibMatches(data);
            if (matches.isEmpty()) {
                status_->setText(tr("No lyrics found online"));
                if (playback_->hasTrack() && playback_->current().path == track.path) refreshLyrics();
                return;
            }
            if (!pickVersion) {
                for (const LrclibMatch &m : matches)
                    if (!m.syncedLyrics.isEmpty()) { applyMatch(m); return; }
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
    req.setRawHeader("User-Agent", "Rootnote/0.2.0 (https://github.com/derick/rootnote)");
    QNetworkReply *reply = lyricsNet_->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, applyMatch, runSearch] {
        const bool ok = reply->error() == QNetworkReply::NoError;
        const QByteArray data = ok ? reply->readAll() : QByteArray();
        reply->deleteLater();
        const QVector<LrclibMatch> matches = parseLrclibMatches(data);
        if (!matches.isEmpty()) {
            if (lyricsView_) lyricsView_->setBusy(false);
            applyMatch(matches.first());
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

} // namespace Rootnote
