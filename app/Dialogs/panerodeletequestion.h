/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODELETEQUESTION_H
#define PANERODELETEQUESTION_H

#include <QDialog>
#include <QSet>
#include <QStringList>

class QCheckBox;

/**
 * The one question before deleting (D-046 D2/D3, D-047): Move to Trash (when asked),
 * Delete Permanently, and "no Trash here". A line icon, the question as the title,
 * the consequence, the items in a short list and the verb on the button.
 *
 * Movable: GNOME attaches modal dialogs to their window (mutter's
 * attach-modal-dialogs), so this one is a non-modal window that stays above its
 * parent and blocks input to Panero's other windows itself while it is open.
 */
class PaneroDeleteQuestion : public QDialog
{
    Q_OBJECT
public:
    enum Kind {
        Trash,         ///< Move to Trash (only when "Confirm Trash" is on)
        Permanent,     ///< Delete Permanently (Shift+Delete, or Trash off)
        NoTrash,       ///< Move to Trash asked where there is none: permanent
        SearchResults, ///< permanent, from search results (not only from the list)
    };

    /// Asks and waits; true when the user chose the verb. @p names: the items' names;
    /// @p folders: those of them that are folders (their icon).
    static bool ask(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders = {});

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    PaneroDeleteQuestion(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders);
    bool run();
    bool belongsToMe(QObject *object) const;
    void bringForward();

    Kind m_kind;
    QCheckBox *m_dontAsk = nullptr;
};

#endif // PANERODELETEQUESTION_H
