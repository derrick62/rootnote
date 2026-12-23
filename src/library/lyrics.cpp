#include "library/lyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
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

} // namespace

LyricsData parseLrc(const QString &content)
{
    LyricsData out;
    static const QRegularExpression tsRe(QStringLiteral("\\[(\\d{1,3}):(\\d{2})(?:[.:](\\d{1,3}))?\\]"));
    static const QRegularExpression metaRe(QStringLiteral("^\\s*\\[[a-zA-Z]+:.*\\]\\s*$"));

    const QStringList rawLines = content.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    QStringList plainFallback;
    for (const QString &raw : rawLines) {
        if (metaRe.match(raw).hasMatch()) continue;
        QVector<qint64> stamps;
        auto it = tsRe.globalMatch(raw);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const qint64 min = m.captured(1).toLongLong();
            const qint64 sec = m.captured(2).toLongLong();
            QString frac = m.captured(3);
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

int activeLyricLine(const LyricsData &data, qint64 positionMs)
{
    if (!data.synced || data.lines.isEmpty()) return -1;
    int active = -1;
    for (int i = 0; i < data.lines.size(); ++i) {
        if (data.lines.at(i).timeMs <= positionMs) active = i;
        else break;
    }
    return active;
}

LyricsData loadLyricsForTrack(const QString &audioPath)
{
    if (audioPath.isEmpty()) return {};
    const QFileInfo fi(audioPath);
    const QString base = fi.absoluteDir().filePath(fi.completeBaseName());

    // 1. Sidecar .lrc
    if (QFileInfo::exists(base + QStringLiteral(".lrc"))) {
        const LyricsData d = parseLrc(readUtf8File(base + QStringLiteral(".lrc")));
        if (!d.isEmpty()) return d;
    }
    // 2. Sidecar .txt
    if (QFileInfo::exists(base + QStringLiteral(".txt"))) {
        const QString txt = readUtf8File(base + QStringLiteral(".txt")).trimmed();
        if (!txt.isEmpty()) {
            LyricsData d;
            d.plainText = txt;
            return d;
        }
    }
    // 3. Embedded lyrics via TagLib
    const QByteArray encoded = QFile::encodeName(audioPath);
    const QString suffix = fi.suffix().toLower();
    if (suffix == QLatin1String("mp3")) {
        TagLib::MPEG::File mp3(encoded.constData());
        if (mp3.hasID3v2Tag()) {
            const auto frames = mp3.ID3v2Tag()->frameList("USLT");
            if (!frames.isEmpty()) {
                if (auto *uslt = dynamic_cast<TagLib::ID3v2::UnsynchronizedLyricsFrame *>(frames.front())) {
                    const QString text = QString::fromStdString(uslt->text().to8Bit(true)).trimmed();
                    if (!text.isEmpty()) return parseLrc(text);
                }
            }
        }
    } else if (suffix == QLatin1String("m4a") || suffix == QLatin1String("m4b") || suffix == QLatin1String("mp4")) {
        TagLib::MP4::File mp4(encoded.constData());
        if (mp4.tag() && mp4.tag()->contains("\251lyr")) {
            const auto list = mp4.tag()->item("\251lyr").toStringList();
            if (!list.isEmpty()) {
                const QString text = QString::fromStdString(list.front().to8Bit(true)).trimmed();
                if (!text.isEmpty()) return parseLrc(text);
            }
        }
    }

    TagLib::FileRef ref(encoded.constData());
    if (!ref.isNull() && ref.file()) {
        const TagLib::PropertyMap props = ref.file()->properties();
        for (const char *key : {"LYRICS", "UNSYNCEDLYRICS"}) {
            if (props.contains(key)) {
                const QString text = QString::fromStdString(props[key].toString().to8Bit(true)).trimmed();
                if (!text.isEmpty()) return parseLrc(text);
            }
        }
    }
    return {};
}

} // namespace Rootnote
