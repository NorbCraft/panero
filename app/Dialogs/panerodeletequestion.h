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
 * The one question before deleting (D-046 D2/D3, D-047, D-048): Move to Trash (when
 * asked, and always on cloud drives), Delete Permanently, "no Trash here" and the
 * folders that are not empty. A line icon, the question as the title, the
 * consequence, the items in a short list and the verb on the button.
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
        NonEmptyFolders, ///< after Delete Permanently: folders that still contain files
    };
    enum Answer {
        Cancel,
        Confirm, ///< the verb ("Move to Trash", "Delete Permanently", "Delete All")
        Skip,    ///< NonEmptyFolders: delete the rest, keep these folders
    };

    /// Asks and waits; true when the user chose the verb. @p names: the items' names;
    /// @p folders: those of them that are folders (their icon); @p cloudDrive: the cloud
    /// drive they are on ("OneDrive"), named in the question (D-048: always asked there).
    static bool ask(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders = {},
                    const QString &cloudDrive = QString());
    /// The second question of a permanent deletion (D-048 D3): @p folders are not empty.
    /// @p canSkip: other items are deleted too, so "Skip These Folders" is offered.
    static Answer askNonEmptyFolders(QWidget *parent, const QStringList &folders, bool canSkip);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    PaneroDeleteQuestion(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders,
                         const QString &cloudDrive, bool canSkip);
    Answer run();
    bool belongsToMe(QObject *object) const;
    void bringForward();

    Kind m_kind;
    QCheckBox *m_dontAsk = nullptr;
};

#endif // PANERODELETEQUESTION_H
