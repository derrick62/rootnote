#include "ui/tag_editor_dialog.h"
#include "ui/theme.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

namespace Rootnote {
namespace {

QString commonString(const QVector<Track> &tracks, std::function<QString(const Track &)> getter, bool &mixed)
{
    mixed = false;
    if (tracks.isEmpty()) return {};
    const QString first = getter(tracks.first());
    for (int i = 1; i < tracks.size(); ++i) {
        if (getter(tracks.at(i)) != first) {
            mixed = true;
            return {};
        }
    }
    return first;
}

} // namespace

TagEditorDialog::TagEditorDialog(const QVector<Track> &tracks, QWidget *parent)
    : QDialog(parent), tracks_(tracks)
{
    setWindowTitle(tracks.size() == 1 ? tr("Edit tags") : tr("Edit tags (%1 tracks)").arg(tracks.size()));
    setMinimumWidth(520);

    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral(
                        "QPushButton{background:%1;border-radius:6px;padding:6px 14px}"
                        "QPushButton:hover{background:%2}"
                        "#coverBox{background:%1;border:1px solid %3;border-radius:8px}")
                        .arg(Theme::Raised, Theme::PlayingRow, Theme::Divider));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 14, 16, 14);
    outer->setSpacing(12);

    auto *top = new QHBoxLayout;
    top->setSpacing(16);

    // Cover art column
    auto *coverCol = new QVBoxLayout;
    coverCol->setSpacing(8);
    coverPreview_ = new QLabel(this);
    coverPreview_->setObjectName(QStringLiteral("coverBox"));
    coverPreview_->setFixedSize(128, 128);
    coverPreview_->setAlignment(Qt::AlignCenter);
    auto *chooseBtn = new QPushButton(tr("Choose cover…"), this);
    auto *removeBtn = new QPushButton(tr("Remove cover"), this);
    connect(chooseBtn, &QPushButton::clicked, this, &TagEditorDialog::chooseCover);
    connect(removeBtn, &QPushButton::clicked, this, &TagEditorDialog::removeCover);
    coverCol->addWidget(coverPreview_, 0, Qt::AlignHCenter);
    coverCol->addWidget(chooseBtn);
    coverCol->addWidget(removeBtn);
    coverCol->addStretch();
    top->addLayout(coverCol);

    // Fields form
    auto *form = new QFormLayout;
    form->setSpacing(8);

    auto makeField = [&](std::function<QString(const Track &)> getter, bool &dirty) {
        bool mixed = false;
        const QString val = commonString(tracks_, getter, mixed);
        auto *edit = new QLineEdit(this);
        if (mixed) edit->setPlaceholderText(tr("<Mixed>"));
        else edit->setText(val);
        connect(edit, &QLineEdit::textEdited, this, [&dirty] { dirty = true; });
        return edit;
    };

    title_ = makeField([](const Track &t) { return t.title; }, titleDirty_);
    artist_ = makeField([](const Track &t) { return t.artist; }, artistDirty_);
    album_ = makeField([](const Track &t) { return t.album; }, albumDirty_);
    albumArtist_ = makeField([](const Track &t) { return t.albumArtist; }, albumArtistDirty_);
    genre_ = makeField([](const Track &t) { return t.genre; }, genreDirty_);
    year_ = makeField([](const Track &t) { return t.year > 0 ? QString::number(t.year) : QString(); }, yearDirty_);
    trackNo_ = makeField([](const Track &t) { return (t.trackNo % 1000) > 0 ? QString::number(t.trackNo % 1000) : QString(); }, trackNoDirty_);

    form->addRow(tr("Title"), title_);
    form->addRow(tr("Artist"), artist_);
    form->addRow(tr("Album"), album_);
    form->addRow(tr("Album artist"), albumArtist_);
    form->addRow(tr("Genre"), genre_);
    form->addRow(tr("Year"), year_);
    form->addRow(tr("Track #"), trackNo_);
    top->addLayout(form, 1);
    outer->addLayout(top);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"), this);
    auto *save = new QPushButton(tr("Save"), this);
    save->setDefault(true);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    outer->addLayout(buttons);

    if (!tracks_.isEmpty()) updateCoverPreview(coverFor(tracks_.first().path));
}

void TagEditorDialog::updateCoverPreview(const QImage &img)
{
    if (img.isNull()) {
        coverPreview_->setPixmap(QPixmap());
        coverPreview_->setText(QStringLiteral("♪"));
        return;
    }
    const QImage scaled = img.scaled(128, 128, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap pm(128, 128);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(pm.rect(), 8, 8);
    p.setClipPath(path);
    p.drawImage((128 - scaled.width()) / 2, (128 - scaled.height()) / 2, scaled);
    p.end();
    coverPreview_->setPixmap(pm);
}

void TagEditorDialog::chooseCover()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose album cover"), QString(),
                                                      tr("Images (*.jpg *.jpeg *.png)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    coverData_ = f.readAll();
    const QString ext = QFileInfo(path).suffix().toLower();
    coverMime_ = ext == QLatin1String("png") ? QStringLiteral("image/png") : QStringLiteral("image/jpeg");
    setCover_ = true;
    removeCover_ = false;
    QImage img;
    img.loadFromData(coverData_);
    updateCoverPreview(img);
}

void TagEditorDialog::removeCover()
{
    coverData_.clear();
    setCover_ = false;
    removeCover_ = true;
    updateCoverPreview({});
}

TagEdit TagEditorDialog::result() const
{
    TagEdit e;
    if (titleDirty_) { e.setTitle = true; e.title = title_->text().trimmed(); }
    if (artistDirty_) { e.setArtist = true; e.artist = artist_->text().trimmed(); }
    if (albumDirty_) { e.setAlbum = true; e.album = album_->text().trimmed(); }
    if (albumArtistDirty_) { e.setAlbumArtist = true; e.albumArtist = albumArtist_->text().trimmed(); }
    if (genreDirty_) { e.setGenre = true; e.genre = genre_->text().trimmed(); }
    if (yearDirty_) { e.setYear = true; e.year = year_->text().trimmed().toInt(); }
    if (trackNoDirty_) { e.setTrackNo = true; e.trackNo = trackNo_->text().trimmed().toInt(); }
    e.setCover = setCover_;
    e.removeCover = removeCover_;
    e.coverData = coverData_;
    e.coverMime = coverMime_;
    return e;
}

} // namespace Rootnote
