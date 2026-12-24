#pragma once

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QString>
#include <QVector>
#include <cmath>

// Tokens from docs/visual-system.md. Add new colours here, nowhere else.
namespace Rootnote::Theme {

inline QString Background, Surface, Playlist, Raised, Divider, Accent, Highlight, Text, Secondary,
    Muted, PlayingRow, OnAccent;

struct Palette {
    const char *name;
    // background, surface, playlist, raised, divider, accent, highlight,
    // text, secondary, muted, playing row, text on accent
    const char *c[12];
};

// To add a theme, add one row. It appears in the picker automatically.
inline const QVector<Palette> &palettes()
{
    static const QVector<Palette> all = {
        {"Copper",    {"#121110", "#1a1817", "#151413", "#262321", "#34302d", "#d08a5a", "#eaa878", "#f2ede8", "#b0a69d", "#7a716a", "#332519", "#17100b"}},
        {"Verdigris", {"#0f1415", "#151c1d", "#111718", "#1f292a", "#2a3738", "#3fb8a0", "#72d5c1", "#e8efed", "#9db0ad", "#687b78", "#17322e", "#0a1413"}},
        {"Graphite",  {"#111214", "#18191c", "#141518", "#24262a", "#313338", "#e3b341", "#f2cb6b", "#eeeff1", "#a9adb4", "#72767e", "#332c17", "#171204"}},
        {"Ocean",     {"#0c1218", "#121a23", "#0f161e", "#1b2734", "#263546", "#3d9be9", "#77bdf5", "#e9f0f7", "#9fb0c2", "#697a8d", "#13304a", "#04111d"}},
        {"Forest",    {"#101310", "#171b17", "#131713", "#222922", "#2f382f", "#8fb85a", "#aed07c", "#ecefe8", "#a7b09f", "#72796b", "#26331a", "#10160a"}},
        {"Rose",      {"#151013", "#1d161a", "#181216", "#2a2025", "#3a2d34", "#e0708f", "#f098b0", "#f4ecef", "#b7a5ac", "#806f76", "#3a1d27", "#1d080e"}},
        {"Violet",    {"#0e1015", "#171a22", "#1d212b", "#272d3a", "#303746", "#8b7cff", "#a99eff", "#f4f5f8", "#a5adbd", "#6f7889", "#302b55", "#0e1015"}},
        {"Paper",     {"#f6f3ee", "#efebe4", "#fbf9f6", "#e4ded4", "#d8d1c5", "#b5432a", "#9c3520", "#221f1b", "#5d574e", "#8b847a", "#f3ded6", "#ffffff"}},
        {"Daylight",  {"#f4f6f8", "#eaeef2", "#ffffff", "#dde3ea", "#cfd6df", "#1668c7", "#0f55a6", "#17202a", "#4f5c6b", "#7d8896", "#dcebfa", "#ffffff"}}};
    return all;
}

inline double luminance(const QColor &c)
{
    auto channel = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

inline double contrast(const QColor &a, const QColor &b)
{
    const double x = luminance(a) + 0.05, y = luminance(b) + 0.05;
    return x > y ? x / y : y / x;
}

// accent is optional: the person's own colour on top of the chosen theme.
inline void use(const QString &name, const QString &accent = QString())
{
    const Palette *chosen = &palettes().first();
    for (const Palette &p : palettes())
        if (name == QLatin1String(p.name)) chosen = &p;
    QString *slot[] = {&Background, &Surface, &Playlist, &Raised, &Divider, &Accent,
                       &Highlight, &Text, &Secondary, &Muted, &PlayingRow, &OnAccent};
    for (int i = 0; i < 12; ++i) *slot[i] = QString::fromLatin1(chosen->c[i]);

    const QColor own(accent);
    if (!own.isValid()) return;
    const QColor base(Playlist);
    const QColor row((own.red() + 4 * base.red()) / 5, (own.green() + 4 * base.green()) / 5,
                     (own.blue() + 4 * base.blue()) / 5);
    // Nudge the text version of the colour until it is readable.
    const bool dark = luminance(base) < 0.4;
    QColor readable = own;
    for (int i = 0; i < 40 && contrast(readable, row) < 4.5; ++i) {
        int hue, saturation, lightness;
        readable.getHsl(&hue, &saturation, &lightness);
        readable.setHsl(hue, saturation, qBound(0, lightness + (dark ? 6 : -6), 255));
    }
    Accent = own.name();
    Highlight = readable.name();
    PlayingRow = row.name();
    OnAccent = contrast(own, Qt::white) > contrast(own, Qt::black) ? QStringLiteral("#ffffff")
                                                                   : QStringLiteral("#000000");
}

inline QIcon swatch(const Palette &p)
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(p.c[4]), 2));
    painter.setBrush(QColor(p.c[1]));
    painter.drawRoundedRect(QRectF(1, 1, 46, 46), 6, 6);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(p.c[5]));
    painter.drawRoundedRect(QRectF(8, 28, 32, 12), 3, 3);
    painter.setBrush(QColor(p.c[7]));
    painter.drawRoundedRect(QRectF(8, 10, 24, 5), 2, 2);
    return QIcon(pixmap);
}

enum class Glyph {
    Play, Pause, Previous, Next, Shuffle, Repeat, RepeatOne,
    Menu, Palette, Collapse, Expand, Library, Lyrics,
    Volume, VolumeMuted, Refresh,
    Minimize, Maximize, Restore, Close
};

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
    case Glyph::Library:
        for (const QPointF &at : {QPointF(12, 12), QPointF(36, 12), QPointF(12, 36), QPointF(36, 36)})
            p.fillRect(QRectF(at, QSizeF(16, 16)), c);
        break;
    case Glyph::Lyrics:
        p.setPen(line);
        p.drawLine(14, 18, 50, 18);
        p.drawLine(14, 32, 42, 32);
        p.drawLine(14, 46, 34, 46);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(46, 46), 5, 4);
        break;
    case Glyph::Volume:
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRect(QRectF(10, 24, 10, 16));
        triangle({18, 24}, {34, 14}, {34, 50});
        triangle({18, 24}, {18, 40}, {34, 50});
        p.setPen(line);
        p.drawArc(QRectF(32, 20, 14, 24), -60 * 16, 120 * 16);
        p.drawArc(QRectF(36, 12, 20, 40), -60 * 16, 120 * 16);
        break;
    case Glyph::VolumeMuted:
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRect(QRectF(10, 24, 10, 16));
        triangle({18, 24}, {34, 14}, {34, 50});
        triangle({18, 24}, {18, 40}, {34, 50});
        p.setPen(line);
        p.drawLine(42, 24, 54, 40);
        p.drawLine(54, 24, 42, 40);
        break;
    case Glyph::Refresh:
        p.setPen(line);
        p.drawArc(QRectF(13, 13, 38, 38), 35 * 16, 290 * 16);
        triangle({45, 11}, {55, 24}, {39, 25});
        break;
    case Glyph::Palette:
        p.setPen(line);
        p.drawEllipse(QRectF(10, 10, 44, 44));
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        for (const QPointF &dot : {QPointF(24, 24), QPointF(40, 24), QPointF(22, 40)}) p.drawEllipse(dot, 4, 4);
        break;
    case Glyph::Collapse:
        p.setPen(line);
        p.drawLine(18, 40, 32, 24); p.drawLine(32, 24, 46, 40);
        break;
    case Glyph::Expand:
        p.setPen(line);
        p.drawLine(18, 24, 32, 40); p.drawLine(32, 40, 46, 24);
        break;
    case Glyph::Menu:
        p.setPen(line);
        for (int y : {18, 32, 46}) p.drawLine(14, y, 50, y);
        break;
    case Glyph::Minimize:
        p.setPen(line);
        p.drawLine(16, 36, 48, 36);
        break;
    case Glyph::Maximize:
        p.setPen(line);
        p.drawRoundedRect(QRectF(16, 16, 32, 32), 4, 4);
        break;
    case Glyph::Restore:
        p.setPen(line);
        p.drawRoundedRect(QRectF(14, 22, 26, 26), 4, 4);
        p.drawLine(24, 16, 46, 16);
        p.drawLine(46, 16, 46, 38);
        break;
    case Glyph::Close:
        p.setPen(line);
        p.drawLine(18, 18, 46, 46);
        p.drawLine(46, 18, 18, 46);
        break;
    }
    p.end();
    return QIcon(pixmap);
}

inline QPixmap appLogo(int size, qreal ratio = 1.0)
{
    const QIcon themed = QIcon::fromTheme(QStringLiteral("rootnote"));
    if (!themed.isNull()) {
        const QPixmap pm = themed.pixmap(QSize(size, size), ratio);
        if (!pm.isNull()) return pm;
    }
    const int px = qMax(1, int(std::round(size * ratio)));
    QPixmap pixmap(px, px);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(px / 128.0, px / 128.0);
    QLinearGradient bg(0, 0, 128, 128);
    bg.setColorAt(0, QColor(QStringLiteral("#242938")));
    bg.setColorAt(1, QColor(QStringLiteral("#0e1015")));
    p.setPen(QPen(QColor(QStringLiteral("#303746")), 3));
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(4, 4, 120, 120), 28, 28);

    QLinearGradient note(0, 0, 128, 128);
    note.setColorAt(0, QColor(QStringLiteral("#a99eff")));
    note.setColorAt(1, QColor(QStringLiteral("#8b7cff")));
    p.setPen(Qt::NoPen);
    p.setBrush(note);
    p.drawEllipse(QRectF(29, 67, 39, 33));
    p.drawEllipse(QRectF(63.5, 60.5, 39, 33));
    p.drawRect(QRectF(59, 26, 9, 57));
    p.drawRect(QRectF(93.5, 36.8, 9, 40.2));
    QPainterPath beam;
    beam.moveTo(59, 26);
    beam.lineTo(102.5, 36.8);
    beam.lineTo(102.5, 50.8);
    beam.lineTo(59, 40);
    beam.closeSubpath();
    p.drawPath(beam);
    p.end();
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

inline QString styleSheet()
{
    QString s = QStringLiteral(
        "QMainWindow{background:transparent}"
        "QDialog{background:@bg}"
        "QWidget{color:@text}"
        "QLabel{background:transparent}"
        "#shell{background:@bg;border:1px solid @divider;border-radius:10px}"
        "#shell[maximized=\"true\"]{border:0;border-radius:0}"
        "#titleBar{background:@surface;border-top-left-radius:9px;border-top-right-radius:9px}"
        "#titleBar[maximized=\"true\"]{border-radius:0}"
        "#winTitle{color:@secondary;font-size:12px;font-weight:600}"
        "#winBtn,#winClose{background:transparent;border:0;border-radius:6px;padding:4px 8px}"
        "#winBtn:hover{background:@raised}"
        "#winClose:hover{background:#c94a4a}"
        "#header,#footer{background:@surface}"
        "#header{border-bottom:1px solid @divider}"
        "#header[collapsed=\"true\"]{border-bottom:0;border-bottom-left-radius:9px;border-bottom-right-radius:9px}"
        "#header[collapsed=\"true\"][maximized=\"true\"]{border-radius:0}"
        "#footer{border-top:1px solid @divider}"
        "#title{font-size:16px;font-weight:600}"
        "#subtitle,#time,#summary{color:@secondary}"
        "#status{color:@muted;padding:3px 12px}"
        "#sidePanel{background:@surface}"
        "#artwork{background:@raised;color:@highlight;border-radius:8px;font-size:36px}"
        "QLineEdit{background:@bg;border:1px solid @divider;border-radius:6px;padding:5px 8px}"
        "QLineEdit:focus{border-color:@accent}"
        "QComboBox{background:@raised;border:1px solid @divider;border-radius:6px;padding:4px 8px}"
        "QToolButton,QPushButton{background:transparent;border:0;border-radius:6px;padding:5px 9px}"
        "QToolButton:hover,QPushButton:hover{background:@raised}"
        "QToolButton:checked,QPushButton:checked{background:@playing;color:@highlight}"
        "QToolButton:disabled{color:@muted}"
        "QToolButton::menu-indicator{image:none}"
        "#play{background:@accent;border-radius:8px}"
        "#play:hover{background:@highlight}"
        "QListView{background:@playlist;border:0;outline:0}"
        "#sidebar,#groups,#queuePanel,#lyricsPanel,#viewBar{background:@surface}"
        "#albums{background:@playlist;padding:8px}"
        "#albums::item{border-radius:8px;padding:6px}"
        "#albums::item:hover{background:@raised}"
        "#albums::item:selected{background:@playing;color:@highlight}"
        "#viewTitle{font-size:15px;font-weight:600}"
        "#sidebar::item,#groups::item{padding:7px 10px;border-radius:6px}"
        "#sidebar::item:selected,#groups::item:selected{background:@playing;color:@highlight}"
        "#queue,#lyricsList{background:@surface}"
        "#queue::item,#lyricsList::item{padding:6px;border-radius:6px}"
        "#queue::item:selected{background:@raised}"
        "QTabBar::tab{background:@surface;color:@secondary;padding:7px 14px;border:0;border-bottom:2px solid transparent}"
        "QTabBar::tab:selected{color:@text;border-bottom:2px solid @accent}"
        "QMenu{background:@raised;border:1px solid @divider;border-radius:8px;padding:4px}"
        "QMenu::item{padding:6px 22px;border-radius:5px}"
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
        {"@onaccent", OnAccent}, {"@text", Text}, {"@secondary", Secondary}, {"@muted", Muted}};
    for (const auto &t : tokens) s.replace(t.first, t.second);
    return s;
}

} // namespace Rootnote::Theme
