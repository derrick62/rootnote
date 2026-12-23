#include "library/music_library.h"
#include "playback/playback_controller.h"

#include <QDataStream>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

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
};

QTEST_MAIN(CoreTest)
#include "test_core.moc"
