#include "library/lyrics.h"
#include "library/music_library.h"
#include "playback/playback_controller.h"
#include "platform/scrobbler.h"
#include "ui/convert_dialog.h"
#include "ui/equalizer_dialog.h"
#include "ui/theme.h"
#include "ui/track_view.h"

#include <QApplication>
#include <QDataStream>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <QtTest>
#include <cmath>

using namespace Rootnote;

static void writeWav(const QString &path, int seconds)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    const quint32 rate = 8000, bytes = rate * 2 * seconds;
    QDataStream s(&f);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData("RIFF", 4); s << quint32(36 + bytes); s.writeRawData("WAVEfmt ", 8);
    s << quint32(16) << quint16(1) << quint16(1) << rate << quint32(rate * 2) << quint16(2) << quint16(16);
    s.writeRawData("data", 4); s << bytes;
    f.write(QByteArray(int(bytes), '\0'));
}

static QVector<Track> makeTracks(int n)
{
    QVector<Track> out;
    for (int i = 0; i < n; ++i) {
        Track t;
        t.id = i + 1;
        t.path = QStringLiteral("/nowhere/%1.wav").arg(i);
        t.title = QString::number(i + 1);
        out << t;
    }
    return out;
}

class CoreTest : public QObject {
    Q_OBJECT
private slots:
    void rescanKeepsIdsAndReadsDuration()
    {
        QTemporaryDir dir;
        writeWav(dir.filePath("a.wav"), 2);
        writeWav(dir.filePath("b.wav"), 3);
        MusicLibrary lib;
        QVERIFY(lib.open(dir.filePath("t.db")));
        QSignalSpy spy(&lib, &MusicLibrary::importFinished);
        lib.importPaths({dir.path()});
        QVERIFY(spy.wait(5000));
        const auto first = spy.at(0).at(1).value<QVector<int>>();
        QCOMPARE(first.size(), 2);
        QCOMPARE(spy.at(0).at(2).toInt(), 2);
        lib.setFavorite(first.at(0), true);
        lib.importPaths({dir.path()});
        QVERIFY(spy.wait(5000));
        QCOMPARE(spy.at(1).at(1).value<QVector<int>>(), first);
        QCOMPARE(spy.at(1).at(2).toInt(), 0);
        const auto tracks = lib.tracksByIds(first);
        QCOMPARE(tracks.at(0).durationSeconds, 2);
        QCOMPARE(tracks.at(1).durationSeconds, 3);
        QVERIFY(tracks.at(0).favorite);

        const int list = lib.createPlaylist("x");
        QVERIFY(lib.setPlaylistTracks(list, {first[1], first[0], first[1]}));
        QCOMPARE(lib.playlistTrackIds(list), (QVector<int>{first[1], first[0], first[1]}));
    }

    void queuePlaysFirstThenListResumes()
    {
        PlaybackController p;
        const auto t = makeTracks(3);
        p.playFrom(t, 0, "x");
        p.enqueue(t.at(2));
        p.next();
        QCOMPARE(p.current().id, 3);
        QCOMPARE(p.currentIndex(), -1);
        QVERIFY(p.queue().isEmpty());
        p.next();
        QCOMPARE(p.current().id, 2);
        p.previous();
        QCOMPARE(p.current().id, 1);
    }

    void repeatAllWraps()
    {
        PlaybackController p;
        p.playFrom(makeTracks(2), 1, "x");
        p.setRepeat(PlaybackController::Repeat::All);
        p.next();
        QCOMPARE(p.current().id, 1);
    }

    void shuffleHearsEveryTrackOnce()
    {
        PlaybackController p;
        p.playFrom(makeTracks(20), 0, "x");
        p.setShuffle(true);
        QSet<int> heard{p.current().id};
        for (int i = 0; i < 19; ++i) {
            p.next();
            QVERIFY(!heard.contains(p.current().id));
            heard.insert(p.current().id);
        }
        QCOMPARE(heard.size(), 20);
    }

    void editingTheListKeepsPlace()
    {
        PlaybackController p;
        auto t = makeTracks(4);
        p.playFrom(t, 1, "x");
        t.move(1, 3);
        p.updateContext(t);
        QCOMPARE(p.currentIndex(), 3);
        t = makeTracks(4);
        p.playFrom(t, 1, "x");
        t.removeAt(1); // remove the playing track
        p.updateContext(t);
        p.next();
        QCOMPARE(p.current().id, 3);
    }

    void replayGainMathAndClippingPrevention()
    {
        Track t;
        t.hasTrackGain = true;
        t.trackGainDb = -6.0206;
        t.trackPeak = 0.9;
        t.hasAlbumGain = true;
        t.albumGainDb = -12.0412;
        t.albumPeak = 0.95;

        QCOMPARE(PlaybackController::replayGainLinear(t, PlaybackController::ReplayGainMode::Off), 1.0);
        QVERIFY(std::abs(PlaybackController::replayGainLinear(t, PlaybackController::ReplayGainMode::Track) - 0.5) < 0.01);
        QVERIFY(std::abs(PlaybackController::replayGainLinear(t, PlaybackController::ReplayGainMode::Album) - 0.25) < 0.01);

        // Album fallback to Track when album gain is absent.
        t.hasAlbumGain = false;
        QVERIFY(std::abs(PlaybackController::replayGainLinear(t, PlaybackController::ReplayGainMode::Album) - 0.5) < 0.01);

        // Peak-clipping prevention: +6 dB (~2.0x) with peak 0.8 must clamp to 1.0 / 0.8 = 1.25.
        t.trackGainDb = 6.0206;
        t.trackPeak = 0.8;
        QVERIFY(std::abs(PlaybackController::replayGainLinear(t, PlaybackController::ReplayGainMode::Track) - 1.25) < 0.01);
    }

    void equalizerDspPresetsAndClamping()
    {
        QTemporaryDir cfgDir;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, cfgDir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("RootnoteTest"));
        QCoreApplication::setApplicationName(QStringLiteral("RootnoteTest"));

        PlaybackController p;
        QVERIFY(p.hasEqDsp());
        QCOMPARE(PlaybackController::eqBandLabels().size(), 10);
        QCOMPARE(PlaybackController::builtInEqPresets().size(), 8);

        p.setEqEnabled(true);
        QVERIFY(p.isEqEnabled());
        p.setEqPreampDb(25.0);
        QCOMPARE(p.eqPreampDb(), 12.0);
        p.setEqBand(0, -30.0);
        p.setEqBand(9, 18.0);
        QCOMPARE(p.eqBands()[0], -12.0);
        QCOMPARE(p.eqBands()[9], 12.0);

        const QString name = QStringLiteral("__test_eq_preset__");
        EqPreset custom{name, -1.5, {1.0, 2.0, 3.0, 0.0, -1.0, -2.0, 0.5, 1.5, 2.5, 3.5}};
        EqualizerDialog::saveCustomPreset(custom);
        bool found = false;
        for (const EqPreset &pr : EqualizerDialog::customPresets()) {
            if (pr.name == name) {
                found = true;
                QCOMPARE(pr.preampDb, -1.5);
                QCOMPARE(pr.bands[2], 3.0);
            }
        }
        QVERIFY(found);
        EqualizerDialog::deleteCustomPreset(name);
    }

    void gaplessAndCrossfadeTransitions()
    {
        QTemporaryDir dir;
        const QString aPath = dir.filePath("a.wav");
        const QString bPath = dir.filePath("b.wav");
        writeWav(aPath, 1);
        writeWav(bPath, 1);

        Track a, b;
        a.id = 1; a.path = aPath; a.title = "A"; a.durationSeconds = 1;
        b.id = 2; b.path = bPath; b.title = "B"; b.durationSeconds = 1;

        // Gapless transition between two 1s WAV tracks.
        PlaybackController p;
        p.setCrossfadeSeconds(0);
        p.setGaplessEnabled(true);
        QSignalSpy spy(&p, &PlaybackController::currentChanged);
        p.playFrom({a, b}, 0, "x");
        QCOMPARE(p.current().id, 1);
        QTRY_COMPARE_WITH_TIMEOUT(p.current().id, 2, 4000);
        QVERIFY(spy.count() >= 2);

        // Crossfade transition between two 5s WAV tracks with 2s crossfade.
        const QString cPath = dir.filePath("c.wav");
        const QString dPath = dir.filePath("d.wav");
        writeWav(cPath, 5);
        writeWav(dPath, 5);
        Track c, d;
        c.id = 3; c.path = cPath; c.title = "C"; c.durationSeconds = 5;
        d.id = 4; d.path = dPath; d.title = "D"; d.durationSeconds = 5;

        p.setCrossfadeSeconds(2);
        QCOMPARE(p.crossfadeSeconds(), 2);
        p.playFrom({c, d}, 0, "cf");
        QTRY_VERIFY_WITH_TIMEOUT(p.duration() >= 4500, 3000);
        p.seek(2600); // ~2.4s remaining -> enters 2s crossfade window shortly
        QTRY_VERIFY_WITH_TIMEOUT(p.isCrossfading() || p.current().id == 4, 3000);
        QCOMPARE(p.current().id, 4);
        QTRY_VERIFY_WITH_TIMEOUT(!p.isCrossfading(), 4000);
    }

    void librarySortingFieldsAndMissingValues()
    {
        Track a, b, c;
        a.id = 1; a.title = "Track 10"; a.artist = "Beta"; a.year = 2020; a.durationSeconds = 180; a.addedAt = 100;
        b.id = 2; b.title = "track 2";  b.artist = "alpha"; b.year = 0;    b.durationSeconds = 90;  b.addedAt = 300;
        c.id = 3; c.title = "Alpha";    c.artist = "Gamma"; c.year = 1995; c.durationSeconds = 240; c.addedAt = 200;

        QVector<Track> list = {a, b, c};
        sortTracks(list, SortField::Title, true);
        QCOMPARE(list[0].id, 3); // Alpha
        QCOMPARE(list[1].id, 2); // track 2 (natural sort before Track 10)
        QCOMPARE(list[2].id, 1); // Track 10

        sortTracks(list, SortField::Year, true);
        QCOMPARE(list[0].id, 3); // 1995
        QCOMPARE(list[1].id, 1); // 2020
        QCOMPARE(list[2].id, 2); // missing year at bottom

        sortTracks(list, SortField::Year, false);
        QCOMPARE(list[0].id, 1); // 2020
        QCOMPARE(list[1].id, 3); // 1995
        QCOMPARE(list[2].id, 2); // missing year still at bottom

        sortTracks(list, SortField::Duration, false);
        QCOMPARE(list[0].id, 3);
        QCOMPARE(list[1].id, 1);
        QCOMPARE(list[2].id, 2);

        sortTracks(list, SortField::RecentlyAdded, false);
        QCOMPARE(list[0].id, 2);
        QCOMPARE(list[1].id, 3);
        QCOMPARE(list[2].id, 1);
    }

    void m3uExportAndImportRoundTrip()
    {
        QTemporaryDir dir;
        const QString p1 = dir.filePath("01 first.wav");
        const QString p2 = dir.filePath("02 café.wav");
        writeWav(p1, 1);
        writeWav(p2, 1);

        Track t1, t2;
        t1.path = p1; t1.artist = "Artist A"; t1.title = "First"; t1.durationSeconds = 123;
        t2.path = p2; t2.artist = "Artist B"; t2.title = "Café";  t2.durationSeconds = 45;

        const QString m3u = dir.filePath("export.m3u8");
        QString err;
        QVERIFY(MusicLibrary::exportM3u8(m3u, {t1, t2}, &err));
        QVERIFY(err.isEmpty());

        const M3uImportResult res1 = MusicLibrary::parseM3u(m3u);
        QVERIFY(res1.error.isEmpty());
        QCOMPARE(res1.missingCount, 0);
        QCOMPARE(res1.existingPaths, (QStringList{p1, p2}));

        // Test relative paths, file:// URL, CRLF, comments, and a missing file.
        const QString customM3u = dir.filePath("mixed.m3u");
        QFile f(customM3u);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#EXTM3U\r\n"
                "# comment\r\n"
                "02 café.wav\r\n"
                "nonexistent.mp3\r\n"
                + QUrl::fromLocalFile(p1).toEncoded() + "\r\n");
        f.close();

        const M3uImportResult res2 = MusicLibrary::parseM3u(customM3u);
        QCOMPARE(res2.missingCount, 1);
        QCOMPARE(res2.existingPaths, (QStringList{p2, p1}));
    }

    void tagEditingPersistsAcrossRescan()
    {
        QTemporaryDir dir;
        const QString p1 = dir.filePath("one.wav");
        const QString p2 = dir.filePath("two.wav");
        writeWav(p1, 1);
        writeWav(p2, 1);

        MusicLibrary lib;
        QVERIFY(lib.open(dir.filePath("tags.db")));
        QSignalSpy spy(&lib, &MusicLibrary::importFinished);
        lib.importPaths({p1, p2});
        QVERIFY(spy.wait(5000));
        const auto ids = spy.at(0).at(1).value<QVector<int>>();
        QCOMPARE(ids.size(), 2);
        lib.setFavorite(ids[0], true);

        // Single-track edit
        TagEdit e1;
        e1.setTitle = true; e1.title = "New Title";
        e1.setArtist = true; e1.artist = "New Artist";
        e1.setGenre = true; e1.genre = "Electronic";
        e1.setYear = true; e1.year = 2024;
        QString err;
        QVERIFY2(lib.updateTrackTags({ids[0]}, e1, &err), qPrintable(err));

        // Batch edit only album (must preserve each track's own title!)
        TagEdit batch;
        batch.setAlbum = true; batch.album = "Shared Album";
        QVERIFY2(lib.updateTrackTags(ids, batch, &err), qPrintable(err));

        // Rescan and verify tags + track IDs + favorite persisted.
        lib.importPaths({p1, p2});
        QVERIFY(spy.wait(5000));
        const auto tracks = lib.tracksByIds(ids);
        QCOMPARE(tracks[0].title, QStringLiteral("New Title"));
        QCOMPARE(tracks[0].artist, QStringLiteral("New Artist"));
        QCOMPARE(tracks[0].album, QStringLiteral("Shared Album"));
        QCOMPARE(tracks[0].genre, QStringLiteral("Electronic"));
        QCOMPARE(tracks[0].year, 2024);
        QVERIFY(tracks[0].favorite);
        QCOMPARE(tracks[1].album, QStringLiteral("Shared Album"));
        QCOMPARE(tracks[1].title, QStringLiteral("two"));
    }

    void smartPlaylistsCrudAndEvaluation()
    {
        QTemporaryDir dir;
        MusicLibrary lib;
        QVERIFY(lib.open(dir.filePath("smart.db")));

        SmartPlaylist sp;
        sp.name = "Modern Rock";
        sp.matchAll = true;
        sp.rules = {{QStringLiteral("genre"), QStringLiteral("contains"), QStringLiteral("rock")},
                    {QStringLiteral("year"), QStringLiteral("gt"), QStringLiteral("1999")}};
        sp.sortBy = SortField::Year;
        sp.ascending = false;
        sp.limit = 1;

        const int id = lib.createSmartPlaylist(sp);
        QVERIFY(id > 0);
        const auto saved = lib.smartPlaylists();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved[0].name, QStringLiteral("Modern Rock"));
        QCOMPARE(saved[0].rules.size(), 2);

        Track t1, t2, t3;
        t1.id = 1; t1.genre = "Indie Rock"; t1.year = 2010; t1.favorite = false;
        t2.id = 2; t2.genre = "Alt Rock";   t2.year = 2022; t2.favorite = true;
        t3.id = 3; t3.genre = "Classic Rock"; t3.year = 1978; t3.favorite = true;

        const auto matched = MusicLibrary::evaluateSmartPlaylist(saved[0], {t1, t2, t3});
        QCOMPARE(matched.size(), 1); // limited to 1, sorted by year desc
        QCOMPARE(matched[0].id, 2);

        // Update to OR rule matching favorites with unlimited results.
        SmartPlaylist updated = saved[0];
        updated.matchAll = false;
        updated.limit = 0;
        updated.rules = {{QStringLiteral("favorite"), QStringLiteral("is_true"), QString()}};
        QVERIFY(lib.updateSmartPlaylist(updated));
        const auto favMatched = MusicLibrary::evaluateSmartPlaylist(lib.smartPlaylists().first(), {t1, t2, t3});
        QCOMPARE(favMatched.size(), 2);

        lib.deleteSmartPlaylist(id);
        QVERIFY(lib.smartPlaylists().isEmpty());
    }

    void lyricsParserAndSidecarDiscovery()
    {
        const QString lrc =
            "[ar:Test Artist]\n"
            "[ti:Test Song]\n"
            "[00:05.00]Line one\n"
            "[00:10.50][01:02.25]Chorus\n"
            "[00:20.000]Line two\n";
        const LyricsData d = parseLrc(lrc);
        QVERIFY(d.synced);
        QCOMPARE(d.lines.size(), 4);
        QCOMPARE(d.lines[0].timeMs, 5000);
        QCOMPARE(d.lines[1].timeMs, 10500);
        QCOMPARE(d.lines[1].text, QStringLiteral("Chorus"));
        QCOMPARE(d.lines[2].timeMs, 20000);
        QCOMPARE(d.lines[3].timeMs, 62250);
        QCOMPARE(d.lines[3].text, QStringLiteral("Chorus"));

        QCOMPARE(activeLyricLine(d, 2000), -1);
        QCOMPARE(activeLyricLine(d, 5000), 0);
        QCOMPARE(activeLyricLine(d, 15000), 1);
        QCOMPARE(activeLyricLine(d, 65000), 3);

        QTemporaryDir dir;
        const QString wav = dir.filePath("song.wav");
        writeWav(wav, 1);
        QFile f(dir.filePath("song.lrc"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(lrc.toUtf8());
        f.close();

        const LyricsData loaded = loadLyricsForTrack(wav);
        QVERIFY(loaded.synced);
        QCOMPARE(loaded.lines.size(), 4);

        // LRCLIB JSON response parsing (synced preferred over plain) + saveLyricsForTrack
        bool synced = false;
        const QByteArray lrclibObj = R"({"syncedLyrics":"[00:01.00]Hello\n[00:03.00]World","plainLyrics":"Hello\nWorld"})";
        const QString parsed = parseLrclibResponse(lrclibObj, synced);
        QVERIFY(synced);
        QVERIFY(parsed.contains("[00:01.00]Hello"));

        const QString wav2 = dir.filePath("fetched.wav");
        writeWav(wav2, 1);
        QString err;
        const QString savedPath = saveLyricsForTrack(wav2, parsed, synced, &err);
        QVERIFY2(!savedPath.isEmpty(), qPrintable(err));
        QVERIFY(savedPath.endsWith(".lrc"));
        const LyricsData reloaded = loadLyricsForTrack(wav2);
        QVERIFY(reloaded.synced);
        QCOMPARE(reloaded.lines.size(), 2);

        // LRC [offset:...] parsing, applyLrcOffset(), and activeLyricLine() with offset
        const QString shifted = applyLrcOffset(parsed, 500);
        const LyricsData shiftedData = parseLrc(shifted);
        QCOMPARE(shiftedData.offsetMs, 500);
        QCOMPARE(activeLyricLine(shiftedData, 600), 0); // 600 + 500 = 1100 >= 1000

        // LRCLIB multi-match + instrumental parsing
        const QByteArray multi = R"json([
            {"trackName":"Track A","artistName":"Art","duration":180,"instrumental":true},
            {"trackName":"Track A (Live)","artistName":"Art","duration":200,"syncedLyrics":"[00:02.00]Live"}
        ])json";
        const auto matches = parseLrclibMatches(multi);
        QCOMPARE(matches.size(), 2);
        QVERIFY(matches[0].instrumental);
        QVERIFY(!matches[1].syncedLyrics.isEmpty());
    }

    void audioConversionWithFfmpeg()
    {
        if (!ConvertDialog::isFfmpegAvailable()) QSKIP("ffmpeg not installed");
        QTemporaryDir dir;
        const QString src = dir.filePath("in.wav");
        const QString dst = dir.filePath("out.flac");
        writeWav(src, 1);

        QProcess proc;
        proc.start(ConvertDialog::ffmpegPath(), ConvertDialog::buildFfmpegArgs(src, dst, QStringLiteral("FLAC"), QStringLiteral("320k")));
        QVERIFY(proc.waitForFinished(10000));
        QCOMPARE(proc.exitCode(), 0);
        QVERIFY(QFileInfo::exists(dst));
        QVERIFY(QFileInfo(dst).size() > 0);
    }

    void scrobblerRulesPayloadsAndOfflineQueue()
    {
        // Threshold rules: < 30s never scrobbles; >= min(50%, 240s) scrobbles.
        QVERIFY(!Scrobbler::shouldScrobble(25, 25));
        QVERIFY(!Scrobbler::shouldScrobble(100, 49));
        QVERIFY(Scrobbler::shouldScrobble(100, 50));
        QVERIFY(!Scrobbler::shouldScrobble(600, 239));
        QVERIFY(Scrobbler::shouldScrobble(600, 240));

        // ListenBrainz JSON payload
        ScrobbleEntry e{-1, "Artist", "Title", "Album", 200, 1700000000};
        const QJsonObject nowObj = QJsonDocument::fromJson(Scrobbler::formatListenBrainzPayload(e, true)).object();
        QCOMPARE(nowObj.value("listen_type").toString(), QStringLiteral("playing_now"));
        const QJsonObject singleObj = QJsonDocument::fromJson(Scrobbler::formatListenBrainzPayload(e, false)).object();
        QCOMPARE(singleObj.value("listen_type").toString(), QStringLiteral("single"));
        QCOMPARE(singleObj.value("payload").toArray().first().toObject().value("listened_at").toInteger(), 1700000000LL);

        // Last.fm MD5 signature
        const QString sig = Scrobbler::signLastFmParams({{"artist", "A"}, {"method", "track.scrobble"}}, "secret");
        QCOMPARE(sig.size(), 32);

        // Offline SQLite queue
        QTemporaryDir dir;
        Scrobbler s(nullptr);
        QVERIFY(s.openQueue(dir.filePath("scrobble.db")));
        const int id = s.enqueueOffline(e);
        QVERIFY(id > 0);
        const auto pending = s.pendingScrobbles();
        QCOMPARE(pending.size(), 1);
        QCOMPARE(pending[0].title, QStringLiteral("Title"));
        s.removeQueued(id);
        QVERIFY(s.pendingScrobbles().isEmpty());
    }

    void seekSliderWheelAndVolumeGlyphs()
    {
        SeekSlider slider;
        slider.setRange(0, 100);
        slider.setValue(50);
        slider.wheelStep = 5;

        QSignalSpy spy(&slider, &SeekSlider::wheelStepped);
        QWheelEvent up(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0), QPoint(0, 120),
                       Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&slider, &up);
        QCOMPARE(slider.value(), 55);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 55);

        slider.setValue(2);
        QWheelEvent down(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0), QPoint(0, -120),
                         Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&slider, &down);
        QCOMPARE(slider.value(), 0);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 0);

        // Disabled when wheelStep == 0
        slider.wheelStep = 0;
        slider.setValue(50);
        QApplication::sendEvent(&slider, &up);
        QCOMPARE(spy.count(), 0);

        // Volume / VolumeMuted / Refresh vector icons render non-null pixmaps
        QVERIFY(!Theme::icon(Theme::Glyph::Volume, QStringLiteral("#ffffff")).pixmap(16, 16).isNull());
        QVERIFY(!Theme::icon(Theme::Glyph::VolumeMuted, QStringLiteral("#888888")).pixmap(16, 16).isNull());
        QVERIFY(!Theme::icon(Theme::Glyph::Refresh, QStringLiteral("#ffffff")).pixmap(16, 16).isNull());
    }

    void videoContainersNotAutoLoadedFromFolders()
    {
        QTemporaryDir dir;
        const QString song = dir.filePath("song.wav");
        const QString video = dir.filePath("clip.mp4");
        writeWav(song, 1);
        writeWav(video, 1); // container extension check is suffix-based

        QVERIFY(!MusicLibrary::isVideoContainer(song));
        QVERIFY(MusicLibrary::isVideoContainer(video));

        MusicLibrary lib;
        QVERIFY(lib.open(dir.filePath("video_test.db")));

        // Directory scan must NOT auto-load .mp4 video containers
        QSignalSpy done(&lib, &MusicLibrary::importFinished);
        lib.importPaths({dir.path()});
        QVERIFY(done.wait(5000));
        QCOMPARE(lib.tracks().size(), 1);
        QCOMPARE(lib.tracks().first().path, song);

        // Explicit file import DOES accept .mp4 and supports favoriting
        done.clear();
        lib.importPaths({video});
        QVERIFY(done.wait(5000));
        const QVector<int> ids = done.takeFirst().at(1).value<QVector<int>>();
        QCOMPARE(ids.size(), 1);
        lib.setFavorite(ids.first(), true);
        const auto fetched = lib.tracksByIds(ids);
        QCOMPARE(fetched.size(), 1);
        QVERIFY(fetched.first().favorite);
    }
};

QTEST_MAIN(CoreTest)
#include "test_core.moc"
