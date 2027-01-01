#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

class QThread;

namespace Rootnote {

struct Track {
    int id = -1;
    QString path, title, artist, album, genre;
    int durationSeconds = 0;
    bool favorite = false;
    QString albumArtist;
    int trackNo = 0; // disc * 1000 + track
    int year = 0;
    qint64 addedAt = 0;
    bool hasTrackGain = false;
    double trackGainDb = 0.0;
    double trackPeak = 1.0;
    bool hasAlbumGain = false;
    double albumGainDb = 0.0;
    double albumPeak = 1.0;
};

struct Playlist {
    int id = -1;
    QString name;
};

enum class SortField { Default, Title, Artist, Album, Year, Duration, RecentlyAdded };

struct M3uImportResult {
    QStringList existingPaths;
    int missingCount = 0;
    QString error;
};

struct TagEdit {
    bool setTitle = false;
    QString title;
    bool setArtist = false;
    QString artist;
    bool setAlbum = false;
    QString album;
    bool setAlbumArtist = false;
    QString albumArtist;
    bool setGenre = false;
    QString genre;
    bool setYear = false;
    int year = 0;
    bool setTrackNo = false;
    int trackNo = 0;
    bool setCover = false;
    bool removeCover = false;
    QByteArray coverData;
    QString coverMime;
};

struct SmartRule {
    QString field; // title, artist, album, genre, year, duration, favorite, added_days
    QString op;    // contains, equals, starts_with, gt, lt, is_true, is_false
    QString value;
};

struct SmartPlaylist {
    int id = -1;
    QString name;
    bool matchAll = true;
    QVector<SmartRule> rules;
    SortField sortBy = SortField::Default;
    bool ascending = true;
    int limit = 0; // 0 = unlimited
};

// Folder image if there is one, otherwise the picture inside the file.
QImage coverFor(const QString &path);
void sortTracks(QVector<Track> &tracks, SortField field, bool ascending = true);

class MusicLibrary final : public QObject {
    Q_OBJECT

public:
    explicit MusicLibrary(QObject *parent = nullptr);
    ~MusicLibrary() override;

    // An empty path means the normal per-user database.
    bool open(const QString &databasePath = QString());

    // Scans on a worker thread. importFinished() reports the same requestId.
    int importPaths(const QStringList &paths, bool background = false);

    QVector<Track> tracks() const;                      // artist, album, title
    QVector<Track> recentTracks(int limit = 200) const;
    QVector<Track> tracksByIds(const QVector<int> &ids) const; // keeps order
    void setFavorite(int trackId, bool favorite);
    bool updateTrackTags(const QVector<int> &trackIds, const TagEdit &edit, QString *error = nullptr);

    QVector<Playlist> playlists() const;
    int createPlaylist(const QString &name);
    void renamePlaylist(int id, const QString &name);
    void deletePlaylist(int id);
    QVector<int> playlistTrackIds(int playlistId) const;
    bool setPlaylistTracks(int playlistId, const QVector<int> &trackIds);

    // Smart playlists
    QVector<SmartPlaylist> smartPlaylists() const;
    int createSmartPlaylist(const SmartPlaylist &sp);
    bool updateSmartPlaylist(const SmartPlaylist &sp);
    void deleteSmartPlaylist(int id);
    static bool isVideoContainer(const QString &path);
    static QVector<Track> evaluateSmartPlaylist(const SmartPlaylist &sp, const QVector<Track> &allTracks);

    // M3U / M3U8 playlist import & export
    static bool exportM3u8(const QString &filePath, const QVector<Track> &tracks, QString *error = nullptr);
    static M3uImportResult parseM3u(const QString &filePath);

signals:
    void importFinished(int requestId, const QVector<int> &trackIds, int newCount);
    void errorOccurred(const QString &message);
    void scanProgress(int done, int total);
    void unsettled();

private:
    struct Job { int id; QStringList paths; bool background; };
    bool runningBackground_ = false;
    bool requeue_ = false;
    void startNextJob();

    QString connection_;
    QString databasePath_;
    QVector<Job> jobs_;
    QThread *worker_ = nullptr;
    int nextJobId_ = 1;
};

} // namespace Rootnote
