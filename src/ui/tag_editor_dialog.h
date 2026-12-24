#pragma once

#include "library/music_library.h"

#include <QDialog>

class QLabel;
class QLineEdit;

namespace Rootnote {

class TagEditorDialog final : public QDialog {
    Q_OBJECT

public:
    explicit TagEditorDialog(const QVector<Track> &tracks, QWidget *parent = nullptr);

    TagEdit result() const;

private:
    void chooseCover();
    void removeCover();
    void updateCoverPreview(const QImage &img);

    QVector<Track> tracks_;
    QLineEdit *title_ = nullptr;
    QLineEdit *artist_ = nullptr;
    QLineEdit *album_ = nullptr;
    QLineEdit *albumArtist_ = nullptr;
    QLineEdit *genre_ = nullptr;
    QLineEdit *year_ = nullptr;
    QLineEdit *trackNo_ = nullptr;
    QLabel *coverPreview_ = nullptr;

    bool titleDirty_ = false;
    bool artistDirty_ = false;
    bool albumDirty_ = false;
    bool albumArtistDirty_ = false;
    bool genreDirty_ = false;
    bool yearDirty_ = false;
    bool trackNoDirty_ = false;
    bool setCover_ = false;
    bool removeCover_ = false;
    QByteArray coverData_;
    QString coverMime_;
};

} // namespace Rootnote
