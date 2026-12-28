#pragma once

#include "library/music_library.h"

#include <QDialog>
#include <QProcess>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;

namespace Rootnote {

class ConvertDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ConvertDialog(const QVector<Track> &tracks, QWidget *parent = nullptr);
    ~ConvertDialog() override;

    bool shouldImportConverted() const;
    QStringList convertedFiles() const { return converted_; }

    static QString ffmpegPath();
    static bool isFfmpegAvailable();
    static QString extensionForFormat(const QString &format);
    static QStringList buildFfmpegArgs(const QString &input, const QString &output,
                                       const QString &format, const QString &quality);

private:
    void startConversion();
    void startNext();
    void cancelConversion();

    QVector<Track> tracks_;
    QComboBox *format_ = nullptr;
    QComboBox *quality_ = nullptr;
    QLineEdit *destDir_ = nullptr;
    QCheckBox *addToLib_ = nullptr;
    QProgressBar *progress_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *startBtn_ = nullptr;
    QPushButton *cancelBtn_ = nullptr;

    QProcess *proc_ = nullptr;
    int currentIdx_ = 0;
    bool cancelled_ = false;
    QString activeOut_;
    QStringList converted_;
};

} // namespace Rootnote
