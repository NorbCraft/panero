/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROASKUSER_H
#define PANEROASKUSER_H

#include <KIO/AskUserActionInterface>

#include <QDateTime>
#include <QUrl>

/**
 * Panero's answers to KIO's questions during a copy or a move (D-059 P3, P4, P7):
 *
 * - "already there" (askUserRename): Panero's pop-up with both files (size, date,
 *   which one is newer or larger), Replace, Keep Both and Skip, and "Same for the
 *   others". Enter is Keep Both (files are safe first). A folder onto a folder is
 *   merged without asking: the files inside are asked one by one.
 * - "could not read/write" (askUserSkip): a warning pop-up with Skip, Skip All, Retry
 *   and Stop.
 * - the delete confirmation and KIO's message boxes stay with KIO's own handler.
 *
 * install() makes every KIO job of the process use it (KIO's default delegate factory),
 * so Panero's copies, drops, renames and KDE dialogs all ask the same way.
 */
class PaneroAskUser : public KIO::AskUserActionInterface
{
    Q_OBJECT
public:
    explicit PaneroAskUser(QObject *parent = nullptr);

    /// Every KIO job created after this asks through Panero's pop-ups.
    static void install();

    void askUserRename(KJob *job, const QString &title, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options options,
                       KIO::filesize_t sizeSrc, KIO::filesize_t sizeDest, const QDateTime &ctimeSrc, const QDateTime &ctimeDest,
                       const QDateTime &mtimeSrc, const QDateTime &mtimeDest) override;
    void askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText) override;
    void askUserDelete(const QList<QUrl> &urls, DeletionType deletionType, ConfirmationType confirmationType,
                       QWidget *parent = nullptr) override;
    void requestUserMessageBox(MessageDialogType type, const QString &text, const QString &title, const QString &primaryActionText,
                               const QString &secondaryActionText, const QString &primaryActionIconName,
                               const QString &secondaryActionIconName, const QString &dontAskAgainName, const QString &details,
                               const KIO::MetaData &sslMetaData, QWidget *parent) override;

    /// Where Keep Both puts the new one: "notes (1).txt" next to @p dest (KDE's naming,
    /// as KIO uses for the others); on a slow drive without looking at the folder.
    static QUrl keepBothUrl(const QUrl &dest);
    /// The same "already there" question for code that asks by itself (Split, Combine):
    /// waits for the answer. Stop answers Result_Skip (or AutoSkip); @p newUrl gets Keep
    /// Both's name (Result_Rename). RenameDialog_NoRename: no Keep Both.
    static KIO::RenameDialog_Result askExists(QWidget *parent, const QUrl &dest, KIO::RenameDialog_Options options, QUrl *newUrl = nullptr);

private:
    KIO::AskUserActionInterface *m_kio; // KIO's own handler for the other questions
};

#endif // PANEROASKUSER_H
