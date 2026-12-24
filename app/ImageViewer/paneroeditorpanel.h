/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITORPANEL_H
#define PANEROEDITORPANEL_H

#include "paneroeditrecipe.h"
#include "paneroeditsession.h"

#include <QFutureWatcher>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QButtonGroup;
class QHBoxLayout;
class QPushButton;
class QToolButton;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class QStackedWidget;
class QVBoxLayout;
class PaneroHistogram;
class PaneroSegmented;
class PaneroSlider;
class PaneroChip;
class PaneroSwatch;

/**
 * The editor's panel on the right (dev/REVIEW-2026-12.md 8.2): the tools
 * Adjust, Crop, Resize and Markup (PH-5), each on its own page; the edit header switches
 * between them (layout B, D-040). It shows and changes an edit session; the
 * window renders the result.
 */
class PaneroEditorPanel : public QWidget
{
    Q_OBJECT

public:
    enum class Tool { Adjust, Crop, Resize, Markup };

    /// Shows and changes @p session, which outlives the panel's controls.
    PaneroEditorPanel(PaneroEditSession *session, QWidget *parent);
    void start(const QSize &source, const PaneroEditRecipe &recipe = PaneroEditRecipe());
    void selectTool(Tool tool);
    Tool tool() const;
    void selectCrop(bool crop)
    {
        selectTool(crop ? Tool::Crop : Tool::Adjust);
    }
    bool showingCrop() const
    {
        return tool() == Tool::Crop;
    }
    bool showingMarkup() const
    {
        return tool() == Tool::Markup;
    }
    /// Markup's chosen tool (PaneroMarkupLayer::Select or a
    /// PaneroMarkupItem::Kind), colour and size (1–3).
    int markupTool() const
    {
        return m_markupTool;
    }
    QColor markupColour() const
    {
        return m_markupColour;
    }
    int markupWidth() const
    {
        return m_markupWidth;
    }
    /// The markup drawn on the photo: one undo step.
    void setMarkup(const PaneroMarkup &markup);
    /// Shows the selected item's colour and size (no change of its own).
    void showMarkupStyle(const QColor &colour, int width);
    bool grid() const;
    /// The crop ratio, width/height in pixels; 0 when free.
    double ratio() const;
    /// True while the Angle slider is dragged (the canvas shows a fine grid).
    bool straightening() const { return m_straightening; }
    /// Ends the crop tool keeping its changes (Enter, a double-click, Apply).
    void applyCrop();
    /// Ends the crop tool undoing its changes since it was opened (Esc).
    void cancelCrop();
    const PaneroEditRecipe &recipe() const { return m_session->recipe(); }
    bool dirty() const { return m_session->dirty(); }
    bool canUndo() const { return m_session->canUndo(); }
    bool canRedo() const { return m_session->canRedo(); }
    void markSaved();
    void undo();
    void redo();
    void paste(const PaneroEditRecipe &recipe);
    void rotate(int step);
    void flip(bool horizontal);
    void setCrop(const QRectF &crop, bool committed);
    void setHistogramImage(const QImage &image);
    /// A smaller copy of the photo, for Auto Light and Auto Colour.
    void setAutoSource(const QImage &image);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void changed();
    void toolChanged(PaneroEditorPanel::Tool tool);
    /// Markup's tool, colour or size was chosen.
    void markupStyleChanged();

private:
    QWidget *createAdjustPage();
    QWidget *createCropPage();
    QWidget *createResizePage();
    QWidget *createMarkupPage();
    void chooseMarkupTool(int tool);
    void updateMarkupStyle();
    PaneroSlider *addToneSlider(QVBoxLayout *layout, const QString &name, int PaneroTone::*field, int minimum = -100,
                                int maximum = 100);
    void change(const PaneroEditRecipe &recipe, bool committed = true);
    void updateControls();
    void updateResize();
    void chooseRatio(int chip);
    void applyResize(double width, double height, bool fromHeight);
    void applyScale(double percent);
    QHBoxLayout *autoRow(const QString &title, const QString &name, const QString &tip, bool colour, QWidget *page);
    void runAuto(bool colour);
    QSize cropSize() const;
    QSize orientedSize() const;

    QSize m_source;
    PaneroEditSession *m_session;
    bool m_updating = false;

    QStackedWidget *m_pages;
    PaneroHistogram *m_histogram;
    /// The recipe when the crop tool was opened (Esc returns to it).
    PaneroEditRecipe m_cropStart;
    int m_cropStartStep = 0;
    /// The frame before the angle changed: each angle fits this frame, so
    /// turning back restores it.
    QRectF m_straightenBase;
    bool m_straightening = false;
    bool m_changingAngle = false;
    QVector<QPair<PaneroSlider *, int PaneroTone::*>> m_toneSliders;
    QList<PaneroChip *> m_ratioChips;
    QList<double> m_ratios;
    int m_ratioChip = 0;
    bool m_portrait = false;
    PaneroSegmented *m_orientation;
    QCheckBox *m_grid;
    PaneroSlider *m_straighten;
    QLabel *m_cropInfo;
    QDoubleSpinBox *m_width;
    QDoubleSpinBox *m_height;
    QDoubleSpinBox *m_scale;
    PaneroSlider *m_sharpen;
    PaneroSlider *m_noise;
    PaneroSlider *m_colourNoise;
    QWidget *m_customRow;
    QSpinBox *m_customWidth;
    QSpinBox *m_customHeight;
    QList<QToolButton *> m_autoButtons;
    QImage m_autoSource;
    QFutureWatcher<PaneroTone> m_autoWatcher;
    qint64 m_autoFor = 0; ///< the picture (QImage::cacheKey) Auto measures
    QList<QWidget *> m_sizeRows;
    QList<QWidget *> m_scaleRow;
    QComboBox *m_unit;
    QSpinBox *m_resolution;
    QWidget *m_resolutionRow;
    QLabel *m_resizeInfo;
    QButtonGroup *m_markupTools;
    QList<PaneroSwatch *> m_swatches;
    PaneroSegmented *m_markupSize;
    QPushButton *m_markupClear;
    int m_markupTool = 0; ///< the arrow
    QColor m_markupColour = QColor(230, 40, 40);
    int m_markupWidth = 2;
};

#endif
