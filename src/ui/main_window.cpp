#include "ui/main_window.h"
#include "playback/playback_controller.h"

#include <QAction>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QDir>
#include <QFileInfo>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QCloseEvent>
#include <QSettings>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QDir>
#include <QSlider>
#include <QSplitter>
#include <QTableWidget>
#include <QToolBar>
#include <QVBoxLayout>

namespace Rootnote {

namespace {
QString formatTime(qint64 milliseconds)
{
    const qint64 seconds = milliseconds / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      library_(new MusicLibrary(this)),
      playback_(new PlaybackController(this))
{
    setWindowTitle(QStringLiteral("Rootnote Player"));
    resize(820, 460);
    setAcceptDrops(true);
    buildUi();
    applyTheme();

    library_->open();
    refreshTracks();
    {
        QSettings settings;
        for (const QString &item : settings.value(QStringLiteral("playback/queue")).toStringList()) queue_->addItem(item);
    }

    connect(library_, &MusicLibrary::scanCompleted, this, [this](int count) {
        statusLabel_->setText(tr("Library updated — %1 new tracks").arg(count));
        refreshTracks();
    });
    connect(library_, &MusicLibrary::errorOccurred, this, [this](const QString &message) {
        statusLabel_->setText(tr("Library error: %1").arg(message));
    });
    connect(playback_, &PlaybackController::trackChanged, this, [this](const QString &title) {
        nowPlaying_->setText(title);
    });
    connect(playback_, &PlaybackController::positionChanged, this, [this](qint64 position, qint64 duration) {
        if (!draggingPosition_) {
            position_->setMaximum(static_cast<int>(duration));
            position_->setValue(static_cast<int>(position));
        }
        timeLabel_->setText(formatTime(position) + QStringLiteral(" / ") + formatTime(duration));
    });
    connect(playback_, &PlaybackController::stateChanged, this, [this](bool playing) {
        playButton_->setText(playing ? QStringLiteral("❚❚") : QStringLiteral("▶"));
    });
    connect(playback_, &PlaybackController::artworkChanged, this, [this](const QImage &image) {
        if (image.isNull()) return;
        const QPixmap pixmap = QPixmap::fromImage(image).scaled(artwork_->size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        artwork_->setPixmap(pixmap);
        artwork_->setText(QString());
        const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/artwork");
        QDir().mkpath(cacheDir);
        const QByteArray key = QCryptographicHash::hash(nowPlaying_->text().toUtf8(), QCryptographicHash::Sha1).toHex();
        image.save(cacheDir + QDir::separator() + QString::fromLatin1(key) + QStringLiteral(".png"));
    });
}

void MainWindow::buildUi()
{
    auto *root = new QWidget(this);
    auto *outer = new QVBoxLayout(root);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *toolbar = addToolBar(tr("Rootnote"));
    toolbar->setMovable(false);
    toolbar->addAction(tr("Scan folder"), this, &MainWindow::chooseFolder);
    toolbar->addAction(tr("Refresh"), this, &MainWindow::refreshTracks);
    modeAction_ = toolbar->addAction(tr("Library mode"), this, &MainWindow::toggleExpanded);
    playlistAction_ = toolbar->addAction(tr("Hide playlist"), this, [this] {
        playlistVisible_ = !playlistVisible_;
        const int targetWidth = playlistVisible_ ? (expanded_ ? 1180 : 820) : 520;
        const int targetHeight = playlistVisible_ ? (expanded_ ? 720 : 460) : 300;
        resize(targetWidth, targetHeight);
        artwork_->setFixedSize(playlistVisible_ ? 52 : 180, playlistVisible_ ? 52 : 180);
        auto *animation = new QPropertyAnimation(splitter_, "maximumWidth", this);
        animation->setDuration(210);
        animation->setEasingCurve(QEasingCurve::InOutCubic);
        if (playlistVisible_) {
            splitter_->setVisible(true);
            splitter_->setMaximumWidth(0);
            animation->setStartValue(0);
            animation->setEndValue(expanded_ ? 1100 : 800);
            connect(animation, &QPropertyAnimation::finished, this, [this] { splitter_->setMaximumWidth(QWIDGETSIZE_MAX); });
        } else {
            animation->setStartValue(splitter_->width());
            animation->setEndValue(0);
            connect(animation, &QPropertyAnimation::finished, this, [this] { splitter_->setVisible(false); splitter_->setMaximumWidth(QWIDGETSIZE_MAX); });
        }
        playlistAction_->setText(playlistVisible_ ? tr("Hide playlist") : tr("Show playlist"));
        animation->start(QAbstractAnimation::DeleteWhenStopped);
    });
    search_ = new QLineEdit(toolbar);
    search_->setPlaceholderText(tr("Search playlist..."));
    search_->setMaximumWidth(220);
    toolbar->addWidget(search_);
    connect(search_, &QLineEdit::textChanged, this, &MainWindow::refreshTracks);

    splitter_ = new QSplitter(Qt::Horizontal, root);

    sidebar_ = new QListWidget(splitter_);
    sidebar_->setObjectName(QStringLiteral("sidebar"));
    sidebar_->addItems({tr("Library"), tr("All tracks"), tr("Artists"), tr("Albums"),
                        tr("Genres"), tr("Favorites"), tr("Playlists")});
    sidebar_->setFixedWidth(170);

    auto *playlistPanel = new QWidget(splitter_);
    auto *playlistLayout = new QVBoxLayout(playlistPanel);
    playlistLayout->setContentsMargins(12, 10, 8, 8);
    auto *playlistTitle = new QLabel(tr("Current playlist"), playlistPanel);
    playlistTitle->setObjectName(QStringLiteral("heading"));
    playlistLayout->addWidget(playlistTitle);

    trackTable_ = new QTableWidget(playlistPanel);
    trackTable_->setColumnCount(4);
    trackTable_->setHorizontalHeaderLabels({tr("Title"), tr("Artist"), tr("Album"), tr("Length")});
    trackTable_->horizontalHeader()->setStretchLastSection(true);
    trackTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    trackTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    playlistLayout->addWidget(trackTable_);
    connect(trackTable_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        trackTable_->selectRow(row);
        playSelected();
    });

    auto *queuePanel = new QWidget(splitter_);
    auto *queueLayout = new QVBoxLayout(queuePanel);
    queueLayout->setContentsMargins(8, 10, 12, 8);
    auto *queueTitle = new QLabel(tr("Queue"), queuePanel);
    queueTitle->setObjectName(QStringLiteral("sectionTitle"));
    queueLayout->addWidget(queueTitle);
    queue_ = new QListWidget(queuePanel);
    queueLayout->addWidget(queue_);

    splitter_->addWidget(sidebar_);
    splitter_->addWidget(playlistPanel);
    splitter_->addWidget(queuePanel);
    splitter_->setStretchFactor(1, 1);
    splitter_->setSizes({0, 580, 240});
    sidebar_->hide();
    outer->addWidget(splitter_, 1);

    auto *nowBar = new QWidget(root);
    nowBar->setObjectName(QStringLiteral("nowBar"));
    auto *nowLayout = new QHBoxLayout(nowBar);
    nowLayout->setContentsMargins(12, 8, 12, 8);

    artwork_ = new QLabel(QStringLiteral("♪"), nowBar);
    artwork_->setObjectName(QStringLiteral("artwork"));
    artwork_->setFixedSize(52, 52);
    artwork_->setAlignment(Qt::AlignCenter);
    nowLayout->addWidget(artwork_);

    nowPlaying_ = new QLabel(tr("Nothing playing"), nowBar);
    nowPlaying_->setMinimumWidth(180);
    nowLayout->addWidget(nowPlaying_);

    auto *previous = new QPushButton(QStringLiteral("◀◀"), nowBar);
    previous->setToolTip(tr("Previous track"));
    playButton_ = new QPushButton(QStringLiteral("▶"), nowBar);
    playButton_->setToolTip(tr("Play or pause"));
    auto *next = new QPushButton(QStringLiteral("▶▶"), nowBar);
    next->setToolTip(tr("Next track"));
    nowLayout->addWidget(previous);
    nowLayout->addWidget(playButton_);
    nowLayout->addWidget(next);

    position_ = new QSlider(Qt::Horizontal, nowBar);
    position_->setRange(0, 0);
    nowLayout->addWidget(position_, 1);
    timeLabel_ = new QLabel(QStringLiteral("0:00 / 0:00"), nowBar);
    nowLayout->addWidget(timeLabel_);

    auto *volume = new QSlider(Qt::Horizontal, nowBar);
    volume->setRange(0, 100);
    volume->setValue(80);
    volume->setMaximumWidth(90);
    nowLayout->addWidget(volume);

    statusLabel_ = new QLabel(tr("Ready — scan a music folder to begin"), nowBar);
    nowLayout->addWidget(statusLabel_);

    connect(playButton_, &QPushButton::clicked, this, [this] {
        if (playButton_->text() == QStringLiteral("❚❚")) {
            playback_->pause();
        } else {
            playSelected();
        }
    });
    connect(volume, &QSlider::valueChanged, playback_, &PlaybackController::setVolume);
    connect(position_, &QSlider::sliderPressed, this, [this] { draggingPosition_ = true; });
    connect(position_, &QSlider::sliderReleased, this, [this] {
        draggingPosition_ = false;
        playback_->seek(position_->value());
    });
    connect(previous, &QPushButton::clicked, this, [this] {
        if (currentTrack_ > 0) {
            trackTable_->selectRow(--currentTrack_);
            playSelected();
        }
    });
    connect(next, &QPushButton::clicked, this, [this] {
        if (currentTrack_ + 1 < displayedTracks_.size()) {
            trackTable_->selectRow(++currentTrack_);
            playSelected();
        }
    });

    outer->addWidget(nowBar);
    setCentralWidget(root);
}

void MainWindow::chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Choose music folder"));
    if (!folder.isEmpty()) {
        statusLabel_->setText(tr("Scanning…"));
        library_->scanFolder(folder);
    }
}

void MainWindow::openPaths(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    statusLabel_->setText(tr("Adding tracks…"));
    library_->importPaths(paths);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile()) paths.push_back(url.toLocalFile());
    }
    openPaths(paths);
    event->acceptProposedAction();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    QStringList savedQueue;
    for (int row = 0; row < queue_->count(); ++row) savedQueue.push_back(queue_->item(row)->text());
    settings.setValue(QStringLiteral("playback/queue"), savedQueue);
    settings.setValue(QStringLiteral("window/expanded"), expanded_);
    settings.setValue(QStringLiteral("window/playlist-visible"), playlistVisible_);
    settings.setValue(QStringLiteral("window/width"), width());
    settings.setValue(QStringLiteral("window/height"), height());
    settings.sync();
    QMainWindow::closeEvent(event);
}

void MainWindow::refreshTracks()
{
    displayedTracks_.clear();
    trackTable_->setRowCount(0);
    const QString filter = search_ ? search_->text().trimmed() : QString();
    for (const auto &track : library_->tracks()) {
        const QString searchable = track.title + QLatin1Char(' ') + track.artist + QLatin1Char(' ') + track.album;
        if (!filter.isEmpty() && !searchable.contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        displayedTracks_.push_back(track);
        const int row = trackTable_->rowCount();
        trackTable_->insertRow(row);
        trackTable_->setItem(row, 0, new QTableWidgetItem(track.title));
        trackTable_->setItem(row, 1, new QTableWidgetItem(track.artist));
        trackTable_->setItem(row, 2, new QTableWidgetItem(track.album));
        trackTable_->setItem(row, 3, new QTableWidgetItem(QStringLiteral("--:--")));
    }
}

void MainWindow::playSelected()
{
    const int row = trackTable_->currentRow();
    if (row < 0 || row >= displayedTracks_.size()) {
        return;
    }
    currentTrack_ = row;
    const auto &track = displayedTracks_.at(row);
    playback_->setSource(QUrl::fromLocalFile(track.path));
    playback_->play();
    nowPlaying_->setText(track.title);
    const QFileInfo fileInfo(track.path);
    const QStringList artworkNames = {QStringLiteral("cover.jpg"), QStringLiteral("cover.png"), QStringLiteral("folder.jpg"), QStringLiteral("folder.png"), QStringLiteral("front.jpg")};
    QPixmap art;
    for (const auto &name : artworkNames) {
        const QString candidate = fileInfo.absolutePath() + QDir::separator() + name;
        if (art.load(candidate)) break;
    }
    if (!art.isNull()) {
        artwork_->setPixmap(art.scaled(artwork_->size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
        artwork_->setText(QString());
    } else {
        artwork_->setPixmap(QPixmap());
        artwork_->setText(QStringLiteral("♪"));
    }
    if (queue_->findItems(track.title, Qt::MatchExactly).isEmpty()) {
        queue_->addItem(track.title);
    }
}

void MainWindow::toggleExpanded()
{
    expanded_ = !expanded_;
    sidebar_->setVisible(expanded_);
    modeAction_->setText(expanded_ ? tr("Compact mode") : tr("Library mode"));
    if (expanded_) {
        resize(1180, 720);
        splitter_->setSizes({180, 720, 280});
        search_->setPlaceholderText(tr("Search your library..."));
    } else {
        resize(820, 460);
        splitter_->setSizes({0, 580, 240});
        search_->setPlaceholderText(tr("Search playlist..."));
    }
}

void MainWindow::applyTheme()
{
    setStyleSheet(QStringLiteral(
        "QMainWindow,QWidget{background:#0e1015;color:#f4f5f8}"
        "QToolBar{background:#171a22;border-bottom:1px solid #303746;padding:6px}"
        "QLineEdit{background:#0e1015;border:1px solid #303746;border-radius:6px;padding:6px;color:#f4f5f8}"
        "#sidebar{background:#171a22;border:0;padding:8px}"
        "#sidebar::item{padding:9px;border-radius:5px}"
        "#sidebar::item:selected{background:#302b55;color:#a99eff}"
        "#heading{font-size:18px;font-weight:600;padding-bottom:4px}"
        "#sectionTitle{font-size:15px;font-weight:600}"
        "QTableWidget,#queue{background:#1d212b;border:1px solid #303746;border-radius:6px;gridline-color:#272d3a}"
        "QTableWidget::item:selected{background:#302b55;color:#f4f5f8}"
        "QHeaderView::section{background:#272d3a;color:#a5adbd;border:0;padding:6px}"
        "QPushButton{background:#272d3a;color:#f4f5f8;border:1px solid #303746;border-radius:6px;padding:6px 10px}"
        "QPushButton:hover{background:#8b7cff;color:#0e1015}"
        "#artwork{background:#272d3a;color:#a99eff;border-radius:7px;font-size:24px}"
        "#nowBar{background:#171a22;border-top:1px solid #303746}"
        "QSlider::groove:horizontal{background:#303746;height:4px}"
        "QSlider::handle:horizontal{background:#8b7cff;width:12px;margin:-4px 0}"));
}

} // namespace Rootnote
