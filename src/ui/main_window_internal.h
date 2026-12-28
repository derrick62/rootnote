#pragma once

// Small helpers shared by the MainWindow source files. Not a public header.

#include "ui/main_window.h"
#ifdef ROOTNOTE_HAS_MPRIS
#include "platform/mpris.h"
#endif
#ifdef ROOTNOTE_HAS_WIN_MEDIA_KEYS
#include "platform/media_keys_win.h"
#endif
#include "platform/scrobbler.h"
#include "ui/convert_dialog.h"
#include "ui/equalizer_dialog.h"
#include "ui/lyrics_view.h"
#include "ui/settings_dialog.h"
#include "ui/smart_playlist_dialog.h"
#include "ui/tag_editor_dialog.h"
#include "ui/theme.h"
#include "ui/track_banner.h"
#include "ui/track_view.h"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QWidgetAction>
#include <QGridLayout>
#include <QColorDialog>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QThread>
#include <QUrl>
#include <QDirIterator>
#include <QFileSystemWatcher>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QScreen>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QRandomGenerator>
#include <QTimer>
#include <QSettings>
#include <QScrollBar>
#include <QShortcut>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace Rootnote {


inline constexpr int artSize = 112;
inline constexpr int queueWidth = 240;
inline constexpr int sidePanelsNeed = 1240; // below this, only one side panel fits

inline QToolButton *button(Theme::Glyph glyph, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setProperty("glyph", int(glyph)); // so a theme change can redraw it
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}

inline QToolButton *textButton(const QString &label, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setText(label);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}

inline QLabel *label(const QString &name, QWidget *parent)
{
    auto *l = new QLabel(parent);
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText); // song tags must never be read as markup
    return l;
}

// Asking the disk about every track on every keystroke stalls large libraries,
// so an answer is reused for a few seconds.
inline QHash<QString, QPair<qint64, bool>> &existsCache()
{
    static QHash<QString, QPair<qint64, bool>> cache;
    return cache;
}

inline bool fileExists(const QString &path)
{
    static QElapsedTimer clock = [] { QElapsedTimer t; t.start(); return t; }();
    const qint64 now = clock.elapsed();
    const auto it = existsCache().constFind(path);
    if (it != existsCache().constEnd() && now - it->first < 3000) return it->second;
    const bool found = QFileInfo::exists(path);
    existsCache().insert(path, {now, found});
    return found;
}

inline QVector<int> idsOf(const QVector<Track> &tracks)
{
    QVector<int> ids;
    for (const Track &t : tracks) ids << t.id;
    return ids;
}

inline QRect clampRectToScreen(QRect r, const QWidget *ref = nullptr)
{
    QScreen *scr = QGuiApplication::screenAt(r.center());
    if (!scr && ref && ref->screen()) scr = ref->screen();
    if (!scr) scr = QGuiApplication::primaryScreen();
    if (!scr) return r;
    const QRect area = scr->availableGeometry();
    r.setWidth(qMin(r.width(), area.width()));
    r.setHeight(qMin(r.height(), area.height()));
    if (r.right() > area.right()) r.moveRight(area.right());
    if (r.bottom() > area.bottom()) r.moveBottom(area.bottom());
    if (r.left() < area.left()) r.moveLeft(area.left());
    if (r.top() < area.top()) r.moveTop(area.top());
    return r;
}

inline QString groupOf(const Track &t, int source)
{
    switch (source) {
    case 2: return t.artist.toCaseFolded();
    // Without an album artist tag, the folder keeps a compilation together.
    case 3: return (t.albumArtist.isEmpty() ? QFileInfo(t.path).absolutePath() : t.albumArtist.toCaseFolded())
                   + QLatin1Char('\n') + t.album.toCaseFolded();
    case 4: return t.genre.isEmpty() ? QStringLiteral("unknown genre") : t.genre.toCaseFolded();
    case 5: return QFileInfo(t.path).absolutePath();
    }
    return {};
}

inline QPixmap softened(const QPixmap &source, int radius)
{
    QPixmap out(source.size());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(out.rect(), radius, radius);
    p.setClipPath(shape);
    p.drawPixmap(0, 0, source);
    return out;
}

// Artists are round and albums square, so the two grids read differently.
inline QPixmap rounded(const QPixmap &source)
{
    QPixmap out(source.size());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath circle;
    circle.addEllipse(out.rect());
    p.setClipPath(circle);
    p.drawPixmap(0, 0, source);
    return out;
}

} // namespace Rootnote
