#pragma once
#include <QMainWindow>
#include "library/music_library.h"
class QLabel; class QListWidget; class QTableWidget; class QSlider; class QLineEdit; class QPushButton; class QSplitter; class QAction; class QDragEnterEvent; class QDropEvent; class QCloseEvent;
namespace Rootnote { class PlaybackController;
class MainWindow final : public QMainWindow {
public: explicit MainWindow(QWidget *parent = nullptr);
    void openPaths(const QStringList &paths);
protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
private slots: void chooseFolder(); void refreshTracks(); void playSelected();
private: void buildUi(); void applyTheme(); void toggleExpanded();
    MusicLibrary *library_ = nullptr; PlaybackController *playback_ = nullptr; QVector<MusicLibrary::Track> displayedTracks_; int currentTrack_ = -1; QSplitter *splitter_ = nullptr; QListWidget *sidebar_ = nullptr; QTableWidget *trackTable_ = nullptr; QListWidget *queue_ = nullptr; QLabel *statusLabel_ = nullptr; QLabel *nowPlaying_ = nullptr; QLabel *artwork_ = nullptr; QLabel *timeLabel_ = nullptr; QSlider *position_ = nullptr; QLineEdit *search_ = nullptr; QPushButton *playButton_ = nullptr; QAction *modeAction_ = nullptr; QAction *playlistAction_ = nullptr; bool expanded_ = false; bool playlistVisible_ = true; bool draggingPosition_ = false;
}; }
