#include "ui/equalizer_dialog.h"
#include "ui/theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QVBoxLayout>

#include <cmath>

namespace Rootnote {
namespace {

QString formatDb(double db)
{
    if (std::abs(db) < 0.05) return QStringLiteral("0 dB");
    return QStringLiteral("%1%2").arg(db > 0 ? QStringLiteral("+") : QString(),
                                      QString::number(db, 'f', 1));
}

int dbToStep(double db) { return int(std::round(qBound(-12.0, db, 12.0) * 2.0)); }
double stepToDb(int step) { return qBound(-24, step, 24) / 2.0; }

} // namespace

void EqualizerDialog::loadFromSettings(PlaybackController *playback)
{
    if (!playback) return;
    const QSettings s;
    const bool enabled = s.value(QStringLiteral("eq/enabled"), false).toBool();
    const double preamp = s.value(QStringLiteral("eq/preamp"), 0.0).toDouble();
    std::array<double, 10> bands{};
    const QStringList raw = s.value(QStringLiteral("eq/bands")).toStringList();
    for (int i = 0; i < PlaybackController::EqBands && i < raw.size(); ++i)
        bands[i] = raw.at(i).toDouble();
    playback->setEqPreampDb(preamp);
    playback->setEqBands(bands);
    playback->setEqEnabled(enabled);
}

void EqualizerDialog::saveToSettings(const PlaybackController *playback, const QString &presetName)
{
    if (!playback) return;
    QSettings s;
    s.setValue(QStringLiteral("eq/enabled"), playback->isEqEnabled());
    s.setValue(QStringLiteral("eq/preamp"), playback->eqPreampDb());
    QStringList raw;
    for (double v : playback->eqBands()) raw << QString::number(v, 'f', 1);
    s.setValue(QStringLiteral("eq/bands"), raw);
    if (!presetName.isEmpty()) s.setValue(QStringLiteral("eq/preset"), presetName);
}

QVector<EqPreset> EqualizerDialog::customPresets()
{
    QVector<EqPreset> out;
    QSettings s;
    s.beginGroup(QStringLiteral("eq/custom"));
    for (const QString &name : s.childGroups()) {
        s.beginGroup(name);
        EqPreset p;
        p.name = name;
        p.preampDb = s.value(QStringLiteral("preamp"), 0.0).toDouble();
        const QStringList raw = s.value(QStringLiteral("bands")).toStringList();
        for (int i = 0; i < PlaybackController::EqBands && i < raw.size(); ++i)
            p.bands[i] = raw.at(i).toDouble();
        out << p;
        s.endGroup();
    }
    s.endGroup();
    return out;
}

void EqualizerDialog::saveCustomPreset(const EqPreset &preset)
{
    if (preset.name.trimmed().isEmpty()) return;
    QSettings s;
    s.beginGroup(QStringLiteral("eq/custom"));
    s.beginGroup(preset.name.trimmed());
    s.setValue(QStringLiteral("preamp"), qBound(-12.0, preset.preampDb, 12.0));
    QStringList raw;
    for (double v : preset.bands) raw << QString::number(qBound(-12.0, v, 12.0), 'f', 1);
    s.setValue(QStringLiteral("bands"), raw);
    s.endGroup();
    s.endGroup();
}

void EqualizerDialog::deleteCustomPreset(const QString &name)
{
    QSettings s;
    s.beginGroup(QStringLiteral("eq/custom"));
    s.remove(name);
    s.endGroup();
}

EqualizerDialog::EqualizerDialog(PlaybackController *playback, QWidget *parent)
    : QDialog(parent), playback_(playback)
{
    setWindowTitle(tr("Equalizer"));
    setMinimumSize(620, 320);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 14, 16, 14);
    outer->setSpacing(12);

    auto *top = new QHBoxLayout;
    top->setSpacing(8);
    enabled_ = new QCheckBox(tr("Enable Equalizer"), this);
    presets_ = new QComboBox(this);
    presets_->setMinimumWidth(150);
    savePreset_ = new QPushButton(tr("Save preset…"), this);
    deletePreset_ = new QPushButton(tr("Delete"), this);
    auto *reset = new QPushButton(tr("Reset"), this);
    top->addWidget(enabled_);
    top->addStretch();
    top->addWidget(new QLabel(tr("Preset:"), this));
    top->addWidget(presets_);
    top->addWidget(savePreset_);
    top->addWidget(deletePreset_);
    top->addWidget(reset);
    outer->addLayout(top);

    auto *bandsRow = new QHBoxLayout;
    bandsRow->setSpacing(8);

    auto makeColumn = [&](const QString &caption, QSlider *&slider, QLabel *&valueLabel) {
        auto *col = new QVBoxLayout;
        col->setSpacing(4);
        valueLabel = new QLabel(QStringLiteral("0 dB"), this);
        valueLabel->setAlignment(Qt::AlignCenter);
        valueLabel->setObjectName(QStringLiteral("subtitle"));
        valueLabel->setMinimumWidth(42);

        slider = new QSlider(Qt::Vertical, this);
        slider->setRange(-24, 24);
        slider->setSingleStep(1);
        slider->setPageStep(4);
        slider->setTickPosition(QSlider::TicksBothSides);
        slider->setTickInterval(12);
        slider->setMinimumHeight(170);

        auto *freq = new QLabel(caption, this);
        freq->setAlignment(Qt::AlignCenter);
        freq->setObjectName(QStringLiteral("subtitle"));

        col->addWidget(valueLabel);
        col->addWidget(slider, 1, Qt::AlignHCenter);
        col->addWidget(freq);
        bandsRow->addLayout(col, 1);
    };

    makeColumn(tr("Preamp"), preamp_, preampValue_);

    auto *sep = new QFrame(this);
    sep->setFrameShape(QFrame::VLine);
    sep->setObjectName(QStringLiteral("eqSep"));
    bandsRow->addWidget(sep);

    const QStringList labels = PlaybackController::eqBandLabels();
    for (int i = 0; i < PlaybackController::EqBands; ++i)
        makeColumn(labels.at(i), sliders_[i], values_[i]);

    outer->addLayout(bandsRow, 1);

    auto *bottom = new QHBoxLayout;
    auto *hint = new QLabel(playback_->hasEqDsp()
                                ? tr("Changes apply live to audio output.")
                                : tr("GStreamer equalizer-10bands plugin not found."),
                            this);
    hint->setObjectName(QStringLiteral("status"));
    auto *closeBtn = new QPushButton(tr("Close"), this);
    bottom->addWidget(hint);
    bottom->addStretch();
    bottom->addWidget(closeBtn);
    outer->addLayout(bottom);

    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(enabled_, &QCheckBox::toggled, this, [this](bool on) {
        if (updating_) return;
        playback_->setEqEnabled(on);
        saveToSettings(playback_);
    });
    connect(preamp_, &QSlider::valueChanged, this, [this](int step) {
        const double db = stepToDb(step);
        preampValue_->setText(formatDb(db));
        if (updating_) return;
        playback_->setEqPreampDb(db);
        presets_->setCurrentIndex(0); // Custom
        saveToSettings(playback_, QStringLiteral("Custom"));
    });
    for (int i = 0; i < PlaybackController::EqBands; ++i) {
        connect(sliders_[i], &QSlider::valueChanged, this, [this, i](int step) {
            const double db = stepToDb(step);
            values_[i]->setText(formatDb(db));
            if (updating_) return;
            playback_->setEqBand(i, db);
            presets_->setCurrentIndex(0); // Custom
            saveToSettings(playback_, QStringLiteral("Custom"));
        });
    }
    connect(presets_, &QComboBox::currentTextChanged, this, [this](const QString &name) {
        updateDeleteButton();
        if (updating_ || name == tr("Custom")) return;
        for (const EqPreset &p : PlaybackController::builtInEqPresets()) {
            if (p.name == name) {
                playback_->applyEqPreset(p);
                syncControlsFromController();
                saveToSettings(playback_, p.name);
                return;
            }
        }
        for (const EqPreset &p : customPresets()) {
            if (p.name == name) {
                playback_->applyEqPreset(p);
                syncControlsFromController();
                saveToSettings(playback_, p.name);
                return;
            }
        }
    });
    connect(savePreset_, &QPushButton::clicked, this, [this] {
        const QString name = QInputDialog::getText(this, tr("Save EQ preset"), tr("Preset name")).trimmed();
        if (name.isEmpty() || name == tr("Custom") || isBuiltIn(name)) return;
        EqPreset p{name, playback_->eqPreampDb(), playback_->eqBands()};
        saveCustomPreset(p);
        populatePresets(name);
        saveToSettings(playback_, name);
    });
    connect(deletePreset_, &QPushButton::clicked, this, [this] {
        const QString name = presets_->currentText();
        if (name.isEmpty() || name == tr("Custom") || isBuiltIn(name)) return;
        deleteCustomPreset(name);
        populatePresets(QStringLiteral("Custom"));
        saveToSettings(playback_, QStringLiteral("Custom"));
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        const auto flat = PlaybackController::builtInEqPresets().first();
        playback_->applyEqPreset(flat);
        syncControlsFromController();
        populatePresets(flat.name);
        saveToSettings(playback_, flat.name);
    });

    populatePresets(QSettings().value(QStringLiteral("eq/preset"), QStringLiteral("Flat")).toString());
    syncControlsFromController();
    const QByteArray savedGeom = QSettings().value(QStringLiteral("window/eq-geometry")).toByteArray();
    if (!savedGeom.isEmpty()) restoreGeometry(savedGeom);
    refreshTheme();
}

void EqualizerDialog::hideEvent(QHideEvent *event)
{
    QSettings().setValue(QStringLiteral("window/eq-geometry"), saveGeometry());
    QDialog::hideEvent(event);
}

void EqualizerDialog::closeEvent(QCloseEvent *event)
{
    QSettings().setValue(QStringLiteral("window/eq-geometry"), saveGeometry());
    QDialog::closeEvent(event);
}

void EqualizerDialog::refreshTheme()
{
    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "QComboBox{background:%1;border:1px solid %2;border-radius:6px;padding:4px 10px}"
                        "QPushButton{background:%1;border-radius:6px;padding:5px 12px}"
                        "QPushButton:hover{background:%3}"
                        "QSlider::groove:vertical{background:%2;width:4px;border-radius:2px}"
                        "QSlider::sub-page:vertical{background:%2;border-radius:2px}"
                        "QSlider::add-page:vertical{background:%4;border-radius:2px}"
                        "QSlider::handle:vertical{background:%5;height:12px;width:12px;margin:0 -4px;border-radius:6px}"
                        "#eqSep{color:%2}")
                        .arg(Theme::Raised, Theme::Divider, Theme::PlayingRow, Theme::Accent, Theme::Highlight));
}

bool EqualizerDialog::isBuiltIn(const QString &name) const
{
    for (const EqPreset &p : PlaybackController::builtInEqPresets())
        if (p.name == name) return true;
    return false;
}

void EqualizerDialog::populatePresets(const QString &selectName)
{
    updating_ = true;
    presets_->clear();
    presets_->addItem(tr("Custom"));
    for (const EqPreset &p : PlaybackController::builtInEqPresets()) presets_->addItem(p.name);
    for (const EqPreset &p : customPresets()) presets_->addItem(p.name);
    const int idx = presets_->findText(selectName);
    presets_->setCurrentIndex(idx >= 0 ? idx : 0);
    updating_ = false;
    updateDeleteButton();
}

void EqualizerDialog::syncControlsFromController()
{
    updating_ = true;
    enabled_->setChecked(playback_->isEqEnabled());
    preamp_->setValue(dbToStep(playback_->eqPreampDb()));
    preampValue_->setText(formatDb(playback_->eqPreampDb()));
    const auto bands = playback_->eqBands();
    for (int i = 0; i < PlaybackController::EqBands; ++i) {
        sliders_[i]->setValue(dbToStep(bands[i]));
        values_[i]->setText(formatDb(bands[i]));
    }
    updating_ = false;
}

void EqualizerDialog::updateDeleteButton()
{
    const QString name = presets_->currentText();
    deletePreset_->setEnabled(!name.isEmpty() && name != tr("Custom") && !isBuiltIn(name));
}

} // namespace Rootnote
