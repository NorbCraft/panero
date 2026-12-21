/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFVIEW_H
#define PANEROPDFVIEW_H

#include "paneropdfdocument.h"

#include <QAbstractScrollArea>
#include <QHash>
#include <QSet>
#include <QTimer>

#include <memory>

class QKeyEvent;
class QMouseEvent;
class QPainter;

/**
 * What a mode draws over the pages and the mouse it takes first (Fill &
 * Sign). Places are normalized to the page as displayed, before the view's
 * turn (as PaneroPdfDocument gives them).
 */
class PaneroPdfViewLayer
{
public:
    virtual ~PaneroPdfViewLayer() = default;
    /// Paints over @p page, shown at @p pageRect (viewport coordinates), above
    /// the viewport's other children.
    virtual void paintPage(QPainter &painter, int page, const QRect &pageRect) = 0;
    /// true: the event is the layer's, the view does nothing with it (no text selection).
    virtual bool mousePress(QMouseEvent *event) = 0;
    virtual bool mouseMove(QMouseEvent *event) = 0;
    virtual bool mouseRelease(QMouseEvent *event) = 0;
    virtual bool keyPress(QKeyEvent *event) = 0;
};

/**
 * The pages of a PDF one below the other (Panero PDF, TOOLS-SPEC §2.1,
 * D-057 P1): zoom (Fit Width, Fit Page, percent, Ctrl+wheel), the view
 * turned in quarter turns, links (internal ones jump, external ones are
 * offered through linkActivated), text selection by dragging (Ctrl+C
 * copies, a double-click selects a word, Ctrl+A the page's text) and search
 * hits. As in Adobe Reader (the owner's wish on 0.8.0~dev.1) the left button
 * either selects text (Select) or moves the pages (Hand); the middle button
 * always moves them, and the right button offers Copy, Select All and both.
 *
 * Pages are rendered on worker threads at the screen's resolution, the
 * visible ones first and two more on each side; the others are dropped from
 * the cache. Until a page arrives at the new zoom its last picture is shown
 * scaled, so zooming never shows empty pages.
 */
class PaneroPdfView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    enum class Fit { None, Width, Page };
    /// What dragging with the left button does.
    enum class Pointer { Select, Hand };

    explicit PaneroPdfView(QWidget *parent = nullptr);
    ~PaneroPdfView() override;

    void setDocument(const std::shared_ptr<PaneroPdfDocument> &document);
    std::shared_ptr<PaneroPdfDocument> document() const { return m_document; }

    int currentPage() const { return m_currentPage; }
    /// Scrolls so that @p page shows from @p top (0..1 of the page) at the top.
    void goToPage(int page, qreal top = 0);

    void setFit(Fit fit);
    Fit fit() const { return m_fit; }
    /// 1.0 is 100 % (the page at its printed size on this screen).
    void setZoom(qreal zoom);
    qreal zoom() const { return m_zoom; }
    int zoomPercent() const;
    void zoomIn();
    void zoomOut();

    /// The view's turn in quarter turns clockwise (the file is not changed).
    void rotateView(int quarterTurns);
    int viewRotation() const { return m_rotation; }

    /// Search hits per page (normalized rectangles) and the current one.
    void setHits(const QHash<int, QList<QRectF>> &hits);
    void setCurrentHit(int page, const QRectF &hit);
    /// Print mode: pages marked false are faded (they are not printed); empty: none.
    void setPrintedPages(const QVector<bool> &printed);

    void setPointer(Pointer pointer);
    Pointer pointer() const { return m_pointer; }
    /// Selects the whole text of the current page (Ctrl+A).
    void selectPageText();
    bool hasSelection() const { return !m_selection.isEmpty(); }
    QString selectedText() const;
    void copySelection() const;
    void clearSelection();
    /// The page's place on the screen (global coordinates), for the window tests' trace.
    QRect globalPageRect(int page) const;

    /// A mode's layer over the pages (nullptr: none); the view does not own it.
    /// It paints on a see-through widget above the viewport's other children
    /// (a mode's field editors); call again after adding children to keep it on top.
    void setLayer(PaneroPdfViewLayer *layer);
    /// The page's place in the viewport.
    QRect pageRect(int page) const;
    /// @p normalized on @p page, in viewport coordinates (the view's turn applied).
    QRectF mapToView(int page, const QRectF &normalized) const;
    QPointF mapToView(int page, const QPointF &normalized) const;
    /// The page under @p point (viewport) and the place on it; with
    /// @p nearest the closest page and place when @p point is beside them.
    /// False when there is none.
    bool mapFromView(const QPoint &point, int *page, QPointF *normalized, bool nearest = false) const;
    /// The first and last page that show.
    QPair<int, int> visiblePages() const;
    /// Logical pixels per point at the zoom.
    qreal pixelsPerPoint() const { return scale(); }
    /// The selected words' boxes (normalized), by page in reading order.
    QList<QPair<int, QRectF>> selectionBoxes() const;

Q_SIGNALS:
    void pageRendered(int page);
    void currentPageChanged(int page);
    void zoomChanged();
    void linkActivated(const QString &url);
    void selectionChanged();
    /// Select or Hand was chosen in the view (its menu, H or V).
    void pointerChanged();
    /// A selection was made with the mouse (a drag or a double-click).
    void selectionFinished();
    /// The pages moved on the screen (scroll, zoom, size, turn).
    void layoutChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    /// Paints the layer above the viewport's children.
    class LayerOverlay : public QWidget
    {
    public:
        explicit LayerOverlay(PaneroPdfView *view);

    protected:
        void paintEvent(QPaintEvent *event) override;

    private:
        PaneroPdfView *m_view;
    };

    void paintLayer(QPainter &painter, const QRect &area);

    struct Rendered {
        QImage image;
        qreal scale = 0; ///< pixels per point it was rendered for
        int rotation = 0;
    };
    struct Place {
        int page = -1;
        QPointF point; ///< normalized on the page
    };
    struct WordRef {
        int page;
        int index;
    };

    qreal scale() const; ///< logical pixels per point
    qreal fitScale(Fit fit) const;
    QSizeF displayedSize(int page) const; ///< in points, the view's turn applied
    void relayout(bool keepPosition = true);
    Place placeAt(const QPoint &point, bool nearest) const;
    int pageAt(int y) const;
    void updateCurrentPage();
    void scheduleWork();
    void startWork();
    void requestPageInfo(int page);
    int wordAt(const Place &place, bool nearest) const;
    void selectRange(const WordRef &from, const WordRef &to);
    const PaneroPdfDocument::Link *linkAt(const QPoint &point) const;
    void updateCursor(const QPoint &point);
    QColor backgroundColour() const;

    std::shared_ptr<PaneroPdfDocument> m_document;
    QVector<QRect> m_layout; ///< page rectangles in content coordinates
    QSize m_contentSize;
    Fit m_fit = Fit::Width;
    qreal m_zoom = 1.0;
    int m_rotation = 0;
    int m_currentPage = 0;

    QHash<int, Rendered> m_pages;
    QSet<int> m_rendering;
    QHash<int, QList<PaneroPdfDocument::Word>> m_words;
    QHash<int, QList<PaneroPdfDocument::Link>> m_links;
    QSet<int> m_infoLoading;
    QTimer m_work;
    quint64 m_generation = 0; ///< a new document drops older results

    QHash<int, QList<QRectF>> m_hits;
    int m_hitPage = -1;
    QRectF m_hit;
    QVector<bool> m_printed;

    QList<WordRef> m_selection;
    Place m_pressPlace;
    QPoint m_pressPoint;
    bool m_selecting = false;
    bool m_dragged = false;
    Pointer m_pointer = Pointer::Select;
    bool m_panning = false; ///< the Hand, or the middle button
    QPoint m_panScroll; ///< the scroll bars when the pages were taken
    int m_selectAllPage = -1; ///< Ctrl+A waits for this page's words
    PaneroPdfViewLayer *m_layer = nullptr;
    LayerOverlay *m_overlay = nullptr;
};

#endif // PANEROPDFVIEW_H
