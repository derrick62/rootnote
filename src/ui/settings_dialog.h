#pragma once

#include <QDialog>
#include <functional>

class QListWidget;
class QMenu;
class QStackedWidget;

namespace Rootnote {

class PlaybackController;
class Scrobbler;

// Everything that is set once and then left alone, in one window.
class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    enum Page { Playback, Appearance, Library, Accounts };

    // What the dialog needs from the main window.
    struct Hooks {
        std::function<void(QMenu *)> fillColourMenu;
        std::function<void(int)> chooseLayout;
        std::function<void(bool)> setDense;
        std::function<void(bool)> setReduceMotion;
        std::function<QStringList()> folders;
        std::function<void(const QStringList &)> setFolders;
        std::function<void()> rescan;
        std::function<void()> openEqualizer;
        std::function<void()> previewBanner;
    };

    SettingsDialog(PlaybackController *playback, Scrobbler *scrobbler, Hooks hooks, QWidget *parent = nullptr);
    void showPage(Page page);
    void refreshTheme();

protected:
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    QWidget *playbackPage();
    QWidget *appearancePage();
    QWidget *libraryPage();
    void reloadFolders();

    PlaybackController *playback_;
    Scrobbler *scrobbler_;
    Hooks hooks_;
    QListWidget *nav_ = nullptr, *folders_ = nullptr;
    QStackedWidget *pages_ = nullptr;
};

} // namespace Rootnote
