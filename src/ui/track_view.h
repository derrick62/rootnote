#pragma once

#include "library/music_library.h"

#include <QAbstractListModel>
#include <QLabel>
#include <QListView>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QTabBar>

class QMimeData;

namespace Rootnote {

inline const QString rowsMime = QStringLiteral("application/x-rootnote-rows");
inline const QString idsMime = QStringLiteral("application/x-rootnote-ids");

void acceptCopy(QDropEvent *event);
QString formatTime(qint64 milliseconds);
QStringList localPaths(const QMimeData *mime);
QVector<int> draggedIds(const QMimeData *mime);

class TrackModel final : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { TitleRole = Qt::UserRole, ArtistRole, DurationRole, PlayingRole, MissingRole, FavoriteRole, NumberRole, AlbumRole, YearRole };
    void setNumbered(bool on) { numbered_ = on; }

    using QAbstractListModel::QAbstractListModel;
    void setTracks(const QVector<Track> &tracks);
    void setPlayingRow(int row);
    const QVector<Track> &tracks() const { return tracks_; }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : tracks_.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QStringList mimeTypes() const override { return {rowsMime, idsMime}; }
    QMimeData *mimeData(const QModelIndexList &indexes) const override;

private:
    QVector<Track> tracks_;
    QVector<bool> missing_;
    int playing_ = -1;
    bool numbered_ = false;
};

class TrackDelegate final : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {200, dense ? 30 : 48}; }
    bool dense = false;
    bool columns = false; // library mode: album and year when there is room
};

class TrackView final : public QListView {
    Q_OBJECT
public:
    explicit TrackView(QWidget *parent = nullptr);
    void setEditable(bool editable) { editable_ = editable; } // accepts positions and reordering
    void setPlaceholder(const QString &text);

signals:
    void filesDropped(const QStringList &paths, int row);
    void idsDropped(const QVector<int> &ids, int row);
    void rowsMoved(const QVector<int> &rows, int target);

protected:
    void startDrag(Qt::DropActions actions) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    int rowAt(const QPoint &pos) const;
    bool accepts(const QDropEvent *event) const;
    QString placeholder_;
    bool editable_ = true;
    int dropRow_ = -1;
};

// Accepts tracks or files dropped straight onto a playlist tab.
class PlaylistTabs final : public QTabBar {
    Q_OBJECT
public:
    explicit PlaylistTabs(QWidget *parent = nullptr) : QTabBar(parent) { setAcceptDrops(true); }
signals:
    void filesDroppedOnTab(int tab, const QStringList &paths);
    void idsDroppedOnTab(int tab, const QVector<int> &ids);
protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
};

// Keeps the full text and shortens it to whatever width it currently has.
class ElidedLabel final : public QLabel {
    Q_OBJECT
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }
protected:
    void paintEvent(QPaintEvent *) override;
};

// A slider that jumps to the clicked point and supports mouse-wheel stepping.
class SeekSlider final : public QSlider {
    Q_OBJECT
public:
    explicit SeekSlider(QWidget *parent = nullptr) : QSlider(Qt::Horizontal, parent) {}
    int wheelStep = 0;
signals:
    void wheelStepped(int newValue);
protected:
    void mousePressEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
};

} // namespace Rootnote
