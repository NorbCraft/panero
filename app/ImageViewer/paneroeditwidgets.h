/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITWIDGETS_H
#define PANEROEDITWIDGETS_H

#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QAbstractSpinBox;
class QLineEdit;

/**
 * The editor's slider (dev/REVIEW-2026-12.md 8.2): the name and a value
 * field (click to type) above a track with a mark at the default value.
 * Double-click resets it; arrow keys step (Shift: ten steps); the wheel
 * changes it only after it was clicked, while the pointer is on it and
 * the panel is not scrolling; otherwise the wheel scrolls the panel. Colour tracks show what the slider does (blue → amber).
 */
class PaneroSlider : public QWidget
{
    Q_OBJECT

public:
    PaneroSlider(const QString &name, int minimum, int maximum, QWidget *parent = nullptr);
    int value() const
    {
        return m_value;
    }
    /// Shows @p value without emitting a change.
    void setValue(int value);
    void setDefaultValue(int value);
    void setSteps(int single, int page);
    /// The value as text, for example "+0.30" for exposure in hundredths.
    void setFormat(int decimals, const QString &suffix = QString(), bool showSign = true);
    /// Track colours from left to right; none draws a plain track that fills
    /// from the default value.
    void setGradient(const QVector<QColor> &colours);
    /// Called by the panel when it scrolls: the wheel then scrolls on.
    static void noteScrolling();

Q_SIGNALS:
    /// @p committed is false while dragging; true for a finished change.
    void valueChanged(int value, bool committed);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    QRect trackRect() const;
    int valueAt(int x) const;
    int position(int value) const;
    QString text(int value) const;
    void change(int value, bool committed);
    /// Keys and the wheel make one undo step after a short pause.
    void changeSoon(int value);
    void showValue();
    void applyTyped();

    QLabel *m_name;
    QLineEdit *m_field;
    QTimer m_commit;
    QVector<QColor> m_gradient;
    QString m_suffix;
    int m_minimum;
    int m_maximum;
    int m_value = 0;
    int m_default = 0;
    int m_single = 1;
    int m_page = 10;
    int m_decimals = 0;
    int m_wheel = 0;
    bool m_sign = true;
    bool m_dragging = false;
};

/// A rounded, checkable chip (aspect ratios) or segment (tools).
class PaneroChip : public QToolButton
{
public:
    explicit PaneroChip(const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/// One row of exclusive options drawn as a single segmented control.
class PaneroSegmented : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroSegmented(QWidget *parent = nullptr);
    void addOption(const QString &text, const QString &toolTip = QString());
    int current() const;
    void setCurrent(int index);

Q_SIGNALS:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QButtonGroup *m_group;
};

/// The crop tool's straighten, rotate and flip controls and the grid
/// switch, shared by Edit › Crop and the print crop (D-053: one crop). It
/// only reports what was asked; the owner changes its recipe.
class PaneroCropTools : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroCropTools(QWidget *parent = nullptr);
    PaneroSlider *angle() const
    {
        return m_angle;
    }
    QCheckBox *gridBox() const
    {
        return m_grid;
    }

Q_SIGNALS:
    /// The angle slider moved (tenths of a degree); @p committed when let go.
    void angleChanged(int value, bool committed);
    /// A quarter turn: 1 right, −1 left.
    void rotateRequested(int step);
    void flipRequested(bool horizontal);
    void gridToggled(bool on);

private:
    PaneroSlider *m_angle;
    QCheckBox *m_grid;
};

/// A small heading in the editor's panel ("LIGHT", "COLOUR").
QLabel *paneroSectionTitle(const QString &text, QWidget *parent);
/// Styles a number field the Panero way (no arrows, rounded, accent focus).
void paneroStyleField(QAbstractSpinBox *field);

#endif // PANEROEDITWIDGETS_H
