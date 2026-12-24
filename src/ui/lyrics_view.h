#pragma once

#include "library/lyrics.h"
#include "library/music_library.h"

#include <QImage>
#include <QWidget>

class QAction;
class QLabel;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace Rootnote {

// Dedicated, seamlessly themed companion Lyrics window sharing Rootnote's
// rounded frameless shell, far-left logo, and active color palette.
class LyricsView final : public QWidget {
    Q_OBJECT

public:
    explicit LyricsView(QWidget *parent = nullptr);

    void presentNear(QWidget *anchorWindow);
    void setTrack(const Track &track, const QImage &artwork, const LyricsData &data, qint64 positionMs, bool playing);
    void setPlaying(bool playing);
    void setPosition(qint64 positionMs);
    void setBusy(bool fetching, const QString &message = QString());
    void refreshTheme();

    const LyricsData &lyrics() const { return data_; }

signals:
    void seekRequested(qint64 positionMs);
    void previousRequested();
    void playPauseRequested();
    void nextRequested();
    void fetchRequested();
    void searchMatchesRequested();
    void saveManualRequested(const QString &content, bool synced);
    void offsetChanged(int newOffsetMs);
    void visibilityChanged(bool visible);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void updateShellChrome();
    Qt::Edges resizeEdges(const QPoint &pos) const;
    void populateList();
    void updateLineStyles(int activeRow);
    void updateOffsetUi();
    void openEditor();
    void saveGeometrySetting();

    Track track_;
    QImage artwork_;
    LyricsData data_;
    int activeRow_ = -1;
    bool playing_ = false;
    bool autoScroll_ = true;
    bool positionedOnce_ = false;
    QPoint dragOffset_;
    bool dragging_ = false;

    // Frameless themed shell
    QWidget *shell_ = nullptr;
    QVBoxLayout *outer_ = nullptr;
    QWidget *titleBar_ = nullptr;
    QToolButton *minimize_ = nullptr;
    QToolButton *maximize_ = nullptr;
    QToolButton *closeBtn_ = nullptr;

    // Compact song & control strip
    QWidget *songBar_ = nullptr;
    QLabel *art_ = nullptr;
    QLabel *title_ = nullptr;
    QLabel *subtitle_ = nullptr;
    QLabel *sourceBadge_ = nullptr;
    QLabel *offsetBadge_ = nullptr;
    QToolButton *prevBtn_ = nullptr;
    QToolButton *playBtn_ = nullptr;
    QToolButton *nextBtn_ = nullptr;
    QToolButton *autoBtn_ = nullptr;
    QToolButton *moreBtn_ = nullptr;
    QAction *syncMinusAct_ = nullptr;
    QAction *syncPlusAct_ = nullptr;
    QAction *syncResetAct_ = nullptr;

    // Stacked body
    QStackedWidget *stack_ = nullptr;
    QListWidget *list_ = nullptr;
    QLabel *emptyTitle_ = nullptr;
    QLabel *emptyHint_ = nullptr;
    QPushButton *emptyFetch_ = nullptr;
    QPushButton *emptyManual_ = nullptr;
    QPlainTextEdit *editor_ = nullptr;
};

} // namespace Rootnote
