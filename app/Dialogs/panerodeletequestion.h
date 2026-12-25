/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODELETEQUESTION_H
#define PANERODELETEQUESTION_H

#include <QSet>
#include <QStringList>

class QWidget;

/**
 * The one question before deleting (D-046 D2/D3, D-047, D-048): Move to Trash (when
 * asked, and always on cloud drives), Delete Permanently, "no Trash here" and the
 * folders that are not empty. A line icon, the question as the title, the
 * consequence, the items in a short list and the verb on the button. A PaneroPopup
 * (FM-11), the design every Panero question shares.
 */
class PaneroDeleteQuestion
{
public:
    enum Kind {
        Trash,           ///< Move to Trash (only when "Confirm Trash" is on)
        TrashFromFolders, ///< Move to Trash, items of several folders at once: always asked (D-070 Q3)
        Permanent,       ///< Delete Permanently (Shift+Delete, or Trash off)
        NoTrash,         ///< Move to Trash asked where there is none: permanent
        TooLargeForTrash, ///< Move to Trash refused: the items are too large for it
        SearchResults,   ///< permanent, from search results (not only from the list)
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

private:
    static Answer run(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders, const QString &cloudDrive,
                      bool canSkip);
};

#endif // PANERODELETEQUESTION_H
