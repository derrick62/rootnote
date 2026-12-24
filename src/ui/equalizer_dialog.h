#pragma once

#include "playback/playback_controller.h"

#include <QDialog>
#include <array>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;

namespace Rootnote {

class EqualizerDialog final : public QDialog {
    Q_OBJECT

public:
    explicit EqualizerDialog(PlaybackController *playback, QWidget *parent = nullptr);

    void refreshTheme();

    // Persistence helpers (also used on startup and in tests).
    static void loadFromSettings(PlaybackController *playback);
    static void saveToSettings(const PlaybackController *playback, const QString &presetName = QString());
    static QVector<EqPreset> customPresets();
    static void saveCustomPreset(const EqPreset &preset);
    static void deleteCustomPreset(const QString &name);

protected:
    void hideEvent(QHideEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void populatePresets(const QString &selectName = QString());
    void syncControlsFromController();
    void updateDeleteButton();
    bool isBuiltIn(const QString &name) const;

    PlaybackController *playback_;
    QCheckBox *enabled_ = nullptr;
    QComboBox *presets_ = nullptr;
    QPushButton *savePreset_ = nullptr;
    QPushButton *deletePreset_ = nullptr;
    QSlider *preamp_ = nullptr;
    QLabel *preampValue_ = nullptr;
    std::array<QSlider *, PlaybackController::EqBands> sliders_{};
    std::array<QLabel *, PlaybackController::EqBands> values_{};
    bool updating_ = false;
};

} // namespace Rootnote
