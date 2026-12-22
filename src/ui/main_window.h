#pragma once
#include <QMainWindow>
class QLabel; class QListWidget; class QTableWidget; class QSlider;
namespace Rootnote { class MusicLibrary; class PlaybackController;
class MainWindow final : public QMainWindow { Q_OBJECT
public: explicit MainWindow(QWidget *parent = nullptr);
private slots: void chooseFolder(); void refreshTracks(); void playSelected();
private: void buildUi(); void applyTheme();
    MusicLibrary *library_ = nullptr; PlaybackController *playback_ = nullptr; QTableWidget *trackTable_ = nullptr; QListWidget *queue_ = nullptr; QLabel *statusLabel_ = nullptr; QLabel *nowPlaying_ = nullptr; QSlider *position_ = nullptr;
}; }
