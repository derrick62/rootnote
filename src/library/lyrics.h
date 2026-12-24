#pragma once

#include <QString>
#include <QVector>

namespace Rootnote {

struct LyricLine {
    qint64 timeMs = -1;
    QString text;
};

struct LyricsData {
    bool synced = false;
    bool instrumental = false;
    int offsetMs = 0; // LRC [offset:ms]; positive shifts lyrics earlier
    QVector<LyricLine> lines;
    QString plainText;
    QString rawText;
    QString sourceLabel; // e.g. "Synced (.lrc)", "Plain (.txt)", "Embedded"
    QString filePath;    // non-empty if loaded from a local file

    bool isEmpty() const
    {
        if (instrumental) return false;
        return synced ? lines.isEmpty() : plainText.trimmed().isEmpty();
    }
};

struct LrclibMatch {
    QString trackName;
    QString artistName;
    QString albumName;
    QString syncedLyrics;
    QString plainLyrics;
    int duration = 0;
    bool instrumental = false;
};

LyricsData parseLrc(const QString &content);
QString applyLrcOffset(const QString &lrcContent, int offsetMs);
int activeLyricLine(const LyricsData &data, qint64 positionMs);
LyricsData loadLyricsForTrack(const QString &audioPath);
QString saveLyricsForTrack(const QString &audioPath, const QString &content, bool synced, QString *error = nullptr);
QString parseLrclibResponse(const QByteArray &json, bool &isSynced);
QVector<LrclibMatch> parseLrclibMatches(const QByteArray &json);

} // namespace Rootnote
