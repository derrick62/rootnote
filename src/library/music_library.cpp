#include "library/music_library.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>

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
                                     QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("opus"), QStringLiteral("m4b"), QStringLiteral("aiff"),
    // Video containers play as sound only: no video output is attached.
    QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("mov"), QStringLiteral("avi")};

const QString columns = QStringLiteral("id, path, title, artist, album, genre, duration_seconds, favorite, album_artist, track_no, year");

struct ScanResult {
    QVector<int> ids;
    int added = 0;
    bool unsettled = false;
    QString error;
};

Track readRow(const QSqlQuery &q)
{
    return {q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
            q.value(4).toString(), q.value(5).toString(), q.value(6).toInt(), q.value(7).toBool(), q.value(8).toString(), q.value(9).toInt(), q.value(10).toInt()};
}

QString text(const TagLib::String &value) { return QString::fromStdString(value.to8Bit(true)).trimmed(); }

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
    TagLib::FileRef file(QFile::encodeName(path).constData());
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
    if (!file.isNull() && file.file()) {
        TagLib::PropertyMap props = file.file()->properties();
        albumArtist = text(props["ALBUMARTIST"].toString());
        trackNo += 1000 * text(props["DISCNUMBER"].toString()).section('/', 0, 0).toInt();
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
        "INSERT INTO tracks(path, title, artist, album, genre, duration_seconds, album_artist, track_no, mtime, year, added_at) "
        "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, strftime('%s','now')) "
        "ON CONFLICT(path) DO UPDATE SET title=excluded.title, artist=excluded.artist, "
        "album=excluded.album, genre=excluded.genre, duration_seconds=excluded.duration_seconds, album_artist=excluded.album_artist, track_no=excluded.track_no, mtime=excluded.mtime, year=excluded.year"));
    for (const QVariant &v : {QVariant(path), QVariant(title), QVariant(artist), QVariant(album), QVariant(genre), QVariant(seconds), QVariant(albumArtist), QVariant(trackNo), QVariant(fresh ? qint64(0) : modified), QVariant(tag ? int(tag->year()) : 0)})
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
        } else if (info.isFile() && audioExtensions.contains(info.suffix().toLower())) {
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
    const QByteArray file = QFile::encodeName(path);
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("mp3")) {
        TagLib::MPEG::File mp3(file.constData());
        if (mp3.hasID3v2Tag()) {
            const auto frames = mp3.ID3v2Tag()->frameList("APIC");
            if (!frames.isEmpty())
                if (auto *picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frames.front()))
                    decode(picture->picture());
        }
    } else if (suffix == QStringLiteral("flac")) {
        TagLib::FLAC::File flac(file.constData());
        const auto pictures = flac.pictureList();
        if (!pictures.isEmpty()) decode(pictures.front()->data());
    } else if (suffix == QStringLiteral("m4a") || suffix == QStringLiteral("m4b") || suffix == QStringLiteral("mp4") || suffix == QStringLiteral("m4v")) {
        TagLib::MP4::File mp4(file.constData());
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
                       "position INTEGER NOT NULL, track_id INTEGER NOT NULL, PRIMARY KEY (playlist_id, position))")};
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

} // namespace Rootnote
