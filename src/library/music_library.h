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
};

struct Playlist {
    int id = -1;
    QString name;
};

// Folder image if there is one, otherwise the picture inside the file.
QImage coverFor(const QString &path);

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

    QVector<Playlist> playlists() const;
    int createPlaylist(const QString &name);
    void renamePlaylist(int id, const QString &name);
    void deletePlaylist(int id);
    QVector<int> playlistTrackIds(int playlistId) const;
    bool setPlaylistTracks(int playlistId, const QVector<int> &trackIds);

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
