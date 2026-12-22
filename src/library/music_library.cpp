#include "library/music_library.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

namespace {
const QStringList audioExtensions = {QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac")};
}

namespace Rootnote {

MusicLibrary::MusicLibrary(QObject *parent)
    : QObject(parent)
{
}

QString MusicLibrary::databasePath() const { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/rootnote.db"); }

bool MusicLibrary::open()
{
    QDir().mkpath(QFileInfo(databasePath()).absolutePath());
    auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("rootnote-library"));
    db.setDatabaseName(databasePath());
    if (!db.open()) { emit errorOccurred(db.lastError().text()); return false; }
    QSqlQuery query(db);
    return query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS tracks (id INTEGER PRIMARY KEY, path TEXT UNIQUE NOT NULL, title TEXT, artist TEXT, album TEXT, genre TEXT, duration_seconds INTEGER DEFAULT 0)"));
}

bool MusicLibrary::addFile(const QString &path)
{
    QSqlQuery query(QSqlDatabase::database(QStringLiteral("rootnote-library")));
    query.prepare(QStringLiteral("INSERT OR IGNORE INTO tracks(path, title, artist, album) VALUES(?, ?, ?, ?)"));
    const QFileInfo info(path);
    query.addBindValue(path); query.addBindValue(info.completeBaseName());
    query.addBindValue(QStringLiteral("Unknown artist")); query.addBindValue(QStringLiteral("Unknown album"));
    return query.exec() && query.numRowsAffected() > 0;
}

int MusicLibrary::scanFolder(const QString &folder)
{
    int added = 0; QDirIterator iterator(folder, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) { const QString path = iterator.next(); if (audioExtensions.contains(QFileInfo(path).suffix().toLower()) && addFile(path)) ++added; }
    emit scanCompleted(added); return added;
}

QVector<MusicLibrary::Track> MusicLibrary::tracks() const
{
    QVector<Track> result; QSqlQuery query(QSqlDatabase::database(QStringLiteral("rootnote-library")));
    query.exec(QStringLiteral("SELECT id, path, title, artist, album, genre, duration_seconds FROM tracks ORDER BY artist, album, title"));
    while (query.next()) result.push_back({query.value(0).toInt(), query.value(1).toString(), query.value(2).toString(), query.value(3).toString(), query.value(4).toString(), query.value(5).toString(), query.value(6).toInt()});
    return result;
}

} // namespace Rootnote
