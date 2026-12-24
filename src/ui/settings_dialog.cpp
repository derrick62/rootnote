#include "ui/settings_dialog.h"
#include "playback/playback_controller.h"
#include "ui/scrobble_dialog.h"
#include "ui/theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace Rootnote {
namespace {

QWidget *page(const QString &heading, QVBoxLayout *&layout)
{
    auto *widget = new QWidget;
    layout = new QVBoxLayout(widget);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(12);
    auto *title = new QLabel(heading, widget);
    title->setObjectName(QStringLiteral("viewTitle"));
    layout->addWidget(title);
    return widget;
}

QLabel *hint(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setObjectName(QStringLiteral("subtitle"));
    l->setWordWrap(true);
    return l;
}

} // namespace

SettingsDialog::SettingsDialog(PlaybackController *playback, Scrobbler *scrobbler, Hooks hooks, QWidget *parent)
    : QDialog(parent), playback_(playback), scrobbler_(scrobbler), hooks_(std::move(hooks))
{
    setWindowTitle(tr("Settings"));
    setMinimumSize(660, 420);
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    nav_ = new QListWidget(this);
    nav_->setObjectName(QStringLiteral("sidebar"));
    nav_->setFixedWidth(150);
    nav_->addItems({tr("Playback"), tr("Appearance"), tr("Library"), tr("Accounts")});
    pages_ = new QStackedWidget(this);
    outer->addWidget(nav_);
    outer->addWidget(pages_, 1);

    pages_->addWidget(playbackPage());
    pages_->addWidget(appearancePage());
    pages_->addWidget(libraryPage());

    QVBoxLayout *layout = nullptr;
    QWidget *accounts = page(tr("Accounts"), layout);
    layout->addWidget(hint(tr("Scrobbling sends what you listen to to ListenBrainz or Last.fm. It is off unless you turn it on."), accounts));
    layout->addWidget(new ScrobbleDialog(scrobbler_, accounts, true));
    layout->addStretch();
    pages_->addWidget(accounts);

    connect(nav_, &QListWidget::currentRowChanged, pages_, &QStackedWidget::setCurrentIndex);
    nav_->setCurrentRow(Playback);
    const QByteArray savedGeom = QSettings().value(QStringLiteral("window/settings-geometry")).toByteArray();
    if (!savedGeom.isEmpty()) restoreGeometry(savedGeom);
    refreshTheme();
}

void SettingsDialog::hideEvent(QHideEvent *event)
{
    QSettings().setValue(QStringLiteral("window/settings-geometry"), saveGeometry());
    QDialog::hideEvent(event);
}

void SettingsDialog::closeEvent(QCloseEvent *event)
{
    QSettings().setValue(QStringLiteral("window/settings-geometry"), saveGeometry());
    QDialog::closeEvent(event);
}

void SettingsDialog::showPage(Page wanted)
{
    nav_->setCurrentRow(wanted);
    reloadFolders();
    show();
    raise();
    activateWindow();
}

void SettingsDialog::refreshTheme()
{
    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral("QPushButton{background:%1;border-radius:6px;padding:6px 14px}"
                                   "QPushButton:hover{background:%2}"
                                   "#folders{background:%3;border:1px solid %4;border-radius:6px;padding:4px}")
                        .arg(Theme::Raised, Theme::PlayingRow, Theme::Playlist, Theme::Divider));
}

QWidget *SettingsDialog::playbackPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *widget = page(tr("Playback"), layout);
    auto *form = new QFormLayout;
    form->setVerticalSpacing(10);

    auto *crossfade = new QComboBox(widget);
    for (int seconds : {0, 2, 4, 6, 8})
        crossfade->addItem(seconds == 0 ? tr("Off") : tr("%1 s").arg(seconds), seconds);
    crossfade->setCurrentIndex(qMax(0, crossfade->findData(playback_->crossfadeSeconds())));
    connect(crossfade, &QComboBox::currentIndexChanged, this, [this, crossfade] {
        playback_->setCrossfadeSeconds(crossfade->currentData().toInt());
        QSettings().setValue(QStringLiteral("playback/crossfade"), playback_->crossfadeSeconds());
    });
    form->addRow(tr("Crossfade"), crossfade);

    auto *gapless = new QCheckBox(tr("No silence between tracks (when crossfade is off)"), widget);
    gapless->setChecked(playback_->isGaplessEnabled());
    connect(gapless, &QCheckBox::toggled, this, [this](bool on) {
        playback_->setGaplessEnabled(on);
        QSettings().setValue(QStringLiteral("playback/gapless"), on);
    });
    form->addRow(tr("Gapless"), gapless);

    auto *gain = new QComboBox(widget);
    gain->addItems({tr("Off"), tr("Track"), tr("Album")});
    gain->setCurrentIndex(int(playback_->replayGainMode()));
    connect(gain, &QComboBox::currentIndexChanged, this, [this](int index) {
        playback_->setReplayGainMode(static_cast<PlaybackController::ReplayGainMode>(index));
        QSettings().setValue(QStringLiteral("playback/replaygain"), index);
    });
    form->addRow(tr("ReplayGain"), gain);

    auto *equalizer = new QPushButton(tr("Open equalizer…"), widget);
    equalizer->setAutoDefault(false);
    connect(equalizer, &QPushButton::clicked, this, [this] { hooks_.openEqualizer(); });
    form->addRow(tr("Sound"), equalizer);
    layout->addLayout(form);
    layout->addWidget(hint(tr("ReplayGain evens out loudness between songs that carry ReplayGain tags."), widget));
    layout->addStretch();
    return widget;
}

QWidget *SettingsDialog::appearancePage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *widget = page(tr("Appearance"), layout);
    auto *form = new QFormLayout;
    form->setVerticalSpacing(10);

    auto *colours = new QPushButton(tr("Choose colours…"), widget);
    colours->setAutoDefault(false);
    auto *menu = new QMenu(colours);
    hooks_.fillColourMenu(menu);
    connect(colours, &QPushButton::clicked, this, [colours, menu] {
        menu->popup(colours->mapToGlobal(QPoint(0, colours->height())));
    });
    form->addRow(tr("Theme"), colours);

    auto *presets = new QComboBox(widget);
    presets->addItems({tr("Classic"), tr("Compact Dense"), tr("Spacious"), tr("Mini Player")});
    presets->setCurrentIndex(qBound(0, QSettings().value(QStringLiteral("ui/layout"), 0).toInt(), 3));
    connect(presets, &QComboBox::currentIndexChanged, this, [this](int index) { hooks_.chooseLayout(index); });
    form->addRow(tr("Layout"), presets);

    auto *dense = new QCheckBox(tr("One line per track"), widget);
    dense->setChecked(QSettings().value(QStringLiteral("ui/dense"), false).toBool());
    connect(dense, &QCheckBox::toggled, this, [this](bool on) { hooks_.setDense(on); });
    form->addRow(tr("Dense list"), dense);

    auto *motion = new QCheckBox(tr("Show panels without animation"), widget);
    motion->setChecked(QSettings().value(QStringLiteral("ui/reduce-motion"), false).toBool());
    connect(motion, &QCheckBox::toggled, this, [this](bool on) { hooks_.setReduceMotion(on); });
    form->addRow(tr("Reduce motion"), motion);

    auto *banner = new QComboBox(widget);
    banner->addItems({tr("When unfocused"), tr("Always"), tr("Off")});
    banner->setCurrentIndex(qBound(0, QSettings().value(QStringLiteral("ui/track-banner"), 0).toInt(), 2));
    connect(banner, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(QStringLiteral("ui/track-banner"), index);
    });
    form->addRow(tr("Track preview"), banner);

    auto *bannerPos = new QComboBox(widget);
    bannerPos->addItems({tr("Top center"), tr("Top right"), tr("Top left"), tr("Bottom center"), tr("Bottom right")});
    bannerPos->setCurrentIndex(qBound(0, QSettings().value(QStringLiteral("ui/banner-position"), 0).toInt(), 4));
    connect(bannerPos, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(QStringLiteral("ui/banner-position"), index);
    });
    form->addRow(tr("Preview position"), bannerPos);

    auto *bannerStyle = new QComboBox(widget);
    bannerStyle->addItems({tr("Standard"), tr("Compact"), tr("Minimal (no artwork)")});
    bannerStyle->setCurrentIndex(qBound(0, QSettings().value(QStringLiteral("ui/banner-style"), 0).toInt(), 2));
    connect(bannerStyle, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(QStringLiteral("ui/banner-style"), index);
    });
    form->addRow(tr("Preview style"), bannerStyle);

    auto *bannerSize = new QComboBox(widget);
    bannerSize->addItems({tr("Small"), tr("Medium"), tr("Large"), tr("Extra Large")});
    bannerSize->setCurrentIndex(qBound(0, QSettings().value(QStringLiteral("ui/banner-size"), 1).toInt(), 3));
    connect(bannerSize, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(QStringLiteral("ui/banner-size"), index);
    });
    form->addRow(tr("Preview size"), bannerSize);

    auto *bannerDur = new QComboBox(widget);
    const QList<QPair<int, QString>> durs = {
        {2000, tr("2 seconds")}, {3500, tr("3.5 seconds")}, {5000, tr("5 seconds")},
        {7000, tr("7 seconds")}, {10000, tr("10 seconds")}};
    const int savedDur = QSettings().value(QStringLiteral("ui/banner-duration"), 3500).toInt();
    for (const auto &d : durs) bannerDur->addItem(d.second, d.first);
    bannerDur->setCurrentIndex(qMax(0, bannerDur->findData(savedDur)));
    connect(bannerDur, &QComboBox::currentIndexChanged, this, [bannerDur] {
        QSettings().setValue(QStringLiteral("ui/banner-duration"), bannerDur->currentData().toInt());
    });
    form->addRow(tr("Preview duration"), bannerDur);

    auto *bannerOpacity = new QComboBox(widget);
    for (int pct : {100, 95, 85, 75}) bannerOpacity->addItem(QStringLiteral("%1%").arg(pct), pct);
    bannerOpacity->setCurrentIndex(qMax(0, bannerOpacity->findData(QSettings().value(QStringLiteral("ui/banner-opacity"), 95).toInt())));
    connect(bannerOpacity, &QComboBox::currentIndexChanged, this, [bannerOpacity] {
        QSettings().setValue(QStringLiteral("ui/banner-opacity"), bannerOpacity->currentData().toInt());
    });
    form->addRow(tr("Preview opacity"), bannerOpacity);

    auto *bannerBar = new QCheckBox(tr("Show countdown accent bar"), widget);
    bannerBar->setChecked(QSettings().value(QStringLiteral("ui/banner-bar"), true).toBool());
    connect(bannerBar, &QCheckBox::toggled, this, [](bool on) {
        QSettings().setValue(QStringLiteral("ui/banner-bar"), on);
    });
    form->addRow(QString(), bannerBar);

    auto *bannerCtrl = new QCheckBox(tr("Show playback controls on hover"), widget);
    bannerCtrl->setChecked(QSettings().value(QStringLiteral("ui/banner-controls"), true).toBool());
    connect(bannerCtrl, &QCheckBox::toggled, this, [](bool on) {
        QSettings().setValue(QStringLiteral("ui/banner-controls"), on);
    });
    form->addRow(QString(), bannerCtrl);

    auto *testBanner = new QPushButton(tr("Preview banner"), widget);
    testBanner->setAutoDefault(false);
    connect(testBanner, &QPushButton::clicked, this, [this] {
        if (hooks_.previewBanner) hooks_.previewBanner();
    });
    form->addRow(QString(), testBanner);

    auto *autoLyrics = new QCheckBox(tr("Auto-fetch synced lyrics via LRCLIB when Lyrics window is open"), widget);
    autoLyrics->setChecked(QSettings().value(QStringLiteral("ui/lyrics-autofetch"), true).toBool());
    connect(autoLyrics, &QCheckBox::toggled, this, [](bool on) {
        QSettings().setValue(QStringLiteral("ui/lyrics-autofetch"), on);
    });
    form->addRow(tr("Lyrics"), autoLyrics);

    auto *closeToTray = new QCheckBox(tr("Minimize to system tray when closing window"), widget);
    closeToTray->setChecked(QSettings().value(QStringLiteral("ui/close-to-tray"), false).toBool());
    connect(closeToTray, &QCheckBox::toggled, this, [](bool on) {
        QSettings().setValue(QStringLiteral("ui/close-to-tray"), on);
    });
    form->addRow(tr("System tray"), closeToTray);
    layout->addLayout(form);
    layout->addStretch();
    return widget;
}

QWidget *SettingsDialog::libraryPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *widget = page(tr("Library"), layout);
    layout->addWidget(hint(tr("Music in these folders is added to your library and kept up to date. "
                              "Removing a folder stops watching it. Songs already added stay in your library, "
                              "and no files are deleted."), widget));
    folders_ = new QListWidget(widget);
    folders_->setObjectName(QStringLiteral("folders"));
    layout->addWidget(folders_, 1);

    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add folder…"), widget);
    auto *remove = new QPushButton(tr("Remove"), widget);
    auto *rescan = new QPushButton(tr("Rescan now"), widget);
    for (QPushButton *b : {add, remove, rescan}) b->setAutoDefault(false);
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch();
    row->addWidget(rescan);
    layout->addLayout(row);

    connect(add, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Music folder"));
        if (folder.isEmpty()) return;
        QStringList folders = hooks_.folders();
        if (!folders.contains(folder)) folders << folder;
        hooks_.setFolders(folders);
        reloadFolders();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (!folders_->currentItem()) return;
        QStringList folders = hooks_.folders();
        folders.removeAll(folders_->currentItem()->text());
        hooks_.setFolders(folders);
        reloadFolders();
    });
    connect(rescan, &QPushButton::clicked, this, [this] { hooks_.rescan(); });
    reloadFolders();
    return widget;
}

void SettingsDialog::reloadFolders()
{
    folders_->clear();
    folders_->addItems(hooks_.folders());
}

} // namespace Rootnote
