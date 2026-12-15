#include "viewer.h"
#include "viewer_settings.h"
#include "favorites.h"
#include "toolbar_qt.h"
#include "sidebar_qt.h"
#include "print_qt.h"
#include "ui_strings.h"

#include <QClipboard>
#include <QApplication>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QCursor>
#include <QGuiApplication>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextEdit>
#include <QTimer>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

// Logical-px layout size of the current paged unit: a single page in the
// Single presentation, the whole spread in Double/DoubleWithCover. Returns a
// null QSize when the pages are not laid out yet. Shared by canvas sizing,
// painting, selection/search overlays and pan-overflow checks so they all
// treat the unit as one centered group.
QSize pagedUnitLayoutSize(const ViewerController* c) {
    if (!c || !c->hasDocument())
        return QSize();
    const int first = c->unitFirst(c->currentPage());
    const int last = c->unitLast(first);
    const QRect r1 = c->pageRect(first);
    if (!r1.isValid())
        return QSize();
    if (last == first)
        return r1.size();
    const QRect r2 = c->pageRect(last);
    if (!r2.isValid())
        return r1.size();
    return QSize(r2.right() - r1.left() + 1, qMax(r1.height(), r2.height()));
}

// Translation applied to any page-local canvas rect belonging to the current
// paged unit to place it on the canvas: pageRect.topLeft() cancels for every
// unit member, so the whole unit shares one offset.
QPointF pagedUnitCanvasOffset(const ViewerController* c, const QSize& canvasSize) {
    const QSize unit = pagedUnitLayoutSize(c);
    if (!unit.isValid() || unit.isEmpty())
        return QPointF();
    const QRect r1 = c->pageRect(c->unitFirst(c->currentPage()));
    if (!r1.isValid())
        return QPointF();
    return QPointF((canvasSize.width() - unit.width()) / 2 - r1.x(),
                   (canvasSize.height() - unit.height()) / 2 - r1.y());
}

// Unpacks a palette overlay slot (0xAARRGGBB) into a QColor with explicit alpha.
QColor paletteColor(uint32_t argb) {
    return QColor(static_cast<int>((argb >> 16) & 0xFF),
                  static_cast<int>((argb >> 8) & 0xFF),
                  static_cast<int>(argb & 0xFF),
                  static_cast<int>((argb >> 24) & 0xFF));
}

} // namespace

void ViewerCanvas::paintEvent(QPaintEvent* event) {
    QPainter p(this);
    const uint32_t bg = viewer_settings::activePalette().pageBg;
    p.fillRect(event->rect(), QColor(static_cast<int>((bg >> 16) & 0xFF),
                                     static_cast<int>((bg >> 8) & 0xFF),
                                     static_cast<int>(bg & 0xFF)));

    if (!m_controller || !m_controller->hasDocument())
        return;

    // Bitmaps are rasterized at zoom*renderScale pixels while geometry lives
    // in layout units (logical px under Qt HiDPI). Drawing through an explicit
    // target rect maps one bitmap pixel onto one physical screen pixel without
    // touching the shared cached QImage (mutating its DPR would deep-copy).
    const float rs = m_controller->renderScale() > 0.0f ? m_controller->renderScale() : 1.0f;
    const float invRs = 1.0f / rs;
    if (rs > 1.0f)
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const bool paged = m_controller->isPagedMode();
    if (paged) {
        // Draw every page of the current unit (one page in Single, the spread
        // in Double/DoubleWithCover) at its shared placement. Canvas is at
        // least the viewport; the unit is centered only if it fits.
        const QPointF org = pagedUnitCanvasOffset(m_controller, size());
        const int first = m_controller->unitFirst(m_controller->currentPage());
        const int last = m_controller->unitLast(first);
        bool any = false;
        for (int page = first; page <= last; ++page) {
            QImage img = m_controller->renderPageCached(page);
            if (img.isNull())
                continue;
            any = true;
            const int lw = qRound(img.width() * invRs);
            const int lh = qRound(img.height() * invRs);
            const QRect r = m_controller->pageRect(page);
            const QPointF topLeft = QPointF(org.x() + r.x(), org.y() + r.y());
            p.drawImage(QRect(std::max(0, qRound(topLeft.x())),
                              std::max(0, qRound(topLeft.y())), lw, lh), img);
        }
        if (!any)
            return;
        paintSelection(p, rect());
        paintSearchOverlay(p, rect());
        return;
    }

    // Continuous: the widget is the full canvas; the visible band is
    // event->rect() in canvas coordinates.
    const QRect vis = event->rect();
    if (m_controller->pageCount() <= 0 || vis.bottom() < 0 || vis.y() > m_controller->contentSize().height())
        return;

    const int firstVisible = m_controller->firstPageAtScroll(vis.y());
    for (int page = firstVisible; page <= m_controller->pageCount(); ++page) {
        const QRect r = m_controller->pageRect(page);
        if (r.y() > vis.bottom())
            break;
        if (r.bottom() < vis.y())
            continue;
        QImage img = m_controller->renderPageCached(page);
        if (img.isNull())
            continue;
        p.drawImage(r, img);
    }
    m_controller->trimRenderCache(vis.y());
    paintSelection(p, vis);
    paintSearchOverlay(p, vis);
}

void ViewerCanvas::paintSelection(QPainter& p, const QRect& vis) const {
    if (!m_controller || !m_controller->hasSelection())
        return;

    if (m_controller->isPagedMode()) {
        const QPointF org = pagedUnitCanvasOffset(m_controller, size());
        p.setBrush(paletteColor(viewer_settings::activePalette().selectionFill));
        p.setPen(Qt::NoPen);
        const int first = m_controller->unitFirst(m_controller->currentPage());
        const int last = m_controller->unitLast(first);
        for (int page = first; page <= last; ++page) {
            const QVector<QRectF> rects = m_controller->highlightRects(page);
            for (const QRectF& r : rects)
                p.drawRect(r.translated(org));
        }
        return;
    }

    const int first = m_controller->firstPageAtScroll(vis.y());
    for (int page = first; page <= m_controller->pageCount(); ++page) {
        const QRect pr = m_controller->pageRect(page);
        if (pr.y() > vis.bottom())
            break;
        if (pr.bottom() < vis.y())
            continue;
        const QVector<QRectF> rects = m_controller->highlightRects(page);
        if (rects.isEmpty())
            continue;
        p.setBrush(paletteColor(viewer_settings::activePalette().selectionFill));
        p.setPen(Qt::NoPen);
        for (const QRectF& r : rects)
            p.drawRect(r);
    }
}

void ViewerCanvas::paintSearchOverlay(QPainter& p, const QRect& vis) const {
    if (!m_controller || !m_controller->hasSearchHighlights())
        return;

    const bool paged = m_controller->isPagedMode();
    const int first = paged ? m_controller->unitFirst(m_controller->currentPage()) : m_controller->firstPageAtScroll(vis.y());
    const int last = paged ? m_controller->unitLast(first) : m_controller->pageCount();

    // One shared translation per unit: pageRect.topLeft() cancels for every
    // member, so page-local search rects land on the right bitmap.
    const QPointF org = paged ? pagedUnitCanvasOffset(m_controller, size()) : QPointF();

    for (int page = first; page <= last; ++page) {
        const QRect pr = m_controller->pageRect(page);
        if (!pr.isValid())
            continue;
        if (!paged && (pr.y() > vis.bottom() || pr.bottom() < vis.y()))
            continue;

        const QVector<QRectF> rects = m_controller->searchRectsOnPage(page);
        const QRectF active = m_controller->activeSearchRectOnPage(page);

        p.setPen(Qt::NoPen);
        p.setBrush(paletteColor(viewer_settings::activePalette().selectionFill));
        for (const QRectF& r : rects) {
            const QRectF rr = r.translated(org);
            p.drawRect(rr);
        }

        if (!active.isNull()) {
            const QRectF rr = active.translated(org);
            p.setBrush(paletteColor(viewer_settings::activePalette().searchActiveFill));   // cyan active match
            p.drawRect(rr);
        }
    }
}

// ESC exits the viewer by forwarding a synthetic Q keypress to DC's viewer
// panel (our parent widget), matching wlx-edge-viewer's ESC bridge.
void ViewerWidget::onExitRequested() {
    QWidget* parent = parentWidget();
    if (!parent)
        return;
    QCoreApplication::postEvent(parent,
        new QKeyEvent(QEvent::KeyPress, Qt::Key_Q, Qt::NoModifier));
    QCoreApplication::postEvent(parent,
        new QKeyEvent(QEvent::KeyRelease, Qt::Key_Q, Qt::NoModifier));
}

ViewerWidget::ViewerWidget(QWidget* parent)
    : QFrame(parent)
{
    setFrameStyle(QFrame::NoFrame);
    // QFrame defaults to NoFocus; without an explicit StrongFocus policy the
    // host (Double Commander) keeps the lister's own control focused, so Qt
    // never delivers key events here and Ctrl+F/Ctrl+C/link-hover never fire.
    // The canvas takes click focus (MouseFocusReason) and this widget holds
    // focus for keystrokes that land outside the canvas/toolbar.
    setFocusPolicy(Qt::StrongFocus);

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 0, 0);

    m_toolbar = new ToolbarQt(this);
    layout->addWidget(m_toolbar);

    auto* mid = new QWidget(this);
    m_midLayout = new QHBoxLayout(mid);
    m_midLayout->setContentsMargins(0, 0, 0, 0);
    m_midLayout->setSpacing(0);

    m_sidebar = new SidebarQt(mid);
    m_sidebar->setVisible(false);
    m_midLayout->addWidget(m_sidebar);
    m_sidebar->setWidthChangedHandler([this](int logicalPx) {
        if (!m_controller)
            return;
        // Clamp the drag candidate to the shared bounds: min 80 logical px,
        // max half the page area (= clientLogicalW / 3 while the sidebar is
        // visible, never below the min so a tiny lister degrades gracefully).
        const int maxAllowed = (std::max)(viewer_settings::kSidebarMinWidth, width() / 3);
        const int clamped = (std::clamp)(logicalPx, viewer_settings::kSidebarMinWidth, maxAllowed);
        m_sidebar->setWidth(clamped);
        m_controller->setLeftChrome(clamped);
        m_scrollArea->verticalScrollBar()->setValue(m_controller->relayout(scrollYValue()));
        onControllerChanged();
    });

    m_scrollArea = new QScrollArea(mid);
    m_scrollArea->setWidgetResizable(false);
    m_scrollArea->setAlignment(Qt::AlignCenter);
    m_scrollArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_midLayout->addWidget(m_scrollArea, 1);

    layout->addWidget(mid, 1);

    m_canvas = new ViewerCanvas(m_scrollArea);
    m_scrollArea->setWidget(m_canvas);

    // The scroll-area viewport paints the page-area background around the
    // canvas whenever the canvas does not cover it (e.g. before the first
    // layout sizes the canvas, or in continuous mode when content is narrower
    // than the viewport). Give it the active palette's page background so the
    // themed color is visible from the very first paint.
    {
        const uint32_t vbg = viewer_settings::activePalette().pageBg;
        const QColor vbgColor(static_cast<int>((vbg >> 16) & 0xFF),
                              static_cast<int>((vbg >> 8) & 0xFF),
                              static_cast<int>(vbg & 0xFF));
        QPalette viewportPal = m_scrollArea->viewport()->palette();
        viewportPal.setColor(QPalette::Window, vbgColor);
        viewportPal.setColor(QPalette::Base, vbgColor);
        m_scrollArea->viewport()->setPalette(viewportPal);
        m_scrollArea->viewport()->setAutoFillBackground(true);
    }

    m_canvas->installEventFilter(this);
    m_scrollArea->viewport()->installEventFilter(this);
    connect(m_scrollArea->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &ViewerWidget::onVerticalScrollChanged);

    m_controller = std::make_unique<ViewerController>();
    m_controller->setStateChangedCallback([this]() { onControllerChanged(); });
    m_controller->setUiMarshal([this](std::function<void()> task) {
        if (task)
            QMetaObject::invokeMethod(this, std::move(task), Qt::QueuedConnection);
    });
    m_controller->setExternalLinkHandler([](const QString& uri) {
        // Hand external URIs to the desktop's default handler; no document change.
        QDesktopServices::openUrl(QUrl(uri));
    });
    m_canvas->setController(m_controller.get());
    m_controller->setRenderScale(static_cast<float>(devicePixelRatioF()));

    // Single-shot timer driving in-place GIF frame playback (design.md - D6/D7);
    // parented to this widget so it dies with it.
    m_animTimer = new QTimer(this);
    m_animTimer->setSingleShot(true);
    connect(m_animTimer, &QTimer::timeout, this, &ViewerWidget::onAnimationTick);

    m_toolbarPresenter.attach(m_controller.get(), m_toolbar);
    m_toolbarPresenter.setScrollApplier([this](int scrollY) {
        m_controller->setScrollAnchor(scrollY);
        m_scrollArea->verticalScrollBar()->setValue(scrollY);
    });
    m_toolbarPresenter.printHandler = [this]() { printDocumentQt(this, m_controller.get()); };
    m_toolbarPresenter.sidebarToggleHandler = [this]() { onSidebarToggle(); };

    m_sidebarPresenter.attach(m_controller.get(), m_sidebar);
    m_sidebarPresenter.setScrollApplier([this](int scrollY) {
        m_controller->setScrollAnchor(scrollY);
        m_scrollArea->verticalScrollBar()->setValue(scrollY);
    });
    FavoritesStore::get().setChangeNotifier([this]() { onFavoritesChanged(); });
    m_toolbarPresenter.sidebarAvailable = [this]() { return m_sidebarPresenter.hasSidebarContent(); };
    m_toolbarPresenter.copyHandler = [this](const QString& text) {
        QGuiApplication::clipboard()->setText(text);
        m_canvas->update(); // drop the active selection highlight after copy
    };
    m_toolbarPresenter.sidebarVisible = [this]() { return m_sidebarVisible; };

    // Keyboard handling happens in the application-level event filter
    // (eventFilter, installed below): Qt resolves QShortcuts only AFTER every
    // QShortcut the host registered (Double Commander binds Left/Right to its
    // panel navigation, which is why those keys starved), so shortcut-based
    // keys cannot win inside an embedded plugin. The filter reads the raw
    // key events before the shortcut map, exactly like the Win32 WM_KEYDOWN
    // path. Install it as the last filter so it runs first (filters are
    // called in reverse registration order).
    QCoreApplication::instance()->installEventFilter(this);

    m_toolbarPresenter.refreshState();
}

ViewerWidget::~ViewerWidget() {
    FavoritesStore::get().setChangeNotifier({});
    closeDocument();
}

bool ViewerWidget::loadDocument(const QString& path) {
    closeDocument();
    m_controller->setEngine(createEngine(path));
    m_controller->setRenderScale(static_cast<float>(devicePixelRatioF()));
    if (!m_controller->openDocument(path))
        return false;
    // Fresh document: reset find state (box cleared, no stale highlights).
    m_toolbarPresenter.onDocumentLoaded();
    m_sidebarPresenter.reload();
    m_sidebarVisible = m_sidebarPresenter.hasSidebarContent() && viewer_settings::kSidebarVisibleByDefault;
    m_sidebar->setVisible(m_sidebarVisible);
    refreshChrome();
    resizeCanvas();
    // reload() runs after openDocument() (which already fired refreshState),
    // so re-sync the toolbar now that sidebarAvailable()/hasOutline() are real.
    m_toolbarPresenter.refreshState();
    // Pull keyboard focus into the viewer once the host has finished sizing
    // the newly created plugin panel, so Ctrl+<key> land here and not in the
    // lister toolbar (mirrors the Win32 SetFocus on creation).
    QTimer::singleShot(0, this, [this]() {
        if (isVisible())
            setFocus(Qt::OtherFocusReason);
    });
    return true;
}

void ViewerWidget::closeDocument() {
    if (m_animTimer)
        m_animTimer->stop();
    FavoritesStore::get().flush();
    if (m_controller)
        m_controller->closeDocument();
    m_sidebarPresenter.reload();
    if (m_canvas)
        m_canvas->setContentSize(QSize(1, 1));
    if (m_toolbarPresenter.backend())
        m_toolbarPresenter.refreshState();
}

void ViewerWidget::refreshChrome() {
    if (!m_controller)
        return;
    m_controller->setTopChrome(m_toolbar ? m_toolbar->height() : 0);
    m_controller->setBottomChrome(0);
    m_controller->setLeftChrome(m_sidebarVisible && m_sidebar ? m_sidebar->width() : 0);
}

void ViewerWidget::onSidebarToggle() {
    if (!m_sidebarPresenter.hasSidebarContent() || !m_controller || !m_controller->hasDocument())
        return;
    m_sidebarVisible = !m_sidebarVisible;
    m_sidebar->setVisible(m_sidebarVisible);
    refreshChrome();
    const int y = scrollYValue();
    m_scrollArea->verticalScrollBar()->setValue(m_controller->relayout(y));
    m_toolbar->setChecked(toolbar::Control::SidebarToggle, m_sidebarVisible);
    resizeCanvas();
}

void ViewerWidget::onToggleFavorite() {
    m_toolbarPresenter.onToggleFavorite();
}

void ViewerWidget::onFavoritesChanged() {
    if (!m_controller)
        return;
    // Rebuild the sidebar so the favorites section appears/disappears. A
    // favorites-only document (no outline) must reveal the panel or the new
    // section would be unreachable; outlined documents leave the user's
    // sidebar visibility choice alone.
    m_sidebarPresenter.reload();
    if (m_sidebarPresenter.hasFavoritesSection() && !m_sidebarPresenter.hasOutlineEntries() &&
        !m_sidebarVisible && m_sidebar) {
        m_sidebarVisible = true;
        m_sidebar->setVisible(true);
        refreshChrome();
        const int y = scrollYValue();
        m_scrollArea->verticalScrollBar()->setValue(m_controller->relayout(y));
        if (m_toolbar)
            m_toolbar->setChecked(toolbar::Control::SidebarToggle, true);
    }
    onControllerChanged();
}

void ViewerWidget::onControllerChanged() {
    if (m_toolbarPresenter.backend())
        m_toolbarPresenter.refreshState();
    m_sidebarPresenter.onPageChanged(m_controller->currentPage());

    // A search that found matches should bring the first match into view.
    if (m_controller->hasPendingSearchJump()) {
        const int jump = m_controller->takeSearchJump();
        m_scrollArea->verticalScrollBar()->setValue(jump);
    }

    resizeCanvas();
}

void ViewerWidget::resizeCanvas() {
    if (!m_controller || !m_controller->hasDocument()) {
        m_canvas->setContentSize(QSize(1, 1));
        m_canvas->update();
        return;
    }
    if (m_controller->isPagedMode()) {
        const QSize vp = m_scrollArea->viewport()->size();
        const QSize unit = pagedUnitLayoutSize(m_controller.get());
        if (unit.isValid() && !unit.isEmpty()) {
            QSize canvasSize = vp;
            // Real horizontal overflow only: the banded query ignores a
            // fit-width spread's sub-pixel overshoot, so the canvas (and the
            // horizontal scrollbar range) stays at the viewport in fit-width.
            const int hOverflow = m_controller->maxScrollOffsetXForUnit(
                m_controller->unitFirst(m_controller->currentPage()));
            if (hOverflow > 0)
                canvasSize.setWidth(vp.width() + hOverflow);
            if (unit.height() > vp.height())
                canvasSize.setHeight(unit.height());
            m_canvas->setContentSize(canvasSize);
        } else {
            m_canvas->setContentSize(vp);
        }
    } else {
        m_canvas->setContentSize(m_controller->contentSize());
    }
    m_canvas->update();
}

int ViewerWidget::scrollYValue() const {
    return m_scrollArea->verticalScrollBar()->value();
}

void ViewerWidget::onNextPage() {
    if (m_controller) m_controller->nextPage();
}

void ViewerWidget::onPrevPage() {
    if (m_controller) m_controller->prevPage();
}

// PgDn/PgUp scroll by one vertical block (one screenful with a small overlap).
// In paged mode a unit that still overflows scrolls within it; one that fits
// (or is within the overlap band of being so, or is already at its foot)
// advances to the next/prev page instead.
void ViewerWidget::onPageDown() {
    if (!m_controller || !m_controller->hasDocument())
        return;
    QScrollBar* vBar = m_scrollArea->verticalScrollBar();
    if (m_controller->isPagedMode()) {
        const int first = m_controller->unitFirst(m_controller->currentPage());
        const int maxY = m_controller->maxScrollOffsetYForUnit(first);
        if (m_controller->unitRequiresVerticalScroll(first) && scrollYValue() < maxY) {
            vBar->setValue(std::min(scrollYValue() + m_controller->pageBlockStep(), maxY));
            return;
        }
        if (m_controller->nextPage()) {
            m_suppressScrollTracking = true;
            vBar->setValue(0);
            m_suppressScrollTracking = false;
        }
        return;
    }
    vBar->setValue(std::min(scrollYValue() + m_controller->pageBlockStep(),
                            m_controller->maxScrollOffset()));
}

void ViewerWidget::onPageUp() {
    if (!m_controller || !m_controller->hasDocument())
        return;
    QScrollBar* vBar = m_scrollArea->verticalScrollBar();
    if (m_controller->isPagedMode()) {
        if (m_controller->unitRequiresVerticalScroll(
                m_controller->unitFirst(m_controller->currentPage())) && scrollYValue() > 0) {
            vBar->setValue(std::max(scrollYValue() - m_controller->pageBlockStep(), 0));
            return;
        }
        if (m_controller->prevPage()) {
            m_suppressScrollTracking = true;
            vBar->setValue(0);
            m_suppressScrollTracking = false;
        }
        return;
    }
    vBar->setValue(std::max(scrollYValue() - m_controller->pageBlockStep(), 0));
}

void ViewerWidget::onFirstPage() {
    if (m_controller) m_controller->firstPage();
}

void ViewerWidget::onLastPage() {
    if (m_controller) m_controller->lastPage();
}

void ViewerWidget::onZoomIn() {
    if (!m_controller) return;
    m_scrollArea->verticalScrollBar()->setValue(m_controller->zoomIn(scrollYValue()));
}

void ViewerWidget::onZoomOut() {
    if (!m_controller) return;
    m_scrollArea->verticalScrollBar()->setValue(m_controller->zoomOut(scrollYValue()));
}

void ViewerWidget::onZoomOriginal() {
    if (!m_controller) return;
    m_scrollArea->verticalScrollBar()->setValue(m_controller->setManualZoom(1.0f, scrollYValue()));
}

void ViewerWidget::onCycleFit() {
    if (!m_controller) return;
    m_scrollArea->verticalScrollBar()->setValue(m_controller->cycleFitMode(scrollYValue()));
}

void ViewerWidget::onToggleMode() {
    if (!m_controller) return;
    const int page = m_controller->currentPage();
    m_suppressScrollTracking = true;
    m_controller->toggleMode();
    if (m_controller->isPagedMode()) {
        m_scrollArea->verticalScrollBar()->setValue(0);
        m_suppressScrollTracking = false;
        resizeCanvas();
        return;
    }
    resizeCanvas();
    QTimer::singleShot(0, this, [this, page, target = m_controller->scrollOffsetForPage(page)]() {
        m_scrollArea->verticalScrollBar()->setValue(target);
        m_suppressScrollTracking = false;
    });
}

void ViewerWidget::onTogglePresentation() {
    if (!m_controller || !m_controller->hasDocument())
        return;
    // Mirror onToggleMode: keep the same unit in view while the spread shape
    // changes. Paged resets to a clean origin; continuous re-targets the scroll
    // to the unit's new top so the reader doesn't jump pages.
    m_suppressScrollTracking = true;
    m_controller->cyclePagePresentation();
    if (m_controller->isPagedMode()) {
        m_scrollArea->verticalScrollBar()->setValue(0);
        m_scrollArea->horizontalScrollBar()->setValue(0);
        m_suppressScrollTracking = false;
        resizeCanvas();
        return;
    }
    // Re-target to the POST-cycle unit top (issue #20): the pre-cycle current
    // page is truncated to the old unit's first page, which under the new
    // pairing can sit in an earlier unit and would strand the anchor there.
    const int target =
        m_controller->scrollOffsetForPage(m_controller->currentPage());
    resizeCanvas();
    QTimer::singleShot(0, this, [this, target]() {
        m_scrollArea->verticalScrollBar()->setValue(target);
        m_suppressScrollTracking = false;
    });
}

void ViewerWidget::focusFind() {
    // Called from the host's ListSearchDialog (Ctrl+F in the lister) and from
    // our own Ctrl+F shortcut. The embedded panel may never have had keyboard
    // focus, so make sure the top-level accepts input before (and while)
    // steering focus at the search box.
    static const bool keyDebug = qEnvironmentVariableIsSet("WLX_KEY_DEBUG");
    if (keyDebug) {
        qWarning() << "[WLX] focusFind invoked";
        if (m_toolbar)
            m_toolbar->setText(toolbar::Control::FindStatus, QStringLiteral("FOC"));
    }
    if (QWidget* win = window()) {
        win->raise();
        win->activateWindow();
    }
    setFocus(Qt::ShortcutFocusReason);
    if (m_toolbar)
        m_toolbar->focusFind();
}

void ViewerWidget::onFocusFind() {
    focusFind();
}

void ViewerWidget::nextMatch() {
    m_toolbarPresenter.onFindNext();
}

void ViewerWidget::prevMatch() {
    m_toolbarPresenter.onFindPrev();
}

void ViewerWidget::onRotateCw() {
    if (!m_controller) return;
    m_scrollArea->verticalScrollBar()->setValue(m_controller->rotateCw(scrollYValue()));
}

void ViewerWidget::onRotateCcw() {
    if (!m_controller) return;
    m_scrollArea->verticalScrollBar()->setValue(m_controller->rotateCcw(scrollYValue()));
}

void ViewerWidget::copySelection() {
    if (!m_controller || !m_controller->hasSelection())
        return;
    const QString text = m_controller->selectedText();
    static const bool keyDebug = qEnvironmentVariableIsSet("WLX_KEY_DEBUG");
    if (keyDebug) {
        qWarning() << "[WLX] copySelection chars=" << text.size();
        if (m_toolbar)
            m_toolbar->setText(toolbar::Control::FindStatus, QStringLiteral("CPY"));
    }
    if (!text.isEmpty())
        QGuiApplication::clipboard()->setText(text);
}

void ViewerWidget::onEscapePressed() {
    if (m_controller && m_controller->hasSelection()) {
        clearSelectionUi();
        return; // Esc clears the selection; a second Esc exits the viewer.
    }
    m_controller->clearSearch();
    if (m_controller->searchActive()) {
        m_canvas->update();
        return;
    }
    onExitRequested();
}

// Continuous-mode keyboard scroll helpers (mirrors ViewerWin32:pageJumpContinuous
// and the kKeyboardStepPx/Home/End scrolls). Paged mode routes through the
// page-oriented slots instead, so these only ever touch the scrollbar.
void ViewerWidget::pageJumpContinuous(int delta) {
    if (!m_controller)
        return;
    // Unit-aware step (issue #20): in a double-page presentation both members
    // of a unit share one row, so a raw page+delta lands on the same scroll
    // offset and the key looks dead. scrollStepPage moves whole units there and
    // is identical to page+delta in Single mode. Mirrors the toolbar Prev/Next.
    const int page = m_controller->pageAtScrollOffset(scrollYValue());
    const int out = m_controller->scrollStepPage(page, delta);
    stepVerticalTo(m_controller->scrollOffsetForPage(out));
}

void ViewerWidget::stepVertical(int deltaPx) {
    QScrollBar* vBar = m_scrollArea ? m_scrollArea->verticalScrollBar() : nullptr;
    if (vBar)
        vBar->setValue(vBar->value() + deltaPx);
}

void ViewerWidget::stepVerticalTo(int y) {
    QScrollBar* vBar = m_scrollArea ? m_scrollArea->verticalScrollBar() : nullptr;
    if (vBar)
        vBar->setValue(qBound(vBar->minimum(), y, vBar->maximum()));
}

void ViewerWidget::clearSelectionUi() {
    if (m_selecting)
        endSelectionGesture();
    if (m_controller)
        m_controller->clearSelection();
    if (m_canvas)
        m_canvas->update();
}

// Mouse events are delivered to the widget under the pointer, which inside the
// scroll area is usually the canvas, but the app-level event filter can also
// see them targeted at the scroll-area viewport (and the host's own widgets).
// QMouseEvent::position() is relative to the receiving widget, so convert to
// CANVAS coordinates up front: a viewport-relative point that ignores the
// canvas's scroll/centering placement would shift every hit test by the
// current scroll offset (selection lands higher/lower the deeper you scroll).
QPoint ViewerWidget::eventPosForCanvas(const QMouseEvent* event, const QObject* obj) const {
    if (!event || !m_canvas)
        return QPoint();
    const QPoint local = event->position().toPoint();
    if (obj == m_canvas)
        return local;                       // already canvas coordinates
    if (obj == m_scrollArea->viewport())
        return m_canvas->mapFrom(m_scrollArea->viewport(), local);
    return m_canvas->mapFromGlobal(event->globalPosition().toPoint());
}

QPointF ViewerWidget::widgetToCanvas(const QPoint& pos) const {
    if (m_controller->isPagedMode()) {
        // The unit is centered as one group, so the page-specific term cancels
        // and the mapping only needs the unit origin. Use the CANVAS size,
        // exactly like the paint code pagedUnitCanvasOffset(c, size()): when an
        // overflowing unit grows the canvas beyond the viewport, centering
        // against the viewport would shift the hit test by half the overflow.
        const QRect r1 = m_controller->pageRect(m_controller->unitFirst(m_controller->currentPage()));
        if (r1.isValid() && m_canvas) {
            const QSize canvasSize = m_canvas->size();
            const QSize unit = pagedUnitLayoutSize(m_controller.get());
            if (!unit.isEmpty()) {
                // pagedUnitCanvasOffset returns the paint translation used by
                // the canvas (unit centered against the CANVAS size, page-local
                // rects already carry the r1 term). The inverse mapping is the
                // raw offset: pos - org. Adding r1 back here would double-count
                // the first page's centering offset.
                const QPointF org = pagedUnitCanvasOffset(m_controller.get(), canvasSize);
                return QPointF(pos.x() - org.x(), pos.y() - org.y());
            }
        }
        const QRect pr = m_controller->pageRect(m_controller->currentPage());
        const QSize canvasSize = m_canvas ? m_canvas->size()
                                          : m_scrollArea->viewport()->size();
        const int dx = (canvasSize.width() - pr.width()) / 2;
        const int dy = (canvasSize.height() - pr.height()) / 2;
        return QPointF(pos.x() - dx + pr.x(), pos.y() - dy + pr.y());
    }
    return QPointF(pos.x(), pos.y());
}

int ViewerWidget::pageAtCanvas(const QPointF& canvasPt) const {
    if (m_controller->isPagedMode()) {
        // Any unit member can be the target of a selection/drag; the unit-first
        // fallback preserves the old single-page behavior for margins.
        const int first = m_controller->unitFirst(m_controller->currentPage());
        const int last = m_controller->unitLast(first);
        for (int page = first; page <= last; ++page) {
            if (m_controller->pageRect(page).contains(canvasPt.toPoint()))
                return page;
        }
        return m_controller->currentPage();
    }
    for (int page = 1; page <= m_controller->pageCount(); ++page) {
        if (m_controller->pageRect(page).contains(canvasPt.toPoint()))
            return page;
    }
    return -1;
}

bool ViewerWidget::startSelection(const QPoint& pos) {
    if (!m_controller)
        return false;
    const QPointF canvasPt = widgetToCanvas(pos);
    const int page = pageAtCanvas(canvasPt);
    static const bool keyDebug = qEnvironmentVariableIsSet("WLX_KEY_DEBUG");
    if (keyDebug) {
        qWarning() << "[WLX] sel press pos=" << pos
                   << "canvasPt=" << canvasPt.x() << canvasPt.y()
                   << "page=" << page
                   << "canvas=" << m_canvas->size().width() << "x" << m_canvas->size().height()
                   << "vp=" << m_scrollArea->viewport()->size().width()
                             << "x" << m_scrollArea->viewport()->size().height()
                   << "scrollY=" << scrollYValue()
                   << "paged=" << (m_controller->isPagedMode() ? 1 : 0);
    }
    if (page < 1 || !m_controller->pageHasText(page))
        return false;
    const int word = m_controller->wordAtCanvas(page, canvasPt,
                                                viewer_settings::kSelectionHitTolerancePx);
    if (word < 0)
        return false; // empty area -> pan gesture proceeds
    static const bool dbg = qEnvironmentVariableIsSet("WLX_KEY_DEBUG");
    if (dbg) {
        const QRectF wb = m_controller->wordRectOnCanvas(page, word);
        qWarning() << "[WLX] sel word idx=" << word
                   << "rect=" << wb.x() << wb.y() << wb.width() << wb.height();
        if (m_toolbar)
            m_toolbar->setText(toolbar::Control::FindStatus,
                               QString::asprintf("p%02d %03d,%03d", page,
                                                 qRound(canvasPt.x()), qRound(canvasPt.y())));
    }
    const int ch = m_controller->charAtCanvas(page, word, canvasPt);
    m_controller->beginSelection(page, word, ch);
    m_selecting = true;
    setCursor(Qt::IBeamCursor);
    return true;
}

void ViewerWidget::extendSelection(const QPoint& pos) {
    if (!m_selecting)
        return;
    const QPointF canvasPt = widgetToCanvas(pos);
    int page = pageAtCanvas(canvasPt);
    if (page < 1)
        page = m_controller->currentPage();
    const int word = m_controller->wordAtCanvas(page, canvasPt); // nearest while dragging
    if (word < 0)
        return;
    const int ch = m_controller->charAtCanvas(page, word, canvasPt);
    m_controller->updateSelection(page, word, ch);
    if (m_canvas)
        m_canvas->update();
}

void ViewerWidget::endSelectionGesture() {
    if (!m_selecting)
        return;
    m_selecting = false;
    m_controller->endSelection();
    setCursor(Qt::ArrowCursor);
}

// Re-applies the hover cursor for the current pointer position. Called when the
// Ctrl state changes so the link hand appears/disappears without a mouse move.
// No-op when the pointer is not over the document canvas.
void ViewerWidget::refreshHoverCursor() {
    if (!m_controller || !m_controller->hasDocument() || m_dragging || m_selecting)
        return;
    // No QCursor::pos()/QApplication::widgetAt/mapFromGlobal here: on Wayland
    // (and towards other-toolkit hosts) global cursor queries are unreliable,
    // so we use the last pointer position captured from a MouseMove targeted at
    // our canvas. Fall back to the viewport-tracked delta otherwise.
    if (!m_hoverPosValid || !m_canvas)
        return;
    const QPoint pos = m_lastHoverPos;
    if (!m_canvas->rect().contains(pos))
        return;
    const QPointF canvasPt = widgetToCanvas(pos);
    const int page = pageAtCanvas(canvasPt);
    const bool ctrl = m_ctrlDown;
    if (page >= 1 && ctrl &&
        m_controller->linkAt(page, canvasPt, viewer_settings::kLinkHitTolerancePx) >= 0) {
        setCursor(Qt::PointingHandCursor);
        return;
    }
    const bool overText = page >= 1 && m_controller->pageHasText(page) &&
                          m_controller->wordAtCanvas(page, canvasPt,
                              viewer_settings::kSelectionHitTolerancePx) >= 0;
    setCursor(overText ? Qt::IBeamCursor : Qt::ArrowCursor);
}

void ViewerWidget::keyPressEvent(QKeyEvent* event) {
    if (onControlKey(event))
        return;
    QFrame::keyPressEvent(event);
}

// Bare Ctrl+letter handling that must work even when the host (Total
// Commander / Double Commander) binds the same key to its own application
// action, which would starve the matching QShortcut (QShortcut resolves at a
// lower priority than host actions). Mirrors the Win32 native key handler.
// Called from both the event filter (page area focus) and keyPressEvent
// (focus on this widget or a non-consuming descendant).
bool ViewerWidget::onControlKey(QKeyEvent* event) {
    if (!event)
        return false;
    // Test bit rather than matching the modifier mask exactly: the host window
    // system can attach extra layout/keysym bits, and an exact-equality gate
    // would silently drop the combo.
    if (!event->modifiers().testFlag(Qt::ControlModifier))
        return false;
    if (event->key() == Qt::Key_F) {
        focusFind();
        return true;
    }
    if (event->key() == Qt::Key_C) {
        copySelection();
        return true;
    }
    return false;
}

void ViewerWidget::wheelEvent(QWheelEvent* event) {
    if (m_controller && m_controller->isPagedMode()) {
        if (event->modifiers().testFlag(Qt::ControlModifier)) {
            event->accept(); // Ctrl+wheel zoom is handled in the event filter
            return;
        }
        if (event->angleDelta().y() < 0)
            m_controller->nextPage();
        else if (event->angleDelta().y() > 0)
            m_controller->prevPage();
        event->accept();
        return;
    }
    QFrame::wheelEvent(event);
}

void ViewerWidget::onVerticalScrollChanged(int value) {
    if (m_suppressScrollTracking)
        return;
    if (!m_controller || !m_controller->hasDocument() || m_controller->isPagedMode())
        return;
    m_controller->setScrollAnchor(value);
    const int page = m_controller->pageAtScrollOffset(value);
    if (page != m_controller->currentPage()) {
        m_controller->trackCurrentPage(page);
        m_sidebarPresenter.onPageChanged(page);
    }
    // Keep the toolbar Prev/Next enablement in sync with the new anchor: the
    // notify fired during goToPage refreshed against the pre-scroll position.
    m_toolbarPresenter.refreshState();
    m_controller->trimRenderCache(value);
}

bool ViewerWidget::eventFilter(QObject* obj, QEvent* event) {
    // Application-wide key interception. This eventFilter is installed on
    // QCoreApplication as well as on the canvas/scroll-area, so a key press
    // reaches us BEFORE Qt's QShortcutMap (which would otherwise hand keys to
    // a QShortcut the host registered earlier — Double Commander binds
    // Left/Right to its panel navigation). Mirror the Win32 WM_KEYDOWN
    // handler by taking every key aimed at our window, no matter which widget
    // inside it holds keyboard focus; text inputs (search/page boxes) keep
    // their own keys so the caret and in-box Ctrl+C keep working.
    const bool isKey = event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease;
    if (isKey) {
        auto* ke = static_cast<QKeyEvent*>(event);

        // WLX_KEY_DEBUG=1: report every key that reaches us so host/keyboard
        // layer issues are observable. The status label is otherwise unused
        // when no search is active, and the override is opt-in.
        static const bool keyDebug = qEnvironmentVariableIsSet("WLX_KEY_DEBUG");
        if (keyDebug && event->type() == QEvent::KeyPress && m_toolbar) {
            QString m = ke->modifiers().testFlag(Qt::ControlModifier) ? "Ctrl+" : QString();
            if (ke->modifiers().testFlag(Qt::AltModifier)) m += "Alt+";
            if (ke->modifiers().testFlag(Qt::ShiftModifier)) m += "Shift+";
            const QString name =
                ke->key() == Qt::Key_Control ? "Ctrl" : QString("%1").arg(ke->key(), 0, 16);
            m_toolbar->setText(toolbar::Control::FindStatus,
                               (m + name).left(12));
        }

        if (ke->key() == Qt::Key_Control) {
            // Holding/releasing Ctrl changes the link cursor even without a
            // mouse move or a canvas-focus event, so refresh for ANY Ctrl
            // key event (refreshHoverCursor already no-ops unless the pointer
            // is over our document canvas). Track the state from the raw event
            // (press vs release) rather than QGuiApplication::keyboardModifiers,
            // which on Wayland/embedded hosts may still report the released
            // modifier or lag behind the actual hardware state.
            m_ctrlDown = (event->type() == QEvent::KeyPress);
            refreshHoverCursor();
            return false; // pass the bare modifier through to the host
        }

        QWidget* target = qobject_cast<QWidget*>(obj);
        const bool inOurWindow = target && target->window() == window();
        // Widgets that own their own keys keep them: text fields, the sidebar
        // outline (QTreeWidget is a QAbstractItemView), page/search spin-boxes,
        // dropdowns. Only the neutral page area (canvas/scroll-area/frame) is a
        // candidate for document navigation keys, otherwise the sidebar tree's
        // arrow navigation and the edit boxes' caret movement would be hijacked.
        const bool consumesKeys = target &&
            (qobject_cast<QLineEdit*>(target) != nullptr ||
             qobject_cast<QTextEdit*>(target) != nullptr ||
             qobject_cast<QPlainTextEdit*>(target) != nullptr ||
             qobject_cast<QAbstractItemView*>(target) != nullptr ||
             qobject_cast<QAbstractSpinBox*>(target) != nullptr ||
             qobject_cast<QComboBox*>(target) != nullptr);
        if (inOurWindow && !consumesKeys &&
            m_controller && m_controller->hasDocument() && isVisible()) {
            if (event->type() == QEvent::KeyRelease)
                return false;
            const bool shift = ke->modifiers().testFlag(Qt::ShiftModifier);
            if (ke->modifiers().testFlag(Qt::ControlModifier)) {
                if (ke->key() == Qt::Key_F) {
                    focusFind();
                    return true;
                }
                if (ke->key() == Qt::Key_C || ke->key() == Qt::Key_Insert) {
                    copySelection();
                    return true;
                }
            }
            switch (ke->key()) {
            case Qt::Key_Right:
                m_controller->isPagedMode() ? onNextPage() : pageJumpContinuous(+1);
                return true;
            case Qt::Key_Left:
                m_controller->isPagedMode() ? onPrevPage() : pageJumpContinuous(-1);
                return true;
            case Qt::Key_PageDown: onPageDown(); return true;
            case Qt::Key_PageUp: onPageUp(); return true;
            case Qt::Key_Space:
                shift ? onPageUp() : onPageDown();
                return true;
            case Qt::Key_Up:
                m_controller->isPagedMode() ? onPrevPage() : stepVertical(-viewer_settings::kKeyboardStepPx);
                return true;
            case Qt::Key_Down:
                m_controller->isPagedMode() ? onNextPage() : stepVertical(+viewer_settings::kKeyboardStepPx);
                return true;
            case Qt::Key_Home:
                m_controller->isPagedMode() ? onFirstPage() : stepVerticalTo(0);
                return true;
            case Qt::Key_End:
                m_controller->isPagedMode() ? onLastPage()
                    : stepVerticalTo(m_controller->maxScrollOffset());
                return true;
            case Qt::Key_V:
                shift ? onCycleFit() : onToggleMode();
                return true;
            case Qt::Key_B:
                shift ? onToggleFavorite() : onTogglePresentation();
                return true;
            case Qt::Key_R:
                shift ? onRotateCcw() : onRotateCw();
                return true;
            case Qt::Key_Escape: onEscapePressed(); return true;
            case Qt::Key_F12: onSidebarToggle(); return true;
            case Qt::Key_F3:
                // F3 = next search match, Shift+F3 = previous. Mirrors the
                // toolbar Find buttons (same presenter path) so the shortcuts
                // and the UI never diverge.
                shift ? prevMatch() : nextMatch();
                return true;
            case Qt::Key_Plus:
            case Qt::Key_Equal: onZoomIn(); return true;
            case Qt::Key_Minus: onZoomOut(); return true;
            case Qt::Key_0:
                if (ke->modifiers().testFlag(Qt::KeypadModifier)) {
                    onZoomOriginal();
                    return true;
                }
                break; // top-row '0' is not a shortcut; leave it to the host
            case Qt::Key_Slash: onZoomOriginal(); return true;
            default: break;
            }
        }
    }

    if (!m_controller || !m_controller->hasDocument()) {
        if (m_dragging) {
            m_dragging = false;
            unsetCursor();
        }
        return QFrame::eventFilter(obj, event);
    }

    switch (event->type()) {
    case QEvent::KeyPress: {
        auto* ke = static_cast<QKeyEvent*>(event);
        // Holding/releasing Ctrl changes the link cursor even without a mouse
        // move, which would otherwise not re-run the hover branch.
        if (ke->key() == Qt::Key_Control) {
            m_ctrlDown = true;
            refreshHoverCursor();
        }
        if (onControlKey(ke))
            return true;
        break;
    }
    case QEvent::KeyRelease: {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Control) {
            m_ctrlDown = false;
            refreshHoverCursor();
        }
        break;
    }
    case QEvent::MouseButtonPress: {
        if (obj != m_canvas && obj != m_scrollArea->viewport())
            break; // a foreign host widget; not a document hit
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton)
            break;
        const QPoint pos = eventPosForCanvas(me, obj);
        // First pointer contact must claim keyboard focus for the viewer
        // subtree or the host keeps directing every keystroke at itself.
        m_canvas->setFocus(Qt::MouseFocusReason);
        // Ctrl+click follows a hyperlink, taking precedence over text selection
        // and drag-pan (see viewer-hyperlinks).
        if (me->modifiers().testFlag(Qt::ControlModifier)) {
            const QPointF canvasPt = widgetToCanvas(pos);
            const int page = pageAtCanvas(canvasPt);
            if (page >= 1) {
                const int link =
                    m_controller->linkAt(page, canvasPt, viewer_settings::kLinkHitTolerancePx);
                if (link >= 0) {
                    m_scrollArea->verticalScrollBar()->setValue(
                        m_controller->followLink(page, link, scrollYValue()));
                    return true;
                }
            }
        }
        if (startSelection(pos))
            return true;
        if (m_controller->isPagedMode()) {
            const QSize unit = pagedUnitLayoutSize(m_controller.get());
            const QSize vp = m_scrollArea->viewport()->size();
            const bool overflows = unit.isValid() && !unit.isEmpty() &&
                                   (unit.width() > vp.width() || unit.height() > vp.height());
            if (!overflows)
                break;
        }
        m_dragging = true;
        m_lastMousePos = me->globalPosition();
        setCursor(Qt::PointingHandCursor);
        return true;
    }
    case QEvent::MouseMove: {
        if (obj != m_canvas && obj != m_scrollArea->viewport())
            break; // hover/selection only tracks our document surface
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint pos = eventPosForCanvas(me, obj);
        // Cache the local pointer position for refreshHoverCursor (Ctrl
        // transitions happen without a mouse move). Only trust positions
        // targeted at our document area.
        if (obj == m_canvas || obj == m_scrollArea->viewport()) {
            m_lastHoverPos = pos;
            m_hoverPosValid = true;
        }
        if (m_selecting) {
            extendSelection(pos);
            return true;
        }
if (!m_dragging) {
            if (m_controller && m_controller->hasDocument()) {
                const QPointF canvasPt = widgetToCanvas(pos);
                const int page = pageAtCanvas(canvasPt);
                // Pointing hand over a link only while the activation modifier
                // (Ctrl) is held; otherwise a link lies over text, so the
                // I-beam wins (viewer-hyperlinks).
                const bool overLink =
                    page >= 1 && me->modifiers().testFlag(Qt::ControlModifier) &&
                    m_controller->linkAt(page, canvasPt,
                                         viewer_settings::kLinkHitTolerancePx) >= 0;
                if (overLink) {
                    setCursor(Qt::PointingHandCursor);
                } else {
                    const bool overText = page >= 1 && m_controller->pageHasText(page) &&
                                          m_controller->wordAtCanvas(page, canvasPt,
                                              viewer_settings::kSelectionHitTolerancePx) >= 0;
                    setCursor(overText ? Qt::IBeamCursor : Qt::ArrowCursor);
                }
            }
            break;
        }
        // Track the pointer in SCREEN coordinates: the canvas moves under the
        // cursor as the view scrolls, so widget-relative positions would
        // double-count the motion and make the drag jump (the Win32 backend
        // avoids this because captured client coordinates are window-fixed).
        const QPointF gpos = me->globalPosition();
        const QPointF delta = m_lastMousePos - gpos;
        m_lastMousePos = gpos;
        QScrollBar* vBar = m_scrollArea->verticalScrollBar();
        QScrollBar* hBar = m_scrollArea->horizontalScrollBar();
        vBar->setValue(vBar->value() + qRound(delta.y()));
        // Horizontal pan only while the content genuinely overflows: a
        // fit-width spread can exceed the viewport by a sub-band rounding
        // overshoot (the inter-page gap is not scaled), which must not make the
        // page draggable sideways.
        if (m_controller->isPagedMode()) {
            if (m_controller->maxScrollOffsetXForUnit(
                    m_controller->unitFirst(m_controller->currentPage())) > 0)
                hBar->setValue(hBar->value() + qRound(delta.x()));
        } else if (m_controller->maxScrollOffsetX() > 0) {
            hBar->setValue(hBar->value() + qRound(delta.x()));
        }
        return true;
    }
    case QEvent::MouseButtonRelease: {
        if (obj != m_canvas && obj != m_scrollArea->viewport())
            break;
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton)
            break;
        if (m_selecting) {
            endSelectionGesture();
            return true;
        }
        if (!m_dragging)
            break;
        m_dragging = false;
        unsetCursor();
        return true;
    }
    case QEvent::Wheel: {
        // Ctrl+wheel zooms regardless of mode; the plain wheel is left to the
        // scroll area (continuous) or ViewerWidget::wheelEvent (paged). Only
        // the document surfaces trigger it, so Ctrl+wheel over the toolbar or
        // sidebar keeps its native behavior.
        if (obj != m_canvas && obj != m_scrollArea->viewport())
            break;
        if (!(static_cast<QWheelEvent*>(event)->modifiers()
                  .testFlag(Qt::ControlModifier)))
            break;
        static constexpr int kWheelDelta = QWheelEvent::DefaultDeltasPerStep;
        m_wheelZoomRemainder += static_cast<QWheelEvent*>(event)->angleDelta().y();
        const int steps = m_wheelZoomRemainder / kWheelDelta;
        m_wheelZoomRemainder -= steps * kWheelDelta;
        if (steps > 0) {
            for (int i = 0; i < steps; ++i)
                onZoomIn();
        } else if (steps < 0) {
            for (int i = 0; i < -steps; ++i)
                onZoomOut();
        }
        return true;
    }
    case QEvent::Leave:
        if (obj == m_canvas || obj == m_scrollArea->viewport())
            m_hoverPosValid = false;
        break;
    default:
        break;
    }

    return QFrame::eventFilter(obj, event);
}

bool ViewerWidget::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
    Q_UNUSED(eventType)
    Q_UNUSED(result)

#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_SIZE) {
            int w = LOWORD(msg->lParam);
            int h = HIWORD(msg->lParam);
            if (w > 0 && h > 0) {
                resize(w, h);
                return false;
            }
        }
    }
#else
    Q_UNUSED(message)
#endif

    return QFrame::nativeEvent(eventType, message, result);
}

void ViewerWidget::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    if (m_controller) {
        m_controller->setRenderScale(static_cast<float>(devicePixelRatioF()));
        m_controller->setViewportSize(QSize(width(), height()));
        refreshChrome();
        m_scrollArea->verticalScrollBar()->setValue(m_controller->relayout(scrollYValue()));
    }
    resizeCanvas();
    syncAnimationTimer();
}

void ViewerWidget::syncAnimationTimer() {
    if (m_animTimer)
        m_animTimer->stop();
    if (!m_controller || !m_controller->isAnimating())
        return;
    const int delay = (std::max)(10, m_controller->animationDelayMs());
    if (delay > 0 && m_animTimer)
        m_animTimer->start(delay);
}

void ViewerWidget::onAnimationTick() {
    if (!m_controller || !m_controller->animationTick()) {
        if (m_animTimer)
            m_animTimer->stop();
        return;
    }
    // The controller advanced a frame and invalidated its page cache; repaint
    // the canvas so the new frame decodes (single page -- no relayout needed).
    if (m_canvas)
        m_canvas->update();
    if (m_animTimer)
        m_animTimer->start((std::max)(10, m_controller->animationDelayMs()));
}
