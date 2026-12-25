/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPOPUP_H
#define PANEROPOPUP_H

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

class QCheckBox;
class QLabel;
class QPushButton;
class QVBoxLayout;
class QHBoxLayout;

/**
 * Panero's pop-up (D-055 rule 6, D-057 FM11): the design of the delete question for
 * every question and message. A line icon on a tinted disc, the question in bold,
 * what it means below, optionally the items in a short list, details behind a
 * button, a check box ("Do not ask again"), and the buttons with the verb on the
 * right, filled (accent, or red when it cannot be undone).
 *
 * Movable: GNOME attaches modal dialogs to their window, so the pop-up is a
 * non-modal window that stays above its parent and blocks input to Panero's other
 * windows itself until it is answered (run()).
 *
 * PaneroMessage (paneromessage.h) offers the KMessageBox calls on top of it.
 */
class PaneroPopup : public QDialog
{
    Q_OBJECT
public:
    enum Tone {
        Information, ///< accent, "i"
        Question,    ///< accent, "?"
        Warning,     ///< amber
        Danger,      ///< red: the verb cannot be undone
        Error,       ///< red, something failed
    };
    enum Role {
        Primary,   ///< the verb: filled, on the right
        Secondary, ///< another choice
        Cancel,    ///< Cancel: also what Esc and closing the window answer
    };

    /// @p heading: the question or the message in bold; @p text: what it means, below (may
    /// be empty). Both are shown as they are, so a file called "<b>x" is named "<b>x";
    /// Qt::RichText is for texts with tags of our own (names in them: toHtmlEscaped()).
    PaneroPopup(QWidget *parent, Tone tone, const QString &heading, const QString &text = QString(),
                Qt::TextFormat format = Qt::PlainText);

    /// Another icon on the disc than the tone's (the Trash for "Move to Trash").
    void setBadgeIcon(const QIcon &icon);
    /// Links in the texts open (KMessageBox::AllowLink).
    void setLinksOpen(bool open);
    /// The items concerned, in a short list that scrolls; @p folders get a folder icon.
    void setItems(const QStringList &items, const QSet<QString> &folders = {});
    /// What is known about a file (Info), a line each: the same list without icons.
    void setFacts(const QStringList &lines);
    /// Text behind a "Details" button (an error's details).
    void setDetails(const QString &details);
    /// A check box left of the buttons ("Do not ask again").
    QCheckBox *addCheckBox(const QString &text);
    /// A widget below the texts (fields of a question).
    void addContent(QWidget *widget);
    /// Buttons appear in the order added, right-aligned; run() returns @p result.
    /// @p result must not be 0.
    QPushButton *addButton(const QString &text, const QIcon &icon, int result, Role role = Secondary);
    /// The button that has the focus and Enter (default: the Primary one, or Cancel for
    /// Danger).
    /// Enter on another button, reached with Tab, answers with that one.
    void setDefaultResult(int result);
    /// The widget that gets the focus when the pop-up opens (a field); Enter still
    /// answers with the default button while it is enabled.
    void setInitialFocus(QWidget *widget);
    /// Fits the height again after the content changed (More options, a problem line).
    void updateSize();

    /// Shows the pop-up and waits for the answer: the result of the button, or the
    /// Cancel button's result for Esc and closing (the only button's if there is none).
    int run();
    /// Answers with @p result (Esc and closing answer Cancel's result).
    void done(int result) override;

    Tone tone() const { return m_tone; }
    /// A pop-up waits for its answer: nothing else may open above it.
    static bool isAsking();
    /// The tinted icon disc (also for other Panero windows).
    static QPixmap badge(const QIcon &icon, const QColor &tint, qreal dpr, int size = 48);
    static QColor toneColor(Tone tone);
    /// Panero's button look, also for other Panero windows: Primary filled with the
    /// accent (red for Danger), the others plain with the same rounding.
    static void styleButton(QPushButton *button, Role role, Tone tone = Question);
    /// Panero's accent colour (set by the application: the theme's setting); without
    /// it, the palette's highlight.
    static void setAccentProvider(const std::function<QColor()> &accent);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void addList(const QStringList &items, const QList<QIcon> &icons);
    bool belongsToMe(QObject *object) const;
    void bringForward();
    void fitSize();
    void placeCheckBoxes();

    Tone m_tone;
    QVBoxLayout *m_layout = nullptr;
    QVBoxLayout *m_texts = nullptr;
    QHBoxLayout *m_buttonRow = nullptr;
    QLabel *m_badge = nullptr;
    QLabel *m_heading = nullptr;
    QLabel *m_text = nullptr;
    QWidget *m_details = nullptr;
    struct Button {
        QPushButton *button;
        int result;
        Role role;
    };
    QList<Button> m_buttons;
    QList<QCheckBox *> m_checkBoxes;
    int m_defaultResult = 0;
    QWidget *m_initialFocus = nullptr;
    int m_answer = 0;
    bool m_running = false;
};

#endif // PANEROPOPUP_H
