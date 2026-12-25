/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLCHROME_H
#define PANEROTOOLCHROME_H

#include <QFrame>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <functional>

class QAbstractScrollArea;
class QAbstractSpinBox;
class QHBoxLayout;
class QHeaderView;
class QLabel;
class QMenu;
class QPainter;
class QPushButton;
class QStyleOption;
class QToolBar;

/// A rounded, slightly translucent panel in the theme's window colour for
/// controls over the photo; readable in light and dark themes and over black.
class PaneroFloatingPanel : public QWidget
{
public:
    explicit PaneroFloatingPanel(QWidget *parent, int radius = 10);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_radius;
};

/// A flat button for floating controls: no frame, a rounded highlight on
/// hover and press (a circle when @p radius is at least half its height).
class PaneroFlatButton : public QToolButton
{
public:
    PaneroFlatButton(QAction *action, QWidget *parent, int iconSize = 20, int radius = 6);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_radius;
};

/// A button of a tool's bar (PaneroBar) that can do without its name in a narrow window.
class PaneroBarItem
{
public:
    virtual ~PaneroBarItem() {}
    /// Its width with the name, or (@p narrow) with the icon alone where it has one.
    virtual int widthWhen(bool narrow) const = 0;
    /// True when this changed something.
    virtual bool setNarrow(bool narrow) = 0;
};

/// A flat button of a bar: an icon, a name or both, as the bar shows them.
class PaneroBarButton : public QToolButton, public PaneroBarItem
{
public:
    explicit PaneroBarButton(QWidget *parent);
    void applyStyle(Qt::ToolButtonStyle style);
    /// Follows @p bar's icon size and text position from now on.
    void follow(QToolBar *bar);
    QSize sizeHint() const override;
    int widthWhen(bool narrow) const override;
    bool setNarrow(bool narrow) override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Qt::ToolButtonStyle shownStyle(bool narrow) const;
    Qt::ToolButtonStyle m_style = Qt::ToolButtonIconOnly;
    bool m_narrow = false;
};

/**
 * A header bar button drawn in one piece (owner, V3.1 test): Edit with the
 * accent colour, or Zoom and Print with a menu chevron inside the button. Both
 * follow the bar's icon size and text position, so every button of the bar
 * has the same height. Without icons the button shows its text, because
 * Edit is the main command and the zoom level is the information.
 */
class PaneroHeaderButton : public QToolButton, public PaneroBarItem
{
public:
    enum class Kind { Accent, Menu };
    PaneroHeaderButton(Kind kind, QWidget *parent);
    /// Follows @p bar's icon size and text position from now on.
    void follow(QToolBar *bar);
    /// Applies a text position; icons-only shows the text.
    void applyStyle(Qt::ToolButtonStyle style);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
    /// Without its name an accent button is its icon; the others stay as they are.
    int widthWhen(bool narrow) const override;
    bool setNarrow(bool narrow) override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Qt::ToolButtonStyle shownStyle(bool narrow) const;
    Kind m_kind;
    Qt::ToolButtonStyle m_style = Qt::ToolButtonIconOnly; // the bar's
    bool m_narrow = false;
};

/// An icon that always gives a pixmap of the requested size (smaller theme
/// sizes are centred), so labels under icons line up in the header bar.
QIcon paneroUniformIcon(const QIcon &icon);

/**
 * Short messages over the bottom of the photo, since the header bar layout
 * has no status bar (D-037): what was saved or copied, with an optional
 * action such as Undo. A message is shown only after the work it reports
 * has finished.
 */
class PaneroNotice : public PaneroFloatingPanel
{
public:
    /// Floats over @p area, a sibling in the same parent widget.
    PaneroNotice(QWidget *area, QWidget *parent);
    void showMessage(const QString &text, const QString &actionText = QString(), const std::function<void()> &action = {});
    /// Work in progress; appears only if it takes longer than a moment and
    /// stays until replaced or dismissed.
    void showBusy(const QString &text);
    void dismiss();
    /// The message that is shown now; empty while there is none.
    QString text() const;
    /// Space kept free at the bottom of the area (for example for a strip).
    void setBottomMargin(int margin);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void place();
    void present(const QString &text, const QString &actionText, int timeout);
    void traceButton() const;
    QWidget *m_area;
    QLabel *m_text;
    QToolButton *m_action;
    QToolButton *m_close;
    QTimer m_hide;
    QTimer m_delay;
    QString m_busyText;
    std::function<void()> m_callback;
    int m_bottomMargin = 0;
};

/**
 * A tool's status line (TOOLS-SPEC §1.1, K-6): the name in the normal
 * weight, then the position and the facts in a quieter colour; toggles
 * such as the strip's sit at the right end (K-3). The same in every tool.
 */
class PaneroStatusLine : public QStatusBar
{
public:
    explicit PaneroStatusLine(QWidget *parent);
    QLabel *nameLabel() const
    {
        return m_name;
    }
    QLabel *factsLabel() const
    {
        return m_facts;
    }
    /// A flat checkable button at the right end (highlighted when on).
    QToolButton *addToggle(const QIcon &icon);

protected:
    void changeEvent(QEvent *event) override;

private:
    void recolour();
    QLabel *m_name;
    QLabel *m_facts;
};

/**
 * One zoom control (K-4): − · level ⌄ · + in one rounded outline. The
 * level button is the tool's own (its text is the zoom level, its menu
 * the levels).
 */
class PaneroZoomGroup : public QWidget
{
public:
    PaneroZoomGroup(QAction *zoomOut, QToolButton *level, QAction *zoomIn, QWidget *parent);
    /// Its commands as a menu's, for a bar without room for it.
    void fill(QMenu *menu) const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QAction *m_out;
    QAction *m_in;
    QToolButton *m_level;
};

/// Thin scroll bars without arrows for a tool's side panels (K-5).
void paneroThinScrollBars(QAbstractScrollArea *area);
/// Panero's sort arrow in a column header, the same with every style: ^ ascending,
/// v descending. Draws QStyle::PE_IndicatorHeaderArrow's option.
void paneroPaintSortArrow(QPainter *painter, const QStyleOption *option);
/// The same arrow in the header of a list of the tool kit (the panels have it from
/// KrStyleProxy).
void paneroSortArrows(QHeaderView *header);
/// A flat text button in the accent colour for a panel's secondary
/// commands, such as Reset (K-5).
void paneroFlatTextButton(QPushButton *button);
/// A small heading in a tool's side panel ("LIGHT", "PRINT TO").
QLabel *paneroSectionTitle(const QString &text, QWidget *parent);
/// Styles a number field the Panero way (no arrows, rounded, accent focus).
void paneroStyleField(QAbstractSpinBox *field);
/// @p field between − and + (Copies, Gap).
QWidget *paneroStepper(QAbstractSpinBox *field, QWidget *parent);

/**
 * A notice under a side panel: a tinted bar with an icon, the text and
 * buttons for its actions ("Sent to Office.", an error). KMessageWidget
 * follows the highlight colour in Panero, so errors and successes looked
 * alike. Hidden until a text is set and it is shown.
 */
class PaneroPanelNotice : public QFrame
{
public:
    enum Type { Information, Positive, Warning, Error };

    explicit PaneroPanelNotice(QWidget *parent);
    Type type() const
    {
        return m_type;
    }
    void setType(Type type);
    void setText(const QString &text);
    QString text() const;
    /// Removes the buttons (one of them may be the one being clicked).
    void clearActions();
    QPushButton *addButton(const QString &text, const std::function<void()> &action);

private:
    Type m_type = Information;
    QLabel *m_icon;
    QLabel *m_text;
    QHBoxLayout *m_buttons;
};

#endif // PANEROTOOLCHROME_H
