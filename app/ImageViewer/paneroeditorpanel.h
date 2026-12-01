/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITORPANEL_H
#define PANEROEDITORPANEL_H

#include "paneroeditrecipe.h"
#include "paneroeditsession.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QSlider;
class QSpinBox;
class QTabWidget;
class PaneroHistogram;

class PaneroEditorPanel : public QWidget
{
    Q_OBJECT

public:
    /// Shows and changes @p session, which outlives the panel's controls.
    PaneroEditorPanel(PaneroEditSession *session, QWidget *parent);
    void start(const QSize &source, const PaneroEditRecipe &recipe = PaneroEditRecipe());
    void selectCrop(bool crop);
    bool showingCrop() const;
    bool grid() const;
    double ratio() const;
    const PaneroEditRecipe &recipe() const { return m_session->recipe(); }
    bool dirty() const { return m_session->dirty(); }
    bool canUndo() const { return m_session->canUndo(); }
    bool canRedo() const { return m_session->canRedo(); }
    void markSaved();
    void undo();
    void redo();
    void paste(const PaneroEditRecipe &recipe);
    void rotate(int step);
    void setCrop(const QRectF &crop, bool committed);
    void setHistogramImage(const QImage &image);

Q_SIGNALS:
    void changed();

private:
    void addToneSlider(QFormLayout *layout, const QString &name, int min, int max, int PaneroTone::*field, bool ev = false);
    void change(const PaneroEditRecipe &recipe, bool committed = true);
    void updateControls();
    void updateCropSize();
    void changeRatio();
    void restoreHistoryEntry();
    QSize fixedSize() const;

    QSize m_source;
    PaneroEditSession *m_session;
    bool m_updating = false;

    QTabWidget *m_tabs;
    PaneroHistogram *m_histogram;
    QVector<QPair<QSlider *, int PaneroTone::*>> m_toneSliders;
    QComboBox *m_ratio;
    QCheckBox *m_grid;
    QCheckBox *m_flipHorizontal;
    QCheckBox *m_flipVertical;
    QSlider *m_straighten;
    QWidget *m_fixed;
    QSpinBox *m_width;
    QSpinBox *m_height;
    QSpinBox *m_dpi;
    QComboBox *m_unit;
    QLabel *m_output;
};

#endif
