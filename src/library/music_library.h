#pragma once

#include <QObject>
#include <QString>
#include <QVector>

namespace Rootnote {

class MusicLibrary final : public QObject {
    Q_OBJECT

public:
    explicit MusicLibrary(QObject *parent = nullptr);

    struct Track {
        int id = -1;
        QString path, title, artist, album, genre, artworkPath;
        int durationSeconds = 0;
    };

    bool open();
    int scanFolder(const QString &folder);
    int importPaths(const QStringList &paths);
    QVector<Track> tracks() const;

signals:
    void scanCompleted(int added);
    void errorOccurred(const QString &message);

private:
    QString databasePath() const;
    bool addFile(const QString &path);
};

} // namespace Rootnote
