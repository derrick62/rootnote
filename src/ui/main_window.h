#pragma once

#include "library/music_library.h"
#include "playback/playback_controller.h"

#include <QHash>
#include <QImage>
#include <QMainWindow>

class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QToolButton;

namespace Rootnote {

class PlaylistTabs;
class SeekSlider;
class TrackModel;
class TrackView;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    // Files given on the command line, by the file manager or by a second launch.
    void openPaths(const QStringList &paths);

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    enum class Source { Playlist, AllTracks, Artists, Albums, Genres, Folders, Favorites, Recent };
    struct Pending { int playlistId; int row; bool play; bool replace; };

    void buildUi();
    void buildShortcuts();
    void restoreSession();
    void saveSession();
    void reloadTabs(int selectId);
    void reloadGroups();
    void refreshTracks();
    void updateHeader();
    void updateArtwork(const QImage &image);
    void updateModes();
    void updatePlayingRow();
    void refreshQueue();
    void showContextMenu(const QPoint &pos);

    void importInto(const QStringList &paths, int playlistId, int row, bool play, bool replace);
    void insertIntoPlaylist(int playlistId, const QVector<int> &ids, int row);
    void savePlaylist(int playlistId, const QVector<int> &ids);
    void moveRows(const QVector<int> &rows, int target);
    void removeSelected();
    void playRow(int row);
    void playOrPause();
    void chooseFiles();
    void chooseFolder();
    void newPlaylist();
    void setExpanded(bool expanded);
    void setQueueVisible(bool visible);
    void showSearch(bool visible);

    int activePlaylist() const;
    QString viewKey() const;
    QVector<Track> sourceTracks() const;
    QVector<Track> selectedTracks() const;

    MusicLibrary *library_;
    PlaybackController *playback_;
    Source source_ = Source::Playlist;
    QVector<Track> unfiltered_;    // the view before searching
    QVector<int> sourceRows_;      // visible row -> row in unfiltered_
    QHash<int, Pending> pending_;
    bool expanded_ = false;
    bool reduceMotion_ = false;

    TrackModel *model_ = nullptr;
    TrackView *view_ = nullptr;
    PlaylistTabs *tabs_ = nullptr;
    QWidget *tabRow_ = nullptr, *queuePanel_ = nullptr;
    QListWidget *sidebar_ = nullptr, *groups_ = nullptr, *queueList_ = nullptr;
    QLineEdit *search_ = nullptr;
    QLabel *artwork_ = nullptr, *title_ = nullptr, *subtitle_ = nullptr, *elapsed_ = nullptr,
           *total_ = nullptr, *summary_ = nullptr, *status_ = nullptr;
    SeekSlider *seek_ = nullptr, *volume_ = nullptr;
    QToolButton *play_ = nullptr, *shuffle_ = nullptr, *repeat_ = nullptr, *queueButton_ = nullptr;
    QString fullTitle_, fullSubtitle_;
};

} // namespace Rootnote
