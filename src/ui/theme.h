#pragma once

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QString>

// Tokens from docs/visual-system.md. Add new colours here, nowhere else.
namespace Rootnote::Theme {

inline const QString Background = QStringLiteral("#0e1015");
inline const QString Surface    = QStringLiteral("#171a22");
inline const QString Playlist   = QStringLiteral("#1d212b");
inline const QString Raised     = QStringLiteral("#272d3a");
inline const QString Divider    = QStringLiteral("#303746");
inline const QString Accent     = QStringLiteral("#8b7cff");
inline const QString Highlight  = QStringLiteral("#a99eff");
inline const QString Text       = QStringLiteral("#f4f5f8");
inline const QString Secondary  = QStringLiteral("#a5adbd");
inline const QString Muted      = QStringLiteral("#6f7889");
inline const QString PlayingRow = QStringLiteral("#302b55");

enum class Glyph { Play, Pause, Previous, Next, Shuffle, Repeat, RepeatOne, Menu };

// Drawn in code so controls look the same whatever fonts are installed.
inline QIcon icon(Glyph glyph, const QString &color)
{
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor c(color);
    const QPen line(c, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    auto triangle = [&](QPointF a, QPointF b, QPointF d) {
        QPainterPath path(a);
        path.lineTo(b);
        path.lineTo(d);
        path.closeSubpath();
        p.fillPath(path, c);
    };
    switch (glyph) {
    case Glyph::Play: triangle({20, 12}, {52, 32}, {20, 52}); break;
    case Glyph::Pause:
        p.fillRect(QRectF(18, 14, 10, 36), c);
        p.fillRect(QRectF(36, 14, 10, 36), c);
        break;
    case Glyph::Previous:
        p.fillRect(QRectF(12, 16, 7, 32), c);
        triangle({52, 16}, {22, 32}, {52, 48});
        break;
    case Glyph::Next:
        triangle({12, 16}, {42, 32}, {12, 48});
        p.fillRect(QRectF(45, 16, 7, 32), c);
        break;
    case Glyph::Shuffle:
        p.setPen(line);
        p.drawLine(10, 20, 22, 20); p.drawLine(22, 20, 40, 44); p.drawLine(40, 44, 52, 44);
        p.drawLine(10, 44, 22, 44); p.drawLine(22, 44, 40, 20); p.drawLine(40, 20, 52, 20);
        triangle({48, 12}, {60, 20}, {48, 28});
        triangle({48, 36}, {60, 44}, {48, 52});
        break;
    case Glyph::Repeat:
    case Glyph::RepeatOne:
        p.setPen(line);
        p.drawRoundedRect(QRectF(10, 18, 44, 28), 12, 12);
        triangle({28, 9}, {42, 18}, {28, 27});
        if (glyph == Glyph::RepeatOne) {
            QFont f = p.font();
            f.setPixelSize(22);
            f.setBold(true);
            p.setFont(f);
            p.drawText(QRectF(10, 20, 44, 26), Qt::AlignCenter, QStringLiteral("1"));
        }
        break;
    case Glyph::Menu:
        p.setPen(line);
        for (int y : {18, 32, 46}) p.drawLine(14, y, 50, y);
        break;
    }
    p.end();
    return QIcon(pixmap);
}

inline QString styleSheet()
{
    QString s = QStringLiteral(
        "QMainWindow,QDialog{background:@bg}"
        "QWidget{color:@text}"
        "QLabel{background:transparent}"
        "#header,#footer{background:@surface}"
        "#header{border-bottom:1px solid @divider}"
        "#footer{border-top:1px solid @divider}"
        "#title{font-size:16px;font-weight:600}"
        "#subtitle,#time,#summary{color:@secondary}"
        "#status{color:@muted}"
        "#artwork{background:@raised;color:@highlight;border-radius:8px;font-size:36px}"
        "QLineEdit{background:@bg;border:1px solid @divider;border-radius:6px;padding:5px}"
        "QLineEdit:focus{border-color:@accent}"
        "QToolButton,QPushButton{background:transparent;border:0;border-radius:6px;padding:5px 9px}"
        "QToolButton:hover,QPushButton:hover{background:@raised}"
        "QToolButton:checked,QPushButton:checked{background:@playing;color:@highlight}"
        "QToolButton:disabled{color:@muted}"
        "QToolButton::menu-indicator{image:none}"
        "#play{background:@accent;border-radius:18px}"
        "#play:hover{background:@highlight}"
        "QListView{background:@playlist;border:0;outline:0}"
        "#sidebar,#groups,#queuePanel{background:@surface}"
        "#sidebar::item,#groups::item{padding:7px 10px;border-radius:5px}"
        "#sidebar::item:selected,#groups::item:selected{background:@playing;color:@highlight}"
        "#queue{background:@surface}"
        "#queue::item{padding:6px}"
        "#queue::item:selected{background:@raised}"
        "QTabBar::tab{background:@surface;color:@secondary;padding:7px 14px;border:0;border-bottom:2px solid transparent}"
        "QTabBar::tab:selected{color:@text;border-bottom:2px solid @accent}"
        "QMenu{background:@raised;border:1px solid @divider;padding:4px}"
        "QMenu::item{padding:6px 22px;border-radius:4px}"
        "QMenu::item:selected{background:@playing}"
        "QSlider{background:transparent}"
        "QSlider::groove:horizontal{background:@divider;height:4px;border-radius:2px}"
        "QSlider::sub-page:horizontal{background:@accent;border-radius:2px}"
        "QSlider::handle:horizontal{background:@highlight;width:12px;height:12px;margin:-4px 0;border-radius:6px}"
        "QScrollBar:vertical{background:transparent;width:8px}"
        "QScrollBar::handle:vertical{background:@divider;border-radius:4px;min-height:24px}"
        "QScrollBar::add-line,QScrollBar::sub-line{height:0}");
    const QList<QPair<QString, QString>> tokens = {
        {"@bg", Background}, {"@surface", Surface}, {"@playlist", Playlist}, {"@playing", PlayingRow},
        {"@raised", Raised}, {"@divider", Divider}, {"@accent", Accent}, {"@highlight", Highlight},
        {"@text", Text}, {"@secondary", Secondary}, {"@muted", Muted}};
    for (const auto &t : tokens) s.replace(t.first, t.second);
    return s;
}

} // namespace Rootnote::Theme
