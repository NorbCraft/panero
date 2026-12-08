/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPOPUPPARTS_H
#define PANEROPOPUPPARTS_H

#include <QIcon>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QWidget>

class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class PaneroPopup;

/**
 * The parts Panero's pop-ups are built from (D-059, the FM-11 design page): fields in
 * the pop-up's rounded style, a problem line under a field, form rows with their
 * labels on the left, a row of choices, chips (recent folders, recent patterns), a
 * folder path with a folder button, and "More options".
 */
namespace PaneroPopupParts
{
/// The rounded field look for line edits, combo boxes and spin boxes.
void styleField(QWidget *field);
/// A dimmed, wrapping line of text (a hint, a result, the label of chips).
QLabel *note(const QString &text, QWidget *parent);
/// A red line for a problem with a field, hidden while it has no text.
QLabel *problemLine(QWidget *parent);
void setProblem(QLabel *line, const QString &text);
/// Rows "label  field"; a row with an empty label spans under the fields.
QWidget *form(QWidget *parent, const QList<QPair<QString, QWidget *>> &rows);
/// The name a new item may not have in a folder: empty when it is fine, otherwise the
/// reason ("A name cannot contain “/”."). @p exists: whether the folder already has it.
QString nameProblem(const QString &name, bool exists, bool folder);
}

/// A row of choices, one of them chosen (the viewer's segmented control).
class PaneroSegments : public QWidget
{
    Q_OBJECT
public:
    PaneroSegments(const QStringList &labels, int current, QWidget *parent = nullptr);
    int current() const;
    void setCurrent(int index);
    QPushButton *button(int index) const;
Q_SIGNALS:
    void currentChanged(int index);

private:
    QButtonGroup *m_group;
};

/// Rounded buttons with a short label each; a click sends its value.
class PaneroChips : public QWidget
{
    Q_OBJECT
public:
    explicit PaneroChips(QWidget *parent = nullptr);
    /// @p chips: (label, value); at most @p limit are shown.
    void setChips(const QList<QPair<QString, QString>> &chips, const QIcon &icon = QIcon(), int limit = 6);
    int count() const { return m_count; }
Q_SIGNALS:
    void chosen(const QString &value);

private:
    QHBoxLayout *m_row;
    int m_count = 0;
};

/// A folder path: typed (with completion of local folders) or chosen with the folder
/// button (the desktop's folder chooser, as Print's "Other folder…").
class PaneroPathField : public QWidget
{
    Q_OBJECT
public:
    explicit PaneroPathField(QWidget *parent = nullptr);
    QLineEdit *edit() const { return m_edit; }
    QString text() const;
    void setText(const QString &text);
    /// A folder URL from the text: "~" is the home folder, a relative path is below
    /// @p base, other URLs (sftp:/…) stay as they are. Empty when the text is empty.
    QUrl url(const QUrl &base = QUrl()) const;
    /// The text shown for @p url: a local path with "~" for the home folder.
    static QString display(const QUrl &url);
Q_SIGNALS:
    void textChanged(const QString &text);

private:
    QLineEdit *m_edit;
    QToolButton *m_browse;
};

/// "More options": a flat toggle that shows or hides its content and remembers the
/// choice under @p key (Panero's settings), so the pop-up opens the way it was left.
class PaneroMoreOptions : public QWidget
{
    Q_OBJECT
public:
    PaneroMoreOptions(const QString &key, PaneroPopup *popup);
    /// The widget shown when open (its parent becomes the pop-up's).
    void setContent(QWidget *content);
    bool isOpen() const { return m_open; }
    void setOpen(bool open);

private:
    QString m_key;
    PaneroPopup *m_popup;
    QPushButton *m_toggle;
    QWidget *m_content = nullptr;
    bool m_open = false;
};

#endif // PANEROPOPUPPARTS_H
