#include "ui/track_view.h"
#include "ui/theme.h"

#include <QDrag>
#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStylePainter>
#include <QWheelEvent>
#include <QUrl>

#include <algorithm>

namespace Rootnote {

void acceptCopy(QDropEvent *event)
{
    // Never "move": a file manager may delete the originals after a move.
    event->setDropAction(Qt::CopyAction);
    event->accept();
}

QString formatTime(qint64 milliseconds)
{
    const qint64 s = milliseconds / 1000;
    if (s >= 3600)
        return QStringLiteral("%1 h %2 min").arg(s / 3600).arg(s % 3600 / 60);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

QStringList localPaths(const QMimeData *mime)
{
    QStringList paths;
    for (const QUrl &url : mime->urls())
        if (url.isLocalFile()) paths << url.toLocalFile();
    return paths;
}

QVector<int> draggedIds(const QMimeData *mime)
{
    QVector<int> ids;
    for (const QByteArray &part : mime->data(idsMime).split(','))
        if (!part.isEmpty()) ids << part.toInt();
    return ids;
}

void TrackModel::setTracks(const QVector<Track> &tracks)
{
    beginResetModel();
    tracks_ = tracks;
    missing_.clear();
    for (const Track &t : tracks_) missing_ << !QFileInfo::exists(t.path);
    playing_ = -1;
    endResetModel();
}

void TrackModel::setPlayingRow(int row)
{
    playing_ = row;
    if (!tracks_.isEmpty()) emit dataChanged(index(0), index(tracks_.size() - 1));
}

QVariant TrackModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= tracks_.size()) return {};
    const Track &t = tracks_.at(index.row());
    switch (role) {
    case NumberRole: return numbered_ && t.trackNo % 1000 ? t.trackNo % 1000 : index.row() + 1;
    case Qt::DisplayRole:
    case TitleRole: return t.title;
    case ArtistRole: return t.artist;
    case DurationRole: return t.durationSeconds > 0 ? formatTime(t.durationSeconds * 1000LL) : QStringLiteral("--:--");
    case PlayingRole: return index.row() == playing_;
    case MissingRole: return missing_.at(index.row());
    case FavoriteRole: return t.favorite;
    case AlbumRole: return t.album == QStringLiteral("Unknown album") ? QString() : t.album;
    case YearRole: return t.year > 0 ? QString::number(t.year) : QString();
    case Qt::ToolTipRole:
        return missing_.at(index.row()) ? tr("File not found: %1").arg(t.path)
                                        : QStringLiteral("%1\n%2 · %3").arg(t.title, t.artist, t.album);
    }
    return {};
}

Qt::ItemFlags TrackModel::flags(const QModelIndex &index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

QMimeData *TrackModel::mimeData(const QModelIndexList &indexes) const
{
    QVector<int> rows;
    for (const QModelIndex &i : indexes) rows << i.row();
    std::sort(rows.begin(), rows.end());
    QByteArray rowData, idData;
    for (int row : rows) {
        rowData += QByteArray::number(row) + ',';
        idData += QByteArray::number(tracks_.at(row).id) + ',';
    }
    auto *mime = new QMimeData;
    mime->setData(rowsMime, rowData);
    mime->setData(idsMime, idData);
    return mime;
}

void TrackDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    p->save();
    const QRect r = option.rect;
    const bool playing = index.data(TrackModel::PlayingRole).toBool();
    const bool selected = option.state & QStyle::State_Selected;
    const bool missing = index.data(TrackModel::MissingRole).toBool();

    // Playing, selected and hover each look different.
    p->setRenderHint(QPainter::Antialiasing, true);
    const QRectF rowRect = QRectF(r).adjusted(4, 1, -4, -1);
    if (playing || selected || (option.state & QStyle::State_MouseOver)) {
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(playing ? Theme::PlayingRow : selected ? Theme::Raised : Theme::Surface));
        p->drawRoundedRect(rowRect, 6, 6);
    }
    if (selected) {
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(Theme::Accent));
        p->drawRoundedRect(QRectF(rowRect.left() + 1, rowRect.top() + 5, 3, rowRect.height() - 10), 1.5, 1.5);
    }

    const QColor main(missing ? Theme::Muted : playing ? Theme::Highlight : Theme::Text);
    const QColor side(missing ? Theme::Muted : Theme::Secondary);

    const QRect number(r.left() + 8, r.top(), 34, r.height());
    p->setPen(playing ? QColor(Theme::Highlight) : QColor(Theme::Muted));
    if (playing) Theme::icon(Theme::Glyph::Play, Theme::Highlight).paint(p, number.adjusted(12, 8, 0, -8));
    else p->drawText(number, Qt::AlignVCenter | Qt::AlignRight, index.data(TrackModel::NumberRole).toString());

    const QRect time(r.right() - 62, r.top(), 52, r.height());
    p->setPen(side);
    p->drawText(time, Qt::AlignVCenter | Qt::AlignRight, index.data(TrackModel::DurationRole).toString());

    QRect body(number.right() + 10, r.top(), time.left() - number.right() - 20, r.height());
    if (columns && r.width() >= 640) {
        const QRect year(time.left() - 66, r.top(), 46, r.height());
        const int albumWidth = (year.left() - body.left()) * 45 / 100;
        const QRect album(year.left() - albumWidth - 12, r.top(), albumWidth, r.height());
        p->setPen(side);
        p->drawText(album, Qt::AlignVCenter,
                    p->fontMetrics().elidedText(index.data(TrackModel::AlbumRole).toString(), Qt::ElideRight, album.width()));
        p->drawText(year, Qt::AlignVCenter | Qt::AlignRight, index.data(TrackModel::YearRole).toString());
        body.setRight(album.left() - 16);
    }
    QString title = index.data(TrackModel::TitleRole).toString();
    if (index.data(TrackModel::FavoriteRole).toBool()) title.prepend(QStringLiteral("★ "));
    if (dense) {
        const int split = body.width() * 6 / 10;
        p->setPen(main);
        p->drawText(body.adjusted(0, 0, split - body.width(), 0), Qt::AlignVCenter,
                    p->fontMetrics().elidedText(title, Qt::ElideRight, split - 8));
        p->setPen(side);
        p->drawText(body.adjusted(split, 0, 0, 0), Qt::AlignVCenter,
                    p->fontMetrics().elidedText(index.data(TrackModel::ArtistRole).toString(), Qt::ElideRight, body.width() - split));
        p->restore();
        return;
    }
    const int half = body.height() / 2;
    p->setPen(main);
    p->drawText(body.adjusted(0, 3, 0, -half), Qt::AlignVCenter,
                p->fontMetrics().elidedText(title, Qt::ElideRight, body.width()));
    p->setPen(side);
    p->drawText(body.adjusted(0, half, 0, -3), Qt::AlignVCenter,
                p->fontMetrics().elidedText(index.data(TrackModel::ArtistRole).toString(), Qt::ElideRight, body.width()));
    p->restore();
}

TrackView::TrackView(QWidget *parent) : QListView(parent)
{
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setDragEnabled(true);
    setAcceptDrops(true);
    setUniformItemSizes(true);
    setMouseTracking(true);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setItemDelegate(new TrackDelegate(this));
}

void TrackView::setPlaceholder(const QString &text)
{
    placeholder_ = text;
    viewport()->update();
}

void TrackView::startDrag(Qt::DropActions)
{
    const QModelIndexList selected = selectionModel()->selectedIndexes();
    if (selected.isEmpty()) return;
    auto *drag = new QDrag(this);
    drag->setMimeData(model()->mimeData(selected));
    drag->exec(Qt::CopyAction); // the window decides what a drop means
}

bool TrackView::accepts(const QDropEvent *event) const
{
    const QMimeData *mime = event->mimeData();
    if (mime->hasUrls()) return true;
    return editable_ && mime->hasFormat(idsMime);
}

void TrackView::dragEnterEvent(QDragEnterEvent *event)
{
    if (accepts(event)) acceptCopy(event);
}

int TrackView::rowAt(const QPoint &pos) const
{
    const QModelIndex i = indexAt(pos);
    if (!i.isValid()) return model()->rowCount();
    return pos.y() > visualRect(i).center().y() ? i.row() + 1 : i.row();
}

void TrackView::dragMoveEvent(QDragMoveEvent *event)
{
    if (!accepts(event)) return;
    dropRow_ = editable_ ? rowAt(event->position().toPoint()) : -1;
    acceptCopy(event);
    viewport()->update();
}

void TrackView::dragLeaveEvent(QDragLeaveEvent *)
{
    dropRow_ = -1;
    viewport()->update();
}

void TrackView::dropEvent(QDropEvent *event)
{
    const int row = editable_ ? rowAt(event->position().toPoint()) : -1;
    dropRow_ = -1;
    viewport()->update();
    if (!accepts(event)) return;
    acceptCopy(event);
    if (event->source() == this && event->mimeData()->hasFormat(rowsMime)) {
        QVector<int> rows;
        for (const QByteArray &part : event->mimeData()->data(rowsMime).split(','))
            if (!part.isEmpty()) rows << part.toInt();
        emit rowsMoved(rows, row);
    } else if (event->mimeData()->hasUrls()) {
        emit filesDropped(localPaths(event->mimeData()), row);
    } else {
        emit idsDropped(draggedIds(event->mimeData()), row);
    }
}

void TrackView::paintEvent(QPaintEvent *event)
{
    QListView::paintEvent(event);
    QPainter p(viewport());
    if (model() && model()->rowCount() == 0) {
        p.setPen(QColor(Theme::Secondary));
        p.drawText(viewport()->rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, placeholder_);
    }
    if (dropRow_ >= 0) {
        int y = 0;
        if (model()->rowCount() > 0) {
            y = dropRow_ < model()->rowCount() ? visualRect(model()->index(dropRow_, 0)).top()
                                               : visualRect(model()->index(dropRow_ - 1, 0)).bottom();
        }
        p.fillRect(0, qMax(0, y - 1), viewport()->width(), 2, QColor(Theme::Accent));
    }
}

void PlaylistTabs::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls() || event->mimeData()->hasFormat(idsMime)) acceptCopy(event);
}

void PlaylistTabs::dragMoveEvent(QDragMoveEvent *event)
{
    if (tabAt(event->position().toPoint()) >= 0) acceptCopy(event);
    else event->ignore();
}

void PlaylistTabs::dropEvent(QDropEvent *event)
{
    const int tab = tabAt(event->position().toPoint());
    if (tab < 0) return;
    acceptCopy(event);
    if (event->mimeData()->hasUrls()) emit filesDroppedOnTab(tab, localPaths(event->mimeData()));
    else emit idsDroppedOnTab(tab, draggedIds(event->mimeData()));
}

void ElidedLabel::paintEvent(QPaintEvent *)
{
    QStylePainter p(this);
    p.drawItemText(contentsRect(), Qt::AlignLeft | Qt::AlignVCenter, palette(), isEnabled(),
                   fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()), foregroundRole());
}

void SeekSlider::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        setValue(QStyle::sliderValueFromPosition(minimum(), maximum(), int(event->position().x()), width()));
    }
    QSlider::mousePressEvent(event); // the handle is now under the cursor, so dragging works
}

void SeekSlider::wheelEvent(QWheelEvent *event)
{
    if (wheelStep > 0 && maximum() > minimum()) {
        const int delta = event->angleDelta().y();
        if (delta != 0) {
            const int next = qBound(minimum(), value() + (delta > 0 ? wheelStep : -wheelStep), maximum());
            setValue(next);
            emit wheelStepped(next);
            event->accept();
            return;
        }
    }
    QSlider::wheelEvent(event);
}

} // namespace Rootnote
