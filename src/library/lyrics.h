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
    QVector<LyricLine> lines;
    QString plainText;

    bool isEmpty() const { return synced ? lines.isEmpty() : plainText.trimmed().isEmpty(); }
};

LyricsData parseLrc(const QString &content);
int activeLyricLine(const LyricsData &data, qint64 positionMs);
LyricsData loadLyricsForTrack(const QString &audioPath);
QString saveLyricsForTrack(const QString &audioPath, const QString &content, bool synced, QString *error = nullptr);
QString parseLrclibResponse(const QByteArray &json, bool &isSynced);

} // namespace Rootnote
