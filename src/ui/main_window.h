#pragma once

#include <functional>
class QFileSystemWatcher;

#include "library/lyrics.h"
#include "library/music_library.h"
#include "playback/playback_controller.h"

#include <QHash>
#include <QIcon>
#include <QImage>
#include <QMainWindow>
#include <QSet>

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QNetworkAccessManager;
class QSystemTrayIcon;
class QThread;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace Rootnote {

class EqualizerDialog;
class LyricsView;
class SettingsDialog;
class PlaylistTabs;
class Scrobbler;
class TrackBanner;
class SeekSlider;
class TrackModel;
class TrackView;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Files given on the command line, by the file manager or by a second launch.
    void startSession(const QVector<int> &ids);
    void scanLibrary();
    QToolButton *saveAs_ = nullptr;
    QFileSystemWatcher *watcher_ = nullptr;
    QTimer *changeTimer_ = nullptr;
    QVector<std::function<void()>> undo_;
    void watchFolders();
    QToolButton *backCard_ = nullptr;
    void rememberSession();
    void updateBackCard();
    void goBack();
    void updateTabDot();
    QToolButton *heart_ = nullptr, *addButton_ = nullptr, *playAll_ = nullptr, *shuffleAll_ = nullptr;
    QWidget *side_ = nullptr;
    QListWidget *playlists_ = nullptr;
    void updateHeart();
    QStringList opening_;
    QString lastView_;
    void toggleFavorite();
    void syncPlaylists();
    bool eventFilter(QObject *watched, QEvent *event) override;
    void rememberPlaylist(int playlistId);
    void rememberQueue();
    void undo();
    QLabel *albumCover_ = nullptr;
    QLabel *albumMeta_ = nullptr;
    QStringList musicFolders() const;
    QVector<Track> availableTracks() const;
    void openPaths(const QStringList &paths);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    enum class Source { Playlist, AllTracks, Artists, Albums, Genres, Folders, Favorites, Recent, SmartPlaylist };
    enum class LayoutPreset { Classic, CompactDense, Spacious, MiniPlayer };
    struct Pending { int playlistId; int row; bool play; bool replace; };

    void buildUi();
    void buildShortcuts();
    void applyTheme();
    void updateShellChrome();
    void applyWindowBounds();
    Qt::Edges resizeEdges(const QPoint &pos) const;
    void applyLayout(LayoutPreset preset);
    void refreshLyrics();
    void updateLyricsPosition(qint64 positionMs);
    void setLyricsVisible(bool visible);
    void fetchLyricsForCurrent(bool pickVersion = false, bool upgradeOnly = false);
    void saveLyricsManual(const QString &content, bool synced);
    void nudgeLyricsOffset(int newOffsetMs);
    void showTrackBanner(bool forcePreview = false);
    void toggleMute();
    void updateMuteIcon();
    void jumpToPlayingTrack();
    void setSleepTimer(int minutes, bool afterTrack = false);
    void cancelSleepTimer();
    void stepSleepFade();
    void setupTray();
    void updateTray();
    void quitApp();
    void convertSelectedTracks();
    void buildThemeMenu(QMenu *menu);
    void reloadAlbums();
    void loadNextCover();
    void playView(bool shuffled);
    QString currentGroup() const;
    void chooseTheme(const QString &name, const QString &accent = QString());
    void setCollapsed(bool collapsed);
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
    void placeQueueButton();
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
    void openEqualizer();
    void openSettings(int page);
    void showShortcuts();
    void showAbout();
    void editSelectedTags();
    void createSmartPlaylist();
    void editSmartPlaylist(int id);
    void importM3uPlaylist(const QString &filePath = QString());
    void exportPlaylist(const QString &defaultName, const QVector<Track> &tracks);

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
    bool collapsed_ = false;
    QSize compactSize_{580, 440};
    QSize librarySize_{1100, 700};
    QPoint compactPos_;
    QPoint libraryPos_;
    bool hasCompactPos_ = false;
    bool hasLibraryPos_ = false;
    bool libraryMaximized_ = false;
    QString openAlbum_;                   // empty while the cover grid shows
    QListWidget *albums_ = nullptr;
    QWidget *viewBar_ = nullptr;
    QLabel *viewTitle_ = nullptr;
    QToolButton *back_ = nullptr, *mode_ = nullptr;
    QHash<QString, QIcon> covers_;        // album key -> artwork
    QHash<QString, QString> coverQueue_;  // album key -> a track to read it from
    QTimer *coverTimer_ = nullptr;
    QThread *coverThread_ = nullptr;
    QSet<QString> coverMissing_;          // album keys with no artwork
    QTimer *searchTimer_ = nullptr;
    int fullHeight_ = 480;
    bool reduceMotion_ = false;

    QWidget *shell_ = nullptr, *titleBar_ = nullptr;
    QVBoxLayout *outer_ = nullptr;
    QLabel *winTitle_ = nullptr;
    QToolButton *minimize_ = nullptr, *maximize_ = nullptr, *closeBtn_ = nullptr;
    QPoint dragOffset_;
    bool dragging_ = false;
    int artSize_ = 112;
    LayoutPreset layoutPreset_ = LayoutPreset::Classic;

    LyricsView *lyricsView_ = nullptr;
    QToolButton *lyricsBtn_ = nullptr;
    QNetworkAccessManager *lyricsNet_ = nullptr;
    QSet<QString> lyricsAutoFetched_;
    TrackBanner *banner_ = nullptr;
    Scrobbler *scrobbler_ = nullptr;

    TrackModel *model_ = nullptr;
    TrackView *view_ = nullptr;
    PlaylistTabs *tabs_ = nullptr;
    QWidget *tabRow_ = nullptr, *queuePanel_ = nullptr, *header_ = nullptr, *body_ = nullptr;
    QListWidget *sidebar_ = nullptr, *groups_ = nullptr, *queueList_ = nullptr;
    QLineEdit *search_ = nullptr;
    QLabel *artwork_ = nullptr, *title_ = nullptr, *subtitle_ = nullptr, *elapsed_ = nullptr,
           *total_ = nullptr, *summary_ = nullptr, *status_ = nullptr;
    SeekSlider *seek_ = nullptr, *volume_ = nullptr;
    QToolButton *play_ = nullptr, *shuffle_ = nullptr, *repeat_ = nullptr, *queueButton_ = nullptr, *collapse_ = nullptr, *addTab_ = nullptr, *mute_ = nullptr;
    QWidget *emptyCard_ = nullptr;
    QSystemTrayIcon *tray_ = nullptr;
    QAction *trayNowPlaying_ = nullptr, *trayPlayPause_ = nullptr;
    QTimer *sleepTimer_ = nullptr, *sleepFadeTimer_ = nullptr;
    bool sleepAfterTrack_ = false;
    int sleepRestoreVolume_ = -1;
    int preMuteVolume_ = 80;
    bool muted_ = false;
    bool quitting_ = false;
    EqualizerDialog *eqDialog_ = nullptr;
    SettingsDialog *settings_ = nullptr;
    QComboBox *sortBox_ = nullptr;
    QToolButton *sortDir_ = nullptr;
    SortField sortField_ = SortField::Default;
    bool sortAscending_ = true;
    int activeSmartId_ = -1;
};

} // namespace Rootnote
