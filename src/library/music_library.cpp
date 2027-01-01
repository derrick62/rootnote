#include "library/music_library.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <memory>
#include <taglib/attachedpictureframe.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4file.h>
#include <taglib/mpegfile.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>

namespace Rootnote {
namespace {

const QStringList audioExtensions = {QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"),
                                     QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac"),
                                     QStringLiteral("opus"), QStringLiteral("m4b"), QStringLiteral("aiff")};

// Video containers play as sound only when explicitly opened by the user;
// they are never auto-loaded when scanning music folders.
const QStringList videoExtensions = {QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mkv"),
                                     QStringLiteral("webm"), QStringLiteral("mov"), QStringLiteral("avi")};

const QString columns = QStringLiteral(
    "id, path, title, artist, album, genre, duration_seconds, favorite, album_artist, track_no, year, "
    "rg_track_gain, rg_track_peak, rg_album_gain, rg_album_peak, added_at");

struct ScanResult {
    QVector<int> ids;
    int added = 0;
    bool unsettled = false;
    QString error;
};

Track readRow(const QSqlQuery &q)
{
    Track t;
    t.id = q.value(0).toInt();
    t.path = q.value(1).toString();
    t.title = q.value(2).toString();
    t.artist = q.value(3).toString();
    t.album = q.value(4).toString();
    t.genre = q.value(5).toString();
    t.durationSeconds = q.value(6).toInt();
    t.favorite = q.value(7).toBool();
    t.albumArtist = q.value(8).toString();
    t.trackNo = q.value(9).toInt();
    t.year = q.value(10).toInt();
    if (!q.value(11).isNull()) {
        t.hasTrackGain = true;
        t.trackGainDb = q.value(11).toDouble();
    }
    if (!q.value(12).isNull()) t.trackPeak = q.value(12).toDouble();
    if (!q.value(13).isNull()) {
        t.hasAlbumGain = true;
        t.albumGainDb = q.value(13).toDouble();
    }
    if (!q.value(14).isNull()) t.albumPeak = q.value(14).toDouble();
    t.addedAt = q.value(15).toLongLong();
    return t;
}

QString text(const TagLib::String &value) { return QString::fromStdString(value.to8Bit(true)).trimmed(); }

struct TagLibPath {
#ifdef Q_OS_WIN
    std::wstring w;
    explicit TagLibPath(const QString &p) : w(QDir::toNativeSeparators(p).toStdWString()) {}
    operator TagLib::FileName() const { return TagLib::FileName(w.c_str()); }
#else
    QByteArray b;
    explicit TagLibPath(const QString &p) : b(QFile::encodeName(p)) {}
    operator TagLib::FileName() const { return b.constData(); }
#endif
};

bool parseGainDb(const QString &raw, double &out)
{
    QString s = raw.trimmed();
    if (s.endsWith(QStringLiteral("dB"), Qt::CaseInsensitive)) s.chop(2);
    bool ok = false;
    const double v = s.trimmed().toDouble(&ok);
    if (ok && v >= -60.0 && v <= 60.0) {
        out = v;
        return true;
    }
    return false;
}

bool parsePeak(const QString &raw, double &out)
{
    bool ok = false;
    const double v = raw.trimmed().toDouble(&ok);
    if (ok && v > 0.0 && v <= 16.0) {
        out = v;
        return true;
    }
    return false;
}

// Upsert keyed on path, so a rescan never changes a track's id.
int storeTrack(QSqlDatabase &db, const QString &path, ScanResult &result)
{
    const QFileInfo info(path);
    const qint64 modified = info.lastModified().toSecsSinceEpoch();
    QSqlQuery find(db);
    find.prepare(QStringLiteral("SELECT id, mtime FROM tracks WHERE path = ?"));
    find.addBindValue(path);
    const bool existed = find.exec() && find.next();
    const int oldId = existed ? find.value(0).toInt() : -1;
    if (existed && find.value(1).toLongLong() == modified) return oldId; // unchanged
    find.finish();
    const TagLibPath tlPath(path);
    TagLib::FileRef file(tlPath);
    const TagLib::Tag *tag = file.isNull() ? nullptr : file.tag();
    QString title = tag ? text(tag->title()) : QString();
    QString artist = tag ? text(tag->artist()) : QString();
    QString album = tag ? text(tag->album()) : QString();
    const QString genre = tag ? text(tag->genre()) : QString();
    if (title.isEmpty()) title = info.completeBaseName();
    if (artist.isEmpty()) artist = QStringLiteral("Unknown artist");
    if (album.isEmpty()) album = QStringLiteral("Unknown album");
    const int seconds = !file.isNull() && file.audioProperties() ? file.audioProperties()->lengthInSeconds() : 0;

    QString albumArtist;
    int trackNo = tag ? int(tag->track()) : 0;
    QVariant rgTrackGain, rgTrackPeak, rgAlbumGain, rgAlbumPeak;
    if (!file.isNull() && file.file()) {
        TagLib::PropertyMap props = file.file()->properties();
        albumArtist = text(props["ALBUMARTIST"].toString());
        trackNo += 1000 * text(props["DISCNUMBER"].toString()).section('/', 0, 0).toInt();
        double v = 0.0;
        if (props.contains("REPLAYGAIN_TRACK_GAIN") && parseGainDb(text(props["REPLAYGAIN_TRACK_GAIN"].toString()), v))
            rgTrackGain = v;
        else if (props.contains("R128_TRACK_GAIN")) {
            bool ok = false;
            const int q78 = text(props["R128_TRACK_GAIN"].toString()).toInt(&ok);
            if (ok) rgTrackGain = (q78 / 256.0) + 5.0; // RFC 7845 (-23 LUFS -> -18 LUFS ReplayGain)
        }
        if (props.contains("REPLAYGAIN_TRACK_PEAK") && parsePeak(text(props["REPLAYGAIN_TRACK_PEAK"].toString()), v))
            rgTrackPeak = v;
        if (props.contains("REPLAYGAIN_ALBUM_GAIN") && parseGainDb(text(props["REPLAYGAIN_ALBUM_GAIN"].toString()), v))
            rgAlbumGain = v;
        else if (props.contains("R128_ALBUM_GAIN")) {
            bool ok = false;
            const int q78 = text(props["R128_ALBUM_GAIN"].toString()).toInt(&ok);
            if (ok) rgAlbumGain = (q78 / 256.0) + 5.0;
        }
        if (props.contains("REPLAYGAIN_ALBUM_PEAK") && parsePeak(text(props["REPLAYGAIN_ALBUM_PEAK"].toString()), v))
            rgAlbumPeak = v;
    }

    const bool fresh = qAbs(QDateTime::currentSecsSinceEpoch() - modified) < 3;
    if (fresh) result.unsettled = true;
    int moved = -1;
    if (!existed && seconds > 0) {
        QSqlQuery same(db);
        same.prepare(QStringLiteral("SELECT id, path FROM tracks WHERE title = ? AND artist = ? AND album = ? AND duration_seconds = ?"));
        for (const QVariant &v : {QVariant(title), QVariant(artist), QVariant(album), QVariant(seconds)}) same.addBindValue(v);
        int matches = 0;
        if (same.exec())
            while (same.next())
                if (!QFile::exists(same.value(1).toString())) { moved = same.value(0).toInt(); ++matches; }
        same.finish();
        if (matches != 1) moved = -1; // never guess between two
        if (moved >= 0) {
            QSqlQuery relink(db);
            relink.prepare(QStringLiteral("UPDATE tracks SET path = ? WHERE id = ?"));
            relink.addBindValue(path);
            relink.addBindValue(moved);
            if (!relink.exec()) moved = -1;
        }
    }
    QSqlQuery upsert(db);
    upsert.prepare(QStringLiteral(
        "INSERT INTO tracks(path, title, artist, album, genre, duration_seconds, album_artist, track_no, mtime, year, "
        "rg_track_gain, rg_track_peak, rg_album_gain, rg_album_peak, added_at) "
        "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, strftime('%s','now')) "
        "ON CONFLICT(path) DO UPDATE SET title=excluded.title, artist=excluded.artist, "
        "album=excluded.album, genre=excluded.genre, duration_seconds=excluded.duration_seconds, "
        "album_artist=excluded.album_artist, track_no=excluded.track_no, mtime=excluded.mtime, year=excluded.year, "
        "rg_track_gain=excluded.rg_track_gain, rg_track_peak=excluded.rg_track_peak, "
        "rg_album_gain=excluded.rg_album_gain, rg_album_peak=excluded.rg_album_peak"));
    for (const QVariant &v : {QVariant(path), QVariant(title), QVariant(artist), QVariant(album), QVariant(genre),
                              QVariant(seconds), QVariant(albumArtist), QVariant(trackNo),
                              QVariant(fresh ? qint64(0) : modified), QVariant(tag ? int(tag->year()) : 0),
                              rgTrackGain, rgTrackPeak, rgAlbumGain, rgAlbumPeak})
        upsert.addBindValue(v);
    if (!upsert.exec()) {
        result.error = upsert.lastError().text();
        return -1;
    }
    if (existed) return oldId;
    if (moved >= 0) return moved;
    ++result.added;
    return upsert.lastInsertId().toInt();
}

QStringList expand(const QStringList &paths)
{
    QStringList files;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            QStringList found;
            QDirIterator it(info.absoluteFilePath(), QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString file = it.next();
                if (audioExtensions.contains(it.fileInfo().suffix().toLower())) found << file;
            }
            found.sort(Qt::CaseInsensitive);
            files << found;
        } else if (info.isFile()) {
            const QString ext = info.suffix().toLower();
            if (audioExtensions.contains(ext) || videoExtensions.contains(ext))
                files << info.absoluteFilePath();
        }
    }
    return files;
}

void scan(const QString &databasePath, const QStringList &paths, ScanResult &result,
          const std::function<void(int, int)> &progress)
{
    const QString name = QUuid::createUuid().toString();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(databasePath);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
        if (!db.open()) {
            result.error = db.lastError().text();
        } else {
            const QStringList files = expand(paths);
            // Small batches keep the interface's own writes from waiting long.
            for (int start = 0; start < files.size(); start += 100) {
                if (QThread::currentThread()->isInterruptionRequested()) break;
                progress(start, int(files.size()));
                db.transaction();
                for (int i = start; i < qMin(start + 100, int(files.size())); ++i) {
                    const int id = storeTrack(db, files.at(i), result);
                    if (id >= 0) result.ids << id;
                }
                if (!db.commit()) result.error = db.lastError().text();
            }
        }
    }
    QSqlDatabase::removeDatabase(name);
}

} // namespace

QImage coverFor(const QString &path)
{
    QImage image;
    const QDir dir = QFileInfo(path).absoluteDir();
    for (const char *name : {"cover.jpg", "cover.png", "folder.jpg", "folder.png", "front.jpg"})
        if (image.load(dir.filePath(QString::fromLatin1(name)))) return image;

    auto decode = [&image](const TagLib::ByteVector &data) {
        image.loadFromData(reinterpret_cast<const uchar *>(data.data()), int(data.size()));
    };
    const TagLibPath tlPath(path);
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("mp3")) {
        TagLib::MPEG::File mp3(tlPath);
        if (mp3.hasID3v2Tag()) {
            const auto frames = mp3.ID3v2Tag()->frameList("APIC");
            if (!frames.isEmpty())
                if (auto *picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frames.front()))
                    decode(picture->picture());
        }
    } else if (suffix == QStringLiteral("flac")) {
        TagLib::FLAC::File flac(tlPath);
        const auto pictures = flac.pictureList();
        if (!pictures.isEmpty()) decode(pictures.front()->data());
    } else if (suffix == QStringLiteral("m4a") || suffix == QStringLiteral("m4b") || suffix == QStringLiteral("mp4") || suffix == QStringLiteral("m4v")) {
        TagLib::MP4::File mp4(tlPath);
        if (mp4.tag() && mp4.tag()->contains("covr")) {
            const auto covers = mp4.tag()->item("covr").toCoverArtList();
            if (!covers.isEmpty()) decode(covers.front().data());
        }
    }
    return image;
}

MusicLibrary::MusicLibrary(QObject *parent)
    : QObject(parent), connection_(QUuid::createUuid().toString())
{
}

MusicLibrary::~MusicLibrary()
{
    jobs_.clear();
    if (worker_) {
        worker_->requestInterruption();
        worker_->wait();
        delete worker_;
    }
    QSqlDatabase::database(connection_, false).close();
    QSqlDatabase::removeDatabase(connection_);
}

bool MusicLibrary::open(const QString &databasePath)
{
    databasePath_ = databasePath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/rootnote.db")
        : databasePath;
    QDir().mkpath(QFileInfo(databasePath_).absolutePath());

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_);
    db.setDatabaseName(databasePath_);
    db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!db.open()) {
        emit errorOccurred(db.lastError().text());
        return false;
    }

    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    const QStringList schema = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS tracks (id INTEGER PRIMARY KEY, path TEXT UNIQUE NOT NULL, "
                       "title TEXT, artist TEXT, album TEXT, genre TEXT, duration_seconds INTEGER DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS playlists (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS playlist_items (playlist_id INTEGER NOT NULL, "
                       "position INTEGER NOT NULL, track_id INTEGER NOT NULL, PRIMARY KEY (playlist_id, position))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS smart_playlists (id INTEGER PRIMARY KEY, name TEXT NOT NULL, "
                       "rules_json TEXT NOT NULL)")};
    for (const QString &sql : schema) {
        if (!q.exec(sql)) {
            emit errorOccurred(q.lastError().text());
            return false;
        }
    }

    // Upgrade databases created by the earlier version.
    const QSqlRecord record = db.record(QStringLiteral("tracks"));
    if (!record.contains(QStringLiteral("favorite")))
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN favorite INTEGER NOT NULL DEFAULT 0"));
    if (!record.contains(QStringLiteral("added_at")))
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN added_at INTEGER NOT NULL DEFAULT 0"));

    if (!record.contains(QStringLiteral("album_artist")))
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN album_artist TEXT NOT NULL DEFAULT ''"));
    if (!record.contains(QStringLiteral("track_no")))
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN track_no INTEGER NOT NULL DEFAULT 0"));

    if (!record.contains(QStringLiteral("mtime")))
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN mtime INTEGER NOT NULL DEFAULT 0"));

    if (!record.contains(QStringLiteral("year"))) {
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN year INTEGER NOT NULL DEFAULT 0"));
        q.exec(QStringLiteral("UPDATE tracks SET mtime = 0")); // read every file once more
    }
    if (!record.contains(QStringLiteral("rg_track_gain"))) {
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN rg_track_gain REAL"));
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN rg_track_peak REAL"));
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN rg_album_gain REAL"));
        q.exec(QStringLiteral("ALTER TABLE tracks ADD COLUMN rg_album_peak REAL"));
        q.exec(QStringLiteral("UPDATE tracks SET mtime = 0")); // read ReplayGain tags once
    }

    if (playlists().isEmpty()) createPlaylist(QStringLiteral("Main"));
    return true;
}

int MusicLibrary::importPaths(const QStringList &paths, bool background)
{
    const int id = nextJobId_++;
    // What the person asked for goes ahead of, and interrupts, a background scan.
    int at = jobs_.size();
    while (!background && at > 0 && jobs_.at(at - 1).background) --at;
    jobs_.insert(at, {id, paths, background});
    if (!background && worker_ && runningBackground_) {
        requeue_ = true;
        worker_->requestInterruption();
    }
    startNextJob();
    return id;
}

void MusicLibrary::startNextJob()
{
    if (worker_ || jobs_.isEmpty()) return;
    const Job job = jobs_.takeFirst();
    runningBackground_ = job.background;
    auto result = std::make_shared<ScanResult>();
    const QString path = databasePath_;
    worker_ = QThread::create([this, path, job, result] {
        scan(path, job.paths, *result, [this](int done, int total) {
            QMetaObject::invokeMethod(this, [this, done, total] { emit scanProgress(done, total); }, Qt::QueuedConnection);
        });
    });
    connect(worker_, &QThread::finished, this, [this, job, result] {
        worker_->deleteLater();
        worker_ = nullptr;
        if (requeue_) {
            requeue_ = false;
            jobs_.push_back(job);
            startNextJob();
            return;
        }
        if (!result->error.isEmpty()) emit errorOccurred(result->error);
        if (result->unsettled) emit unsettled();
        emit importFinished(job.id, result->ids, result->added);
        startNextJob();
    });
    worker_->start();
}

QVector<Track> MusicLibrary::tracks() const
{
    QVector<Track> out;
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.exec(QStringLiteral("SELECT %1 FROM tracks ORDER BY artist COLLATE NOCASE, album COLLATE NOCASE, track_no, path").arg(columns));
    while (q.next()) out << readRow(q);
    return out;
}

QVector<Track> MusicLibrary::recentTracks(int limit) const
{
    QVector<Track> out;
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.exec(QStringLiteral("SELECT %1 FROM tracks ORDER BY added_at DESC, id DESC LIMIT %2").arg(columns).arg(limit));
    while (q.next()) out << readRow(q);
    return out;
}

QVector<Track> MusicLibrary::tracksByIds(const QVector<int> &ids) const
{
    QStringList wanted;
    for (int id : ids) wanted << QString::number(id);
    QHash<int, Track> byId;
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.exec(QStringLiteral("SELECT %1 FROM tracks WHERE id IN (%2)").arg(columns, wanted.join(QLatin1Char(','))));
    while (q.next()) {
        const Track t = readRow(q);
        byId.insert(t.id, t);
    }
    QVector<Track> out;
    for (int id : ids)
        if (byId.contains(id)) out << byId.value(id);
    return out;
}

void MusicLibrary::setFavorite(int trackId, bool favorite)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.prepare(QStringLiteral("UPDATE tracks SET favorite = ? WHERE id = ?"));
    q.addBindValue(favorite ? 1 : 0);
    q.addBindValue(trackId);
    if (!q.exec()) emit errorOccurred(q.lastError().text());
}

QVector<Playlist> MusicLibrary::playlists() const
{
    QVector<Playlist> out;
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.exec(QStringLiteral("SELECT id, name FROM playlists ORDER BY id"));
    while (q.next()) out.push_back({q.value(0).toInt(), q.value(1).toString()});
    return out;
}

int MusicLibrary::createPlaylist(const QString &name)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.prepare(QStringLiteral("INSERT INTO playlists(name) VALUES(?)"));
    QStringList taken{QStringLiteral("Now playing")};
    for (const Playlist &p : playlists()) taken << p.name;
    QString unique = name;
    for (int n = 2; taken.contains(unique, Qt::CaseInsensitive); ++n)
        unique = QStringLiteral("%1 (%2)").arg(name).arg(n);
    q.addBindValue(unique);
    if (!q.exec()) {
        emit errorOccurred(q.lastError().text());
        return -1;
    }
    return q.lastInsertId().toInt();
}

void MusicLibrary::renamePlaylist(int id, const QString &name)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    QStringList taken{QStringLiteral("Now playing")};
    for (const Playlist &p : playlists())
        if (p.id != id) taken << p.name;
    QString unique = name;
    for (int n = 2; taken.contains(unique, Qt::CaseInsensitive); ++n)
        unique = QStringLiteral("%1 (%2)").arg(name).arg(n);
    q.prepare(QStringLiteral("UPDATE playlists SET name = ? WHERE id = ?"));
    q.addBindValue(unique);
    q.addBindValue(id);
    if (!q.exec()) emit errorOccurred(q.lastError().text());
}

void MusicLibrary::deletePlaylist(int id)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    for (const QString &sql : {QStringLiteral("DELETE FROM playlist_items WHERE playlist_id = ?"),
                               QStringLiteral("DELETE FROM playlists WHERE id = ?")}) {
        q.prepare(sql);
        q.addBindValue(id);
        if (!q.exec()) emit errorOccurred(q.lastError().text());
    }
}

QVector<int> MusicLibrary::playlistTrackIds(int playlistId) const
{
    QVector<int> ids;
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.prepare(QStringLiteral("SELECT track_id FROM playlist_items WHERE playlist_id = ? ORDER BY position"));
    q.addBindValue(playlistId);
    q.exec();
    while (q.next()) ids << q.value(0).toInt();
    return ids;
}

bool MusicLibrary::setPlaylistTracks(int playlistId, const QVector<int> &trackIds)
{
    QSqlDatabase db = QSqlDatabase::database(connection_);
    db.transaction();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("DELETE FROM playlist_items WHERE playlist_id = ?"));
    q.addBindValue(playlistId);
    bool ok = q.exec();
    q.prepare(QStringLiteral("INSERT INTO playlist_items(playlist_id, position, track_id) VALUES(?, ?, ?)"));
    for (int i = 0; ok && i < trackIds.size(); ++i) {
        q.bindValue(0, playlistId);
        q.bindValue(1, i);
        q.bindValue(2, trackIds.at(i));
        ok = q.exec();
    }
    if (ok && db.commit()) return true;
    emit errorOccurred(db.lastError().text());
    db.rollback();
    return false;
}

// --- Library Sorting ---

void sortTracks(QVector<Track> &tracks, SortField field, bool ascending)
{
    if (field == SortField::Default) return;
    // The bare "C" locale cannot order numbers naturally.
    QCollator collator(QLocale::system().language() == QLocale::C
                           ? QLocale(QLocale::English, QLocale::UnitedStates) : QLocale());
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    auto cmpText = [&](const QString &a, const QString &b) {
        const bool ae = a.trimmed().isEmpty(), be = b.trimmed().isEmpty();
        if (ae != be) return !ae; // missing strings always sort to the bottom
        const int c = collator.compare(a, b);
        return ascending ? (c < 0) : (c > 0);
    };

    std::stable_sort(tracks.begin(), tracks.end(), [&](const Track &a, const Track &b) {
        switch (field) {
        case SortField::Title:
            return cmpText(a.title, b.title);
        case SortField::Artist: {
            const int c = collator.compare(a.artist, b.artist);
            if (c != 0) return cmpText(a.artist, b.artist);
            return collator.compare(a.title, b.title) < 0;
        }
        case SortField::Album: {
            const int c = collator.compare(a.album, b.album);
            if (c != 0) return cmpText(a.album, b.album);
            return a.trackNo != b.trackNo ? a.trackNo < b.trackNo : collator.compare(a.title, b.title) < 0;
        }
        case SortField::Year: {
            const bool az = a.year <= 0, bz = b.year <= 0;
            if (az != bz) return !az; // missing years always sort to the bottom
            if (a.year != b.year) return ascending ? (a.year < b.year) : (a.year > b.year);
            return collator.compare(a.title, b.title) < 0;
        }
        case SortField::Duration:
            if (a.durationSeconds != b.durationSeconds)
                return ascending ? (a.durationSeconds < b.durationSeconds) : (a.durationSeconds > b.durationSeconds);
            return collator.compare(a.title, b.title) < 0;
        case SortField::RecentlyAdded:
            if (a.addedAt != b.addedAt) return ascending ? (a.addedAt < b.addedAt) : (a.addedAt > b.addedAt);
            return ascending ? (a.id < b.id) : (a.id > b.id);
        case SortField::Default:
            return false;
        }
        return false;
    });
}

// --- M3U / M3U8 Import & Export ---

bool MusicLibrary::exportM3u8(const QString &filePath, const QVector<Track> &tracks, QString *error)
{
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (error) *error = f.errorString();
        return false;
    }
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out << "#EXTM3U\n";
    for (const Track &t : tracks) {
        out << "#EXTINF:" << t.durationSeconds << "," << t.artist << " - " << t.title << "\n";
        out << t.path << "\n";
    }
    return true;
}

M3uImportResult MusicLibrary::parseM3u(const QString &filePath)
{
    M3uImportResult res;
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.error = f.errorString();
        return res;
    }
    const QDir baseDir = QFileInfo(filePath).absoluteDir();
    QTextStream in(&f);
    in.setEncoding(QStringConverter::Utf8);
    bool firstLine = true;
    while (!in.atEnd()) {
        QString line = in.readLine();
        if (firstLine && line.startsWith(QChar(0xFEFF))) line.remove(0, 1); // UTF-8 BOM
        firstLine = false;
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;

        QString resolved;
        if (line.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
            resolved = QUrl(line).toLocalFile();
        } else {
            const QFileInfo fi(line);
            resolved = fi.isAbsolute() ? fi.absoluteFilePath() : baseDir.absoluteFilePath(line);
        }
        resolved = QDir::cleanPath(resolved);
        if (QFileInfo::exists(resolved)) res.existingPaths << resolved;
        else ++res.missingCount;
    }
    return res;
}

// --- Tag & Metadata Editing ---

bool MusicLibrary::updateTrackTags(const QVector<int> &trackIds, const TagEdit &edit, QString *error)
{
    if (trackIds.isEmpty()) return true;
    const QVector<Track> targets = tracksByIds(trackIds);
    QSqlDatabase db = QSqlDatabase::database(connection_);

    for (const Track &t : targets) {
        const TagLibPath tlPath(t.path);
        const QString suffix = QFileInfo(t.path).suffix().toLower();
        TagLib::FileRef ref(tlPath);
        if (ref.isNull() || !ref.tag() || !ref.file()) {
            if (error) *error = tr("Cannot open %1 for tag editing").arg(QFileInfo(t.path).fileName());
            return false;
        }
        TagLib::Tag *tag = ref.tag();
        if (edit.setTitle) tag->setTitle(TagLib::String(edit.title.toUtf8().constData(), TagLib::String::UTF8));
        if (edit.setArtist) tag->setArtist(TagLib::String(edit.artist.toUtf8().constData(), TagLib::String::UTF8));
        if (edit.setAlbum) tag->setAlbum(TagLib::String(edit.album.toUtf8().constData(), TagLib::String::UTF8));
        if (edit.setGenre) tag->setGenre(TagLib::String(edit.genre.toUtf8().constData(), TagLib::String::UTF8));
        if (edit.setYear) tag->setYear(static_cast<unsigned int>(qMax(0, edit.year)));
        if (edit.setTrackNo) tag->setTrack(static_cast<unsigned int>(qMax(0, edit.trackNo % 1000)));

        if (edit.setAlbumArtist) {
            TagLib::PropertyMap props = ref.file()->properties();
            if (edit.albumArtist.trimmed().isEmpty()) props.erase("ALBUMARTIST");
            else props.replace("ALBUMARTIST", TagLib::StringList(TagLib::String(edit.albumArtist.toUtf8().constData(), TagLib::String::UTF8)));
            ref.file()->setProperties(props);
        }

        if (!ref.save()) {
            if (error) *error = tr("Failed to save tags to %1 (file may be read-only)").arg(QFileInfo(t.path).fileName());
            return false;
        }

        // Cover art update (separate format-specific pass so TagLib::FileRef doesn't conflict).
        if (edit.setCover || edit.removeCover) {
            const TagLib::ByteVector bytes(edit.coverData.constData(), static_cast<unsigned int>(edit.coverData.size()));
            const QString mime = edit.coverMime.isEmpty() ? QStringLiteral("image/jpeg") : edit.coverMime;
            if (suffix == QStringLiteral("mp3")) {
                TagLib::MPEG::File mp3(tlPath);
                if (auto *id3 = mp3.ID3v2Tag(true)) {
                    id3->removeFrames("APIC");
                    if (edit.setCover && !edit.coverData.isEmpty()) {
                        auto *frame = new TagLib::ID3v2::AttachedPictureFrame;
                        frame->setMimeType(TagLib::String(mime.toUtf8().constData(), TagLib::String::UTF8));
                        frame->setType(TagLib::ID3v2::AttachedPictureFrame::FrontCover);
                        frame->setPicture(bytes);
                        id3->addFrame(frame);
                    }
                    mp3.save();
                }
            } else if (suffix == QStringLiteral("flac")) {
                TagLib::FLAC::File flac(tlPath);
                flac.removePictures();
                if (edit.setCover && !edit.coverData.isEmpty()) {
                    auto *pic = new TagLib::FLAC::Picture;
                    pic->setType(TagLib::FLAC::Picture::FrontCover);
                    pic->setMimeType(TagLib::String(mime.toUtf8().constData(), TagLib::String::UTF8));
                    pic->setData(bytes);
                    flac.addPicture(pic);
                }
                flac.save();
            } else if (suffix == QStringLiteral("m4a") || suffix == QStringLiteral("m4b") || suffix == QStringLiteral("mp4")) {
                TagLib::MP4::File mp4(tlPath);
                if (mp4.tag()) {
                    if (edit.removeCover || edit.coverData.isEmpty()) {
                        mp4.tag()->removeItem("covr");
                    } else if (edit.setCover) {
                        const auto fmt = mime.contains(QStringLiteral("png"), Qt::CaseInsensitive)
                                             ? TagLib::MP4::CoverArt::PNG
                                             : TagLib::MP4::CoverArt::JPEG;
                        TagLib::MP4::CoverArtList list;
                        list.append(TagLib::MP4::CoverArt(fmt, bytes));
                        mp4.tag()->setItem("covr", list);
                    }
                    mp4.save();
                }
            }
        }

        // Update SQLite immediately so UI/views/MPRIS reflect changes without losing IDs or favorites.
        const qint64 mtime = QFileInfo(t.path).lastModified().toSecsSinceEpoch();
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "UPDATE tracks SET title=?, artist=?, album=?, album_artist=?, genre=?, year=?, track_no=?, mtime=? WHERE id=?"));
        q.addBindValue(edit.setTitle ? edit.title : t.title);
        q.addBindValue(edit.setArtist ? edit.artist : t.artist);
        q.addBindValue(edit.setAlbum ? edit.album : t.album);
        q.addBindValue(edit.setAlbumArtist ? edit.albumArtist : t.albumArtist);
        q.addBindValue(edit.setGenre ? edit.genre : t.genre);
        q.addBindValue(edit.setYear ? edit.year : t.year);
        q.addBindValue(edit.setTrackNo ? edit.trackNo : t.trackNo);
        q.addBindValue(mtime);
        q.addBindValue(t.id);
        if (!q.exec()) {
            if (error) *error = q.lastError().text();
            return false;
        }
    }
    return true;
}

// --- Smart Playlists ---

namespace {

QString serializeSmartRules(const SmartPlaylist &sp)
{
    QJsonArray arr;
    for (const SmartRule &r : sp.rules) {
        arr.append(QJsonObject{{QStringLiteral("field"), r.field},
                               {QStringLiteral("op"), r.op},
                               {QStringLiteral("value"), r.value}});
    }
    const QJsonObject root{{QStringLiteral("matchAll"), sp.matchAll},
                           {QStringLiteral("sortBy"), int(sp.sortBy)},
                           {QStringLiteral("ascending"), sp.ascending},
                           {QStringLiteral("limit"), sp.limit},
                           {QStringLiteral("rules"), arr}};
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

void deserializeSmartRules(const QString &json, SmartPlaylist &sp)
{
    const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
    sp.matchAll = root.value(QStringLiteral("matchAll")).toBool(true);
    sp.sortBy = static_cast<SortField>(qBound(0, root.value(QStringLiteral("sortBy")).toInt(0), int(SortField::RecentlyAdded)));
    sp.ascending = root.value(QStringLiteral("ascending")).toBool(true);
    sp.limit = qMax(0, root.value(QStringLiteral("limit")).toInt(0));
    sp.rules.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject o = v.toObject();
        sp.rules << SmartRule{o.value(QStringLiteral("field")).toString(),
                              o.value(QStringLiteral("op")).toString(),
                              o.value(QStringLiteral("value")).toString()};
    }
}

bool matchRule(const Track &t, const SmartRule &r, qint64 nowSecs)
{
    auto matchStr = [&](const QString &hay) {
        if (r.op == QLatin1String("equals")) return hay.compare(r.value, Qt::CaseInsensitive) == 0;
        if (r.op == QLatin1String("starts_with")) return hay.startsWith(r.value, Qt::CaseInsensitive);
        return hay.contains(r.value, Qt::CaseInsensitive);
    };
    auto matchNum = [&](qint64 num) {
        bool ok = false;
        const qint64 target = r.value.toLongLong(&ok);
        if (!ok) return false;
        if (r.op == QLatin1String("gt")) return num > target;
        if (r.op == QLatin1String("lt")) return num < target;
        return num == target;
    };

    if (r.field == QLatin1String("title")) return matchStr(t.title);
    if (r.field == QLatin1String("artist")) return matchStr(t.artist);
    if (r.field == QLatin1String("album")) return matchStr(t.album);
    if (r.field == QLatin1String("genre")) return matchStr(t.genre);
    if (r.field == QLatin1String("year")) return t.year > 0 && matchNum(t.year);
    if (r.field == QLatin1String("duration")) return matchNum(t.durationSeconds);
    if (r.field == QLatin1String("favorite"))
        return r.op == QLatin1String("is_false") ? !t.favorite : t.favorite;
    if (r.field == QLatin1String("added_days")) {
        if (t.addedAt <= 0) return false;
        const qint64 ageDays = qMax<qint64>(0, (nowSecs - t.addedAt) / 86400);
        return matchNum(ageDays);
    }
    return true;
}

} // namespace

QVector<SmartPlaylist> MusicLibrary::smartPlaylists() const
{
    QVector<SmartPlaylist> out;
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.exec(QStringLiteral("SELECT id, name, rules_json FROM smart_playlists ORDER BY id"));
    while (q.next()) {
        SmartPlaylist sp;
        sp.id = q.value(0).toInt();
        sp.name = q.value(1).toString();
        deserializeSmartRules(q.value(2).toString(), sp);
        out << sp;
    }
    return out;
}

int MusicLibrary::createSmartPlaylist(const SmartPlaylist &sp)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.prepare(QStringLiteral("INSERT INTO smart_playlists(name, rules_json) VALUES(?, ?)"));
    q.addBindValue(sp.name.trimmed().isEmpty() ? tr("Smart playlist") : sp.name.trimmed());
    q.addBindValue(serializeSmartRules(sp));
    if (!q.exec()) {
        emit errorOccurred(q.lastError().text());
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool MusicLibrary::updateSmartPlaylist(const SmartPlaylist &sp)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.prepare(QStringLiteral("UPDATE smart_playlists SET name=?, rules_json=? WHERE id=?"));
    q.addBindValue(sp.name.trimmed().isEmpty() ? tr("Smart playlist") : sp.name.trimmed());
    q.addBindValue(serializeSmartRules(sp));
    q.addBindValue(sp.id);
    if (!q.exec()) {
        emit errorOccurred(q.lastError().text());
        return false;
    }
    return true;
}

void MusicLibrary::deleteSmartPlaylist(int id)
{
    QSqlQuery q(QSqlDatabase::database(connection_));
    q.prepare(QStringLiteral("DELETE FROM smart_playlists WHERE id=?"));
    q.addBindValue(id);
    if (!q.exec()) emit errorOccurred(q.lastError().text());
}

bool MusicLibrary::isVideoContainer(const QString &path)
{
    return videoExtensions.contains(QFileInfo(path).suffix().toLower());
}

QVector<Track> MusicLibrary::evaluateSmartPlaylist(const SmartPlaylist &sp, const QVector<Track> &allTracks)
{
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    QVector<Track> out;
    for (const Track &t : allTracks) {
        if (sp.rules.isEmpty()) {
            out << t;
            continue;
        }
        bool matched = sp.matchAll;
        for (const SmartRule &r : sp.rules) {
            const bool m = matchRule(t, r, nowSecs);
            if (sp.matchAll && !m) { matched = false; break; }
            if (!sp.matchAll && m) { matched = true; break; }
        }
        if (matched) out << t;
    }
    if (sp.sortBy != SortField::Default) sortTracks(out, sp.sortBy, sp.ascending);
    if (sp.limit > 0 && out.size() > sp.limit) out.resize(sp.limit);
    return out;
}

} // namespace Rootnote
