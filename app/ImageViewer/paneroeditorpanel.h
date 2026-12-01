/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITORPANEL_H
#define PANEROEDITORPANEL_H

#include "paneroeditrecipe.h"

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
    explicit PaneroEditorPanel(QWidget *parent);
    void start(const QSize &source, const PaneroEditRecipe &recipe = PaneroEditRecipe());
    void selectCrop(bool crop);
    bool showingCrop() const;
    bool grid() const;
    double ratio() const;
    const PaneroEditRecipe &recipe() const { return m_recipe; }
    bool dirty() const { return !(m_recipe == m_saved); }
    bool canUndo() const { return m_position > 0; }
    bool canRedo() const { return m_position + 1 < m_history.size(); }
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
    PaneroEditRecipe m_recipe;
    PaneroEditRecipe m_saved;
    QVector<PaneroEditRecipe> m_history;
    int m_position = 0;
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
