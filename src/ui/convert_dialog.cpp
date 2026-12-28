#include "ui/convert_dialog.h"
#include "ui/theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace Rootnote {

QString ConvertDialog::ffmpegPath()
{
#ifdef Q_OS_WIN
    const QString bundled = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ffmpeg.exe"));
    if (QFileInfo::exists(bundled)) return bundled;
#endif
    return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

bool ConvertDialog::isFfmpegAvailable()
{
    return !ffmpegPath().isEmpty();
}

QString ConvertDialog::extensionForFormat(const QString &format)
{
    if (format == QLatin1String("FLAC")) return QStringLiteral("flac");
    if (format == QLatin1String("Opus")) return QStringLiteral("opus");
    if (format == QLatin1String("Ogg Vorbis")) return QStringLiteral("ogg");
    if (format == QLatin1String("M4A")) return QStringLiteral("m4a");
    if (format == QLatin1String("WAV")) return QStringLiteral("wav");
    return QStringLiteral("mp3");
}

QStringList ConvertDialog::buildFfmpegArgs(const QString &input, const QString &output,
                                           const QString &format, const QString &quality)
{
    QStringList args = {QStringLiteral("-y"), QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
                        QStringLiteral("-i"), input, QStringLiteral("-map_metadata"), QStringLiteral("0")};
    if (format == QLatin1String("MP3")) {
        args << QStringLiteral("-map") << QStringLiteral("0:a:0") << QStringLiteral("-map") << QStringLiteral("0:v?")
             << QStringLiteral("-c:a") << QStringLiteral("libmp3lame") << QStringLiteral("-b:a") << quality
             << QStringLiteral("-c:v") << QStringLiteral("copy") << QStringLiteral("-id3v2_version") << QStringLiteral("3");
    } else if (format == QLatin1String("FLAC")) {
        args << QStringLiteral("-map") << QStringLiteral("0:a:0") << QStringLiteral("-map") << QStringLiteral("0:v?")
             << QStringLiteral("-c:a") << QStringLiteral("flac") << QStringLiteral("-c:v") << QStringLiteral("copy");
    } else if (format == QLatin1String("Opus")) {
        args << QStringLiteral("-vn") << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a") << quality;
    } else if (format == QLatin1String("Ogg Vorbis")) {
        args << QStringLiteral("-vn") << QStringLiteral("-c:a") << QStringLiteral("libvorbis") << QStringLiteral("-b:a") << quality;
    } else if (format == QLatin1String("M4A")) {
        args << QStringLiteral("-vn") << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << quality;
    } else { // WAV
        args << QStringLiteral("-vn") << QStringLiteral("-c:a") << QStringLiteral("pcm_s16le");
    }
    args << output;
    return args;
}

ConvertDialog::ConvertDialog(const QVector<Track> &tracks, QWidget *parent)
    : QDialog(parent), tracks_(tracks), proc_(new QProcess(this))
{
    setWindowTitle(tracks.size() == 1 ? tr("Convert audio") : tr("Convert %1 tracks").arg(tracks.size()));
    setMinimumWidth(480);

    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "QComboBox{background:%1;border:1px solid %2;border-radius:6px;padding:4px 8px}"
                        "QPushButton{background:%1;border-radius:6px;padding:6px 14px}"
                        "QPushButton:hover{background:%3}"
                        "QProgressBar{background:%1;border:1px solid %2;border-radius:5px;text-align:center}"
                        "QProgressBar::chunk{background:%4;border-radius:4px}")
                        .arg(Theme::Raised, Theme::Divider, Theme::PlayingRow, Theme::Accent));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 14, 16, 14);
    outer->setSpacing(10);

    auto *form = new QFormLayout;
    form->setSpacing(8);
    format_ = new QComboBox(this);
    format_->addItems({QStringLiteral("MP3"), QStringLiteral("FLAC"), QStringLiteral("Opus"),
                       QStringLiteral("Ogg Vorbis"), QStringLiteral("M4A"), QStringLiteral("WAV")});
    quality_ = new QComboBox(this);
    quality_->addItems({QStringLiteral("320k"), QStringLiteral("192k"), QStringLiteral("128k")});

    auto *destRow = new QHBoxLayout;
    const QString defaultDir = tracks_.isEmpty()
                                   ? QStandardPaths::writableLocation(QStandardPaths::MusicLocation)
                                   : QFileInfo(tracks_.first().path).absolutePath();
    destDir_ = new QLineEdit(defaultDir, this);
    auto *browse = new QPushButton(tr("Browse…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Destination folder"), destDir_->text());
        if (!d.isEmpty()) destDir_->setText(d);
    });
    destRow->addWidget(destDir_, 1);
    destRow->addWidget(browse);

    form->addRow(tr("Format"), format_);
    form->addRow(tr("Quality"), quality_);
    form->addRow(tr("Destination"), destRow);
    outer->addLayout(form);

    addToLib_ = new QCheckBox(tr("Add converted files to library"), this);
    addToLib_->setChecked(true);
    outer->addWidget(addToLib_);

    progress_ = new QProgressBar(this);
    progress_->setRange(0, qMax(1, int(tracks_.size())));
    progress_->setValue(0);
    outer->addWidget(progress_);

    status_ = new QLabel(isFfmpegAvailable()
                             ? tr("Ready to convert %1 track(s).").arg(tracks_.size())
#ifdef Q_OS_WIN
                             : tr("Audio converter engine (ffmpeg.exe) was not found."),
#else
                             : tr("ffmpeg was not found. Install it with: sudo apt install ffmpeg"),
#endif
                         this);
    status_->setObjectName(QStringLiteral("subtitle"));
    outer->addWidget(status_);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    cancelBtn_ = new QPushButton(tr("Cancel"), this);
    startBtn_ = new QPushButton(tr("Convert"), this);
    startBtn_->setEnabled(isFfmpegAvailable() && !tracks_.isEmpty());
    connect(cancelBtn_, &QPushButton::clicked, this, &ConvertDialog::cancelConversion);
    connect(startBtn_, &QPushButton::clicked, this, &ConvertDialog::startConversion);
    buttons->addWidget(cancelBtn_);
    buttons->addWidget(startBtn_);
    outer->addLayout(buttons);

    connect(format_, &QComboBox::currentTextChanged, this, [this](const QString &fmt) {
        const bool lossless = fmt == QLatin1String("FLAC") || fmt == QLatin1String("WAV");
        quality_->setEnabled(!lossless);
    });

    connect(proc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus st) {
                if (cancelled_) {
                    if (!activeOut_.isEmpty()) QFile::remove(activeOut_);
                    reject();
                    return;
                }
                if (st == QProcess::NormalExit && code == 0 && QFileInfo::exists(activeOut_)) {
                    converted_ << activeOut_;
                } else {
                    if (!activeOut_.isEmpty()) QFile::remove(activeOut_);
                }
                ++currentIdx_;
                progress_->setValue(currentIdx_);
                if (currentIdx_ < tracks_.size()) {
                    startNext();
                } else {
                    status_->setText(tr("Converted %1 of %2 track(s).").arg(converted_.size()).arg(tracks_.size()));
                    accept();
                }
            });
}

ConvertDialog::~ConvertDialog()
{
    if (proc_ && proc_->state() != QProcess::NotRunning) {
        proc_->kill();
        proc_->waitForFinished(1000);
    }
}

bool ConvertDialog::shouldImportConverted() const { return addToLib_->isChecked(); }

void ConvertDialog::startConversion()
{
    if (tracks_.isEmpty() || !isFfmpegAvailable()) return;
    QDir().mkpath(destDir_->text().trimmed());
    currentIdx_ = 0;
    cancelled_ = false;
    converted_.clear();
    startBtn_->setEnabled(false);
    format_->setEnabled(false);
    quality_->setEnabled(false);
    destDir_->setEnabled(false);
    startNext();
}

void ConvertDialog::startNext()
{
    const Track &t = tracks_.at(currentIdx_);
    const QString fmt = format_->currentText();
    const QString ext = extensionForFormat(fmt);
    const QDir dir(destDir_->text().trimmed());
    const QString base = QFileInfo(t.path).completeBaseName();
    QString outPath = dir.filePath(base + QLatin1Char('.') + ext);
    // Never overwrite the source file or collide silently.
    for (int n = 1; QFileInfo(outPath).canonicalFilePath() == QFileInfo(t.path).canonicalFilePath() || QFileInfo::exists(outPath); ++n)
        outPath = dir.filePath(QStringLiteral("%1 (%2).%3").arg(base).arg(n).arg(ext));

    activeOut_ = outPath;
    status_->setText(tr("Converting %1 of %2: %3…").arg(currentIdx_ + 1).arg(tracks_.size()).arg(t.title));
    proc_->start(ffmpegPath(), buildFfmpegArgs(t.path, outPath, fmt, quality_->currentText()));
}

void ConvertDialog::cancelConversion()
{
    if (proc_->state() != QProcess::NotRunning) {
        cancelled_ = true;
        proc_->kill();
    } else {
        reject();
    }
}

} // namespace Rootnote
