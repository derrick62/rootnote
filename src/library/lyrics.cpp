#include "library/lyrics.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

#include <algorithm>
#include <taglib/fileref.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4file.h>
#include <taglib/mpegfile.h>
#include <taglib/tpropertymap.h>
#include <taglib/unsynchronizedlyricsframe.h>

namespace Rootnote {
namespace {

struct TagLibPath {
#ifdef Q_OS_WIN
    std::wstring w;
    explicit TagLibPath(const QString &p) : w(QDir::toNativeSeparators(p).toStdWString()) {}
    operator TagLib::FileName() const { return TagLib::FileName(w.c_str()); }
#else
    QByteArray b;
    explicit TagLibPath(const QString &p) : b(QFile::encodeName(p)) {}
    operator TagLib::FileName() const { return b.constData(); }
#endif
};

QString readUtf8File(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    QTextStream in(&f);
    in.setEncoding(QStringConverter::Utf8);
    QString s = in.readAll();
    if (s.startsWith(QChar(0xFEFF))) s.remove(0, 1);
    return s;
}

QString cachedLyricsBase(const QString &audioPath)
{
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(audioPath.toUtf8(), QCryptographicHash::Sha1).toHex());
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/lyrics/") + hash;
}

} // namespace

LyricsData parseLrc(const QString &content)
{
    LyricsData out;
    out.rawText = content;
    if (content.trimmed().compare(QStringLiteral("[Instrumental]"), Qt::CaseInsensitive) == 0) {
        out.instrumental = true;
        out.sourceLabel = QStringLiteral("Instrumental");
        return out;
    }

    static const QRegularExpression tsRe(QStringLiteral("\\[(\\d{1,3}):(\\d{2})(?:[.:](\\d{1,3}))?\\]"));
    static const QRegularExpression offsetRe(QStringLiteral("^\\s*\\[offset:([+-]?\\d+)\\]\\s*$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression metaRe(QStringLiteral("^\\s*\\[[a-zA-Z]+:.*\\]\\s*$"));

    const QStringList rawLines = content.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    QStringList plainFallback;
    for (const QString &raw : rawLines) {
        const QRegularExpressionMatch om = offsetRe.match(raw);
        if (om.hasMatch()) {
            out.offsetMs = om.captured(1).toInt();
            continue;
        }
        if (metaRe.match(raw).hasMatch()) continue;
        QVector<qint64> stamps;
        auto it = tsRe.globalMatch(raw);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const qint64 min = m.captured(1).toLongLong();
            const qint64 sec = m.captured(2).toLongLong();
            const QString frac = m.captured(3);
            qint64 ms = 0;
            if (frac.size() == 1) ms = frac.toLongLong() * 100;
            else if (frac.size() == 2) ms = frac.toLongLong() * 10;
            else if (frac.size() >= 3) ms = frac.left(3).toLongLong();
            stamps << (min * 60000 + sec * 1000 + ms);
        }
        if (!stamps.isEmpty()) {
            QString lyric = raw;
            lyric.remove(tsRe);
            lyric = lyric.trimmed();
            for (qint64 t : stamps) out.lines << LyricLine{t, lyric};
        } else {
            plainFallback << raw;
        }
    }

    if (!out.lines.isEmpty()) {
        out.synced = true;
        std::stable_sort(out.lines.begin(), out.lines.end(),
                         [](const LyricLine &a, const LyricLine &b) { return a.timeMs < b.timeMs; });
    } else {
        out.synced = false;
        out.plainText = plainFallback.join(QLatin1Char('\n')).trimmed();
    }
    return out;
}

QString applyLrcOffset(const QString &lrcContent, int offsetMs)
{
    static const QRegularExpression offsetRe(QStringLiteral("^\\s*\\[offset:[+-]?\\d+\\]\\s*$"), QRegularExpression::CaseInsensitiveOption);
    QStringList lines = lrcContent.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    bool replaced = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (offsetRe.match(lines.at(i)).hasMatch()) {
            if (offsetMs == 0) {
                lines.removeAt(i);
                --i;
            } else {
                lines[i] = QStringLiteral("[offset:%1]").arg(offsetMs);
            }
            replaced = true;
        }
    }
    if (!replaced && offsetMs != 0)
        lines.prepend(QStringLiteral("[offset:%1]").arg(offsetMs));
    return lines.join(QLatin1Char('\n')).trimmed();
}

int activeLyricLine(const LyricsData &data, qint64 positionMs)
{
    if (!data.synced || data.lines.isEmpty()) return -1;
    const qint64 effectiveMs = positionMs + data.offsetMs;
    int active = -1;
    for (int i = 0; i < data.lines.size(); ++i) {
        if (data.lines.at(i).timeMs <= effectiveMs) active = i;
        else break;
    }
    return active;
}

LyricsData loadLyricsForTrack(const QString &audioPath)
{
    if (audioPath.isEmpty()) return {};
    const QFileInfo fi(audioPath);
    const QString base = fi.absoluteDir().filePath(fi.completeBaseName());

    auto loadFile = [](const QString &path, const QString &label) -> LyricsData {
        if (!QFileInfo::exists(path)) return {};
        const QString content = readUtf8File(path);
        LyricsData d = parseLrc(content);
        if (!d.isEmpty()) {
            d.filePath = path;
            if (!d.instrumental) d.sourceLabel = d.synced ? QStringLiteral("Synced (.lrc)") : label;
            return d;
        }
        return {};
    };

    // 1. Synced .lrc always takes priority (sidecar first, then app-data cache)
    const QString cacheBase = cachedLyricsBase(audioPath);
    if (LyricsData d = loadFile(base + QStringLiteral(".lrc"), QStringLiteral("Plain (.lrc)")); !d.isEmpty()) return d;
    if (LyricsData d = loadFile(cacheBase + QStringLiteral(".lrc"), QStringLiteral("Cached")); !d.isEmpty()) return d;

    // 2. Plain .txt (sidecar first, then app-data cache)
    if (LyricsData d = loadFile(base + QStringLiteral(".txt"), QStringLiteral("Plain (.txt)")); !d.isEmpty()) return d;
    if (LyricsData d = loadFile(cacheBase + QStringLiteral(".txt"), QStringLiteral("Cached")); !d.isEmpty()) return d;

    // 3. Embedded lyrics via TagLib
    const TagLibPath tlPath(audioPath);
    const QString suffix = fi.suffix().toLower();
    auto fromEmbedded = [](const QString &text) -> LyricsData {
        LyricsData d = parseLrc(text);
        if (!d.isEmpty() && !d.instrumental)
            d.sourceLabel = d.synced ? QStringLiteral("Synced (embedded)") : QStringLiteral("Embedded");
        return d;
    };
    if (suffix == QLatin1String("mp3")) {
        TagLib::MPEG::File mp3(tlPath);
        if (mp3.hasID3v2Tag()) {
            const auto frames = mp3.ID3v2Tag()->frameList("USLT");
            if (!frames.isEmpty()) {
                if (auto *uslt = dynamic_cast<TagLib::ID3v2::UnsynchronizedLyricsFrame *>(frames.front())) {
                    const QString text = QString::fromStdString(uslt->text().to8Bit(true)).trimmed();
                    if (!text.isEmpty()) return fromEmbedded(text);
                }
            }
        }
    } else if (suffix == QLatin1String("m4a") || suffix == QLatin1String("m4b") || suffix == QLatin1String("mp4")) {
        TagLib::MP4::File mp4(tlPath);
        if (mp4.tag() && mp4.tag()->contains("\251lyr")) {
            const auto list = mp4.tag()->item("\251lyr").toStringList();
            if (!list.isEmpty()) {
                const QString text = QString::fromStdString(list.front().to8Bit(true)).trimmed();
                if (!text.isEmpty()) return fromEmbedded(text);
            }
        }
    }

    TagLib::FileRef ref(tlPath);
    if (!ref.isNull() && ref.file()) {
        const TagLib::PropertyMap props = ref.file()->properties();
        for (const char *key : {"LYRICS", "UNSYNCEDLYRICS"}) {
            if (props.contains(key)) {
                const QString text = QString::fromStdString(props[key].toString().to8Bit(true)).trimmed();
                if (!text.isEmpty()) return fromEmbedded(text);
            }
        }
    }
    return {};
}

QString saveLyricsForTrack(const QString &audioPath, const QString &content, bool synced, QString *error)
{
    if (audioPath.isEmpty() || content.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("No lyrics content to save");
        return {};
    }
    const QString ext = synced ? QStringLiteral(".lrc") : QStringLiteral(".txt");
    const QFileInfo fi(audioPath);
    const QString sidecar = fi.absoluteDir().filePath(fi.completeBaseName() + ext);

    auto writeText = [&](const QString &dest) {
        QDir().mkpath(QFileInfo(dest).absolutePath());
        QFile f(dest);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
        QTextStream out(&f);
        out.setEncoding(QStringConverter::Utf8);
        out << content.trimmed() << '\n';
        return true;
    };

    if (writeText(sidecar)) return sidecar;
    const QString fallback = cachedLyricsBase(audioPath) + ext;
    if (writeText(fallback)) return fallback;
    if (error) *error = QStringLiteral("Could not save lyrics file");
    return {};
}

QVector<LrclibMatch> parseLrclibMatches(const QByteArray &json)
{
    QVector<LrclibMatch> out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    auto pushObj = [&](const QJsonObject &o) {
        LrclibMatch m;
        m.trackName = o.value(QStringLiteral("trackName")).toString().trimmed();
        m.artistName = o.value(QStringLiteral("artistName")).toString().trimmed();
        m.albumName = o.value(QStringLiteral("albumName")).toString().trimmed();
        m.syncedLyrics = o.value(QStringLiteral("syncedLyrics")).toString().trimmed();
        m.plainLyrics = o.value(QStringLiteral("plainLyrics")).toString().trimmed();
        m.duration = int(o.value(QStringLiteral("duration")).toDouble(0.0));
        m.instrumental = o.value(QStringLiteral("instrumental")).toBool(false);
        if (m.instrumental || !m.syncedLyrics.isEmpty() || !m.plainLyrics.isEmpty())
            out << m;
    };
    if (doc.isObject()) pushObj(doc.object());
    else if (doc.isArray()) {
        for (const QJsonValue &v : doc.array())
            if (v.isObject()) pushObj(v.toObject());
    }
    return out;
}

QString parseLrclibResponse(const QByteArray &json, bool &isSynced)
{
    isSynced = false;
    const QVector<LrclibMatch> matches = parseLrclibMatches(json);
    for (const LrclibMatch &m : matches) {
        if (!m.syncedLyrics.isEmpty()) {
            isSynced = true;
            return m.syncedLyrics;
        }
    }
    for (const LrclibMatch &m : matches) {
        if (!m.plainLyrics.isEmpty()) {
            isSynced = false;
            return m.plainLyrics;
        }
    }
    for (const LrclibMatch &m : matches) {
        if (m.instrumental) {
            isSynced = false;
            return QStringLiteral("[Instrumental]");
        }
    }
    return {};
}

} // namespace Rootnote
