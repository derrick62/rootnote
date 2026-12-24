#pragma once

#include "library/lyrics.h"
#include "library/music_library.h"

#include <QImage>
#include <QWidget>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QToolButton;

namespace Rootnote {

// Purpose-built lyrics surface with centered karaoke-style hierarchy,
// optional immersive stage artwork pane, sync offset nudge, inline editor,
// and clean empty / instrumental states.
class LyricsView final : public QWidget {
    Q_OBJECT

public:
    explicit LyricsView(QWidget *parent = nullptr);

    void setTrack(const Track &track, const QImage &artwork, const LyricsData &data, qint64 positionMs);
    void setPosition(qint64 positionMs);
    void setBusy(bool fetching, const QString &message = QString());
    void setStageAvailable(bool available);
    void setStageMode(bool stage);
    bool isStageMode() const { return stageMode_; }
    void refreshTheme();

    const LyricsData &lyrics() const { return data_; }

signals:
    void seekRequested(qint64 positionMs);
    void fetchRequested();
    void searchMatchesRequested();
    void saveManualRequested(const QString &content, bool synced);
    void offsetChanged(int newOffsetMs);
    void stageToggled(bool stage);
    void closeRequested();

private:
    void populateList();
    void updateLineStyles(int activeRow);
    void updateOffsetUi();
    void openEditor();

    Track track_;
    QImage artwork_;
    LyricsData data_;
    int activeRow_ = -1;
    bool autoScroll_ = true;
    bool stageMode_ = false;
    bool stageAvailable_ = false;

    // Toolbar
    QLabel *sourceBadge_ = nullptr;
    QWidget *offsetGroup_ = nullptr;
    QToolButton *offsetMinus_ = nullptr;
    QLabel *offsetLabel_ = nullptr;
    QToolButton *offsetPlus_ = nullptr;
    QToolButton *autoBtn_ = nullptr;
    QToolButton *fetchBtn_ = nullptr;
    QToolButton *matchesBtn_ = nullptr;
    QToolButton *editBtn_ = nullptr;
    QToolButton *stageBtn_ = nullptr;
    QToolButton *closeBtn_ = nullptr;

    // Stage left pane (visible in immersive stage mode)
    QWidget *stagePane_ = nullptr;
    QLabel *stageArt_ = nullptr;
    QLabel *stageTitle_ = nullptr;
    QLabel *stageSub_ = nullptr;

    // Right / main stacked body
    QStackedWidget *stack_ = nullptr;
    QListWidget *list_ = nullptr;
    QLabel *emptyTitle_ = nullptr;
    QLabel *emptyHint_ = nullptr;
    QPushButton *emptyFetch_ = nullptr;
    QPushButton *emptyManual_ = nullptr;
    QPlainTextEdit *editor_ = nullptr;
};

} // namespace Rootnote
