// Window chrome, themes, layouts and showing or hiding panels.
#include "ui/main_window_internal.h"

namespace Rootnote {

// A grid of swatches, plus the person's own accent colour.
void MainWindow::buildThemeMenu(QMenu *menu)
{
    auto *grid = new QWidget(menu);
    auto *layout = new QGridLayout(grid);
    layout->setContentsMargins(6, 6, 6, 2);
    int i = 0;
    for (const Theme::Palette &p : Theme::palettes()) {
        const QString name = QString::fromLatin1(p.name);
        auto *swatch = new QToolButton(grid);
        swatch->setIcon(Theme::swatch(p));
        swatch->setIconSize({36, 36});
        swatch->setText(name);
        swatch->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        swatch->setFixedWidth(78);
        swatch->setCursor(Qt::PointingHandCursor);
        connect(swatch, &QToolButton::clicked, this, [this, menu, name] {
            chooseTheme(name);
            menu->close();
        });
        layout->addWidget(swatch, i / 3, i % 3);
        ++i;
    }
    auto *holder = new QWidgetAction(menu);
    holder->setDefaultWidget(grid);
    menu->addAction(holder);
    menu->addSeparator();
    menu->addAction(tr("Pick my own accent colour…"), this, [this] {
        const QColor picked = QColorDialog::getColor(QColor(Theme::Accent), this, tr("Accent colour"));
        if (picked.isValid())
            chooseTheme(QSettings().value(QStringLiteral("ui/theme")).toString(), picked.name());
    });
}

void MainWindow::chooseTheme(const QString &name, const QString &accent)
{
    QSettings s;
    s.setValue(QStringLiteral("ui/theme"), name);
    s.setValue(QStringLiteral("ui/accent"), accent); // a new theme clears a custom accent
    Theme::use(name, accent);
    applyTheme();
}

// Shrinks the window to the player alone. Playback is not touched.
void MainWindow::setCollapsed(bool collapsed)
{
    if (collapsed == collapsed_) return;
    collapsed_ = collapsed;
    if (collapsed) {
        if (isMaximized() || isFullScreen()) showNormal();
        fullHeight_ = height();
        body_->hide();
        applyWindowBounds();
        resize(width(), minimumHeight());
    } else {
        body_->show();
        applyWindowBounds();
        resize(width(), qBound(minimumHeight(), fullHeight_, maximumHeight()));
    }
    collapse_->setProperty("glyph", int(collapsed ? Theme::Glyph::Expand : Theme::Glyph::Collapse));
    collapse_->setIcon(Theme::icon(collapsed ? Theme::Glyph::Expand : Theme::Glyph::Collapse, Theme::Muted));
    collapse_->setToolTip(collapsed ? tr("Show playlist (Ctrl+P)") : tr("Hide playlist (Ctrl+P)"));
    updateShellChrome();
}

void MainWindow::applyWindowBounds()
{
    constexpr QSize kCompactMin(480, 340);
    constexpr QSize kCompactMax(760, 680);
    constexpr QSize kLibraryMin(880, 560);

    if (collapsed_) {
        const int h = titleBar_->sizeHint().height() + header_->sizeHint().height() + 2;
        setMinimumSize(kCompactMin.width(), h);
        setMaximumSize(expanded_ ? QWIDGETSIZE_MAX : kCompactMax.width(), h);
        return;
    }
    if (expanded_) {
        setMinimumSize(kLibraryMin);
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    } else {
        if (isMaximized() || isFullScreen()) showNormal();
        const int extraW = (lyricsPanel_ && lyricsPanel_->isVisible()) ? lyricsPanel_->width() : 0;
        setMinimumSize(kCompactMin);
        setMaximumSize(kCompactMax.width() + extraW, kCompactMax.height());
    }
}

void MainWindow::updateShellChrome()
{
    const bool max = isMaximized() || isFullScreen();
    if (outer_) outer_->setContentsMargins(max ? 0 : 1, max ? 0 : 1, max ? 0 : 1, max ? 0 : (collapsed_ ? 1 : 5));
    for (QWidget *w : {shell_, titleBar_, header_}) {
        if (!w) continue;
        w->setProperty("maximized", max);
        w->setProperty("collapsed", collapsed_);
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
    if (maximize_) {
        const auto glyph = max ? Theme::Glyph::Restore : Theme::Glyph::Maximize;
        maximize_->setProperty("glyph", int(glyph));
        maximize_->setIcon(Theme::icon(glyph, Theme::Muted));
        maximize_->setToolTip(max ? tr("Restore") : tr("Maximize"));
        maximize_->setEnabled(expanded_ && !collapsed_);
    }
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) updateShellChrome();
}

Qt::Edges MainWindow::resizeEdges(const QPoint &pos) const
{
    if (isMaximized() || isFullScreen()) return {};
    constexpr int margin = 6;
    Qt::Edges edges;
    if (pos.x() <= margin) edges |= Qt::LeftEdge;
    else if (pos.x() >= width() - margin) edges |= Qt::RightEdge;
    if (!collapsed_) {
        if (pos.y() <= margin) edges |= Qt::TopEdge;
        else if (pos.y() >= height() - margin) edges |= Qt::BottomEdge;
    }
    return edges;
}

void MainWindow::applyLayout(LayoutPreset preset)
{
    layoutPreset_ = preset;
    const bool dense = preset == LayoutPreset::CompactDense
                       || QSettings().value(QStringLiteral("ui/dense"), false).toBool();
    static_cast<TrackDelegate *>(view_->itemDelegate())->dense = dense;
    view_->doItemsLayout();

    artSize_ = preset == LayoutPreset::Spacious ? 144
             : preset == LayoutPreset::CompactDense ? 88
             : preset == LayoutPreset::MiniPlayer ? 64
             : 112;
    artwork_->setFixedSize(artSize_, artSize_);
    if (auto *hl = qobject_cast<QHBoxLayout *>(header_->layout())) {
        const int pad = preset == LayoutPreset::Spacious ? 14 : preset == LayoutPreset::CompactDense ? 8 : 12;
        hl->setContentsMargins(pad, 4, pad, preset == LayoutPreset::Spacious ? 12 : 8);
    }
    if (playback_->hasTrack()) updateArtwork(coverFor(playback_->current().path));
    setCollapsed(preset == LayoutPreset::MiniPlayer);
    applyTheme();
}

void MainWindow::applyTheme()
{
    const int titlePx = layoutPreset_ == LayoutPreset::Spacious ? 20
                      : layoutPreset_ == LayoutPreset::MiniPlayer ? 15 : 18;
    setStyleSheet(Theme::styleSheet()
                  + QStringLiteral("QToolButton#pill, QToolButton#back { background: %1; border-radius: 6px; padding: 5px 14px; }"
                                   "QToolButton#back { margin: 4px 8px; padding: 5px 10px; text-align: left; }")
                        .arg(QColor(Theme::Raised).name())
                  + QStringLiteral("QLabel#title { font-size: %1px; font-weight: 600; }").arg(titlePx));
    for (QToolButton *b : findChildren<QToolButton *>())
        if (b->property("glyph").isValid())
            b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()), Theme::Text));
    for (QToolButton *b : {mode_, collapse_, lyricsBtn_, minimize_, maximize_, closeBtn_})
        if (b) b->setIcon(Theme::icon(static_cast<Theme::Glyph>(b->property("glyph").toInt()),
                                      b == lyricsBtn_ && b->isChecked() ? Theme::Highlight : Theme::Muted));
    for (QToolButton *b : findChildren<QToolButton *>())
        if (b->property("glyph").isValid() && b->property("glyph").toInt() == int(Theme::Glyph::Menu))
            b->setIcon(Theme::icon(Theme::Glyph::Menu, Theme::Muted));
    play_->setIcon(Theme::icon(playback_->isPlaying() ? Theme::Glyph::Pause : Theme::Glyph::Play, Theme::OnAccent));
    updateShellChrome();
    updateModes();
    if (eqDialog_) eqDialog_->refreshTheme();
    if (settings_) settings_->refreshTheme();
    if (banner_) banner_->refreshTheme();
    if (lyricsView_) lyricsView_->refreshTheme();
    view_->viewport()->update();
    if (albums_->isVisible()) reloadAlbums(); // placeholders use theme colours
}

// Dropping music on a playlist in the sidebar adds it there.
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    const auto type = event->type();
    if (playlists_ && watched == playlists_->viewport()
        && (type == QEvent::DragEnter || type == QEvent::DragMove || type == QEvent::Drop)) {
        auto *drop = static_cast<QDropEvent *>(event);
        acceptCopy(drop);
        QListWidgetItem *item = playlists_->itemAt(drop->position().toPoint());
        if (type == QEvent::Drop && item && item->data(Qt::UserRole).toInt() == 0) {
            const int tabIdx = item->data(Qt::UserRole + 1).toInt();
            const int id = tabs_->tabData(tabIdx).toInt();
            if (drop->mimeData()->hasFormat(idsMime)) insertIntoPlaylist(id, draggedIds(drop->mimeData()), -1);
            else importInto(localPaths(drop->mimeData()), id, -1, false, false);
        }
        return true;
    }

    if (watched == shell_ || watched == titleBar_ || watched == header_) {
        if (type == QEvent::MouseMove) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (dragging_ && (mouse->buttons() & Qt::LeftButton)) {
                move(mouse->globalPosition().toPoint() - dragOffset_);
                return true;
            }
            const QPoint winPos = mapFromGlobal(mouse->globalPosition().toPoint());
            const Qt::Edges edges = resizeEdges(winPos);
            if ((edges == (Qt::LeftEdge | Qt::TopEdge)) || (edges == (Qt::RightEdge | Qt::BottomEdge)))
                setCursor(Qt::SizeFDiagCursor);
            else if ((edges == (Qt::RightEdge | Qt::TopEdge)) || (edges == (Qt::LeftEdge | Qt::BottomEdge)))
                setCursor(Qt::SizeBDiagCursor);
            else if (edges & (Qt::LeftEdge | Qt::RightEdge))
                setCursor(Qt::SizeHorCursor);
            else if (edges & (Qt::TopEdge | Qt::BottomEdge))
                setCursor(Qt::SizeVerCursor);
            else
                unsetCursor();
        } else if (type == QEvent::MouseButtonPress) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                const QPoint winPos = mapFromGlobal(mouse->globalPosition().toPoint());
                const Qt::Edges edges = resizeEdges(winPos);
                if (edges && windowHandle() && windowHandle()->startSystemResize(edges)) return true;
                if (watched == titleBar_ || watched == header_) {
                    if (windowHandle() && windowHandle()->startSystemMove()) return true;
                    dragging_ = true;
                    dragOffset_ = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
                    return true;
                }
            }
        } else if (type == QEvent::MouseButtonRelease) {
            dragging_ = false;
        } else if (type == QEvent::MouseButtonDblClick && watched == titleBar_ && expanded_ && !collapsed_) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                if (isMaximized()) showNormal();
                else showMaximized();
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showSearch(bool visible)
{
    if (visible) setCollapsed(false);
    search_->setVisible(visible || expanded_);
    if (visible) {
        search_->setFocus();
        search_->selectAll();
    } else {
        search_->clear();
        view_->setFocus();
    }
}

void MainWindow::setLyricsVisible(bool visible)
{
    if (visible) setCollapsed(false);
    if (visible && expanded_ && width() < sidePanelsNeed && queueButton_->isChecked()) queueButton_->setChecked(false);
    if (!visible && lyricsView_ && lyricsView_->isStageMode()) setLyricsStage(false);
    lyricsPanel_->setVisible(visible);
    if (lyricsBtn_) {
        const QSignalBlocker b(lyricsBtn_);
        lyricsBtn_->setChecked(visible);
        lyricsBtn_->setIcon(Theme::icon(Theme::Glyph::Lyrics, visible ? Theme::Highlight : Theme::Muted));
    }
    if (lyricsView_) lyricsView_->setStageAvailable(expanded_);
    applyWindowBounds();
    if (!expanded_ && visible) resize(qMin(width() + lyricsPanel_->width(), maximumWidth()), height());
    else if (!expanded_ && !visible) resize(compactSize_.boundedTo(QSize(760, 680)).expandedTo(QSize(480, 340)));
    if (visible) refreshLyrics();
}

void MainWindow::setLyricsStage(bool stage)
{
    const bool active = stage && expanded_ && lyricsPanel_->isVisible();
    if (lyricsView_) {
        lyricsView_->setStageMode(active);
        if (active) {
            lyricsView_->setMinimumWidth(0);
            lyricsView_->setMaximumWidth(QWIDGETSIZE_MAX);
        } else {
            lyricsView_->setFixedWidth(300);
        }
    }
    if (active) {
        view_->hide();
        albums_->hide();
        viewBar_->hide();
        search_->hide();
        groups_->hide();
        backCard_->hide();
        queuePanel_->hide();
    } else {
        refreshTracks();
    }
}

// Only presentation changes here, so playback carries on untouched.
void MainWindow::setExpanded(bool expanded)
{
    if (expanded == expanded_) return;
    setCollapsed(false);
    if (!expanded && lyricsView_ && lyricsView_->isStageMode()) setLyricsStage(false);
    if (expanded) {
        const int extraW = (lyricsPanel_ && lyricsPanel_->isVisible()) ? lyricsPanel_->width() : 0;
        compactSize_ = QSize(qBound(480, width() - extraW, 760), qBound(340, height(), 680));
    } else if (!isMaximized() && !isFullScreen()) {
        librarySize_ = size().expandedTo(QSize(880, 560));
    }
    expanded_ = expanded;
    sidebar_->setVisible(expanded);
    mode_->setChecked(expanded);
    if (lyricsView_) lyricsView_->setStageAvailable(expanded);
    applyWindowBounds();
    if (expanded) {
        resize(librarySize_.expandedTo(QSize(880, 560)));
    } else {
        // Compact mode is intentionally Now playing only. Saved playlists
        // remain available as soon as Library mode is reopened.
        sidebar_->setCurrentRow(0);
        tabs_->setCurrentIndex(0);
        search_->clear();
        search_->hide();
        groups_->hide();
        openAlbum_.clear();
        const int extraW = (lyricsPanel_ && lyricsPanel_->isVisible()) ? lyricsPanel_->width() : 0;
        resize(compactSize_.width() + extraW, compactSize_.height());
    }
    updateShellChrome();
    refreshTracks();
}

void MainWindow::setQueueVisible(bool visible)
{
    if (visible && expanded_ && width() < sidePanelsNeed && !lyricsPanel_->isHidden()) setLyricsVisible(false);
    queueButton_->setVisible(visible || !playback_->queue().isEmpty());
    const int duration = reduceMotion_ || !isVisible() ? 0 : 200;
    if (visible) queuePanel_->show();
    auto *animation = new QVariantAnimation(this);
    animation->setDuration(duration);
    animation->setEasingCurve(QEasingCurve::InOutCubic);
    animation->setStartValue(visible ? 0 : queuePanel_->width());
    animation->setEndValue(visible ? queueWidth : 0);
    connect(animation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &v) { queuePanel_->setFixedWidth(v.toInt()); });
    connect(animation, &QVariantAnimation::finished, this, [this] {
        if (!queueButton_->isChecked()) queuePanel_->hide();
    });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

// ---- session ---------------------------------------------------------------

} // namespace Rootnote
