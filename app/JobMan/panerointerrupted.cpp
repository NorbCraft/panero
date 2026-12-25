/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerointerrupted.h"
#include "../panerowording.h"

#include "jobman.h"
#include "krjob.h"
#include "paneroopjournal.h"
#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"
#include "../krglobal.h"

#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QPointer>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>

#include <KI18n/KLocalizedString>
#include <KIO/CopyJob>
#include <KIO/AskUserActionInterface>
#include <KJobUiDelegate>

#include <cstdio>
#include <functional>

namespace
{
enum Answer { Keep = 1, RemovePartial, Continue };

QString placeName(const QUrl &url)
{
    const QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
    return name.isEmpty() ? url.toDisplayString(QUrl::PreferLocalFile) : name;
}

/// what the list shows: the partial files relative to the destination, else the items
QStringList itemsOf(const PaneroJournalEntry &e, const QStringList &partial)
{
    QStringList items;
    const QString base = e.destination.isLocalFile() ? QFileInfo(e.destination.toLocalFile()).absoluteFilePath() : QString();
    for (const QString &path : partial) {
        const QString shown = !base.isEmpty() && path.startsWith(base + QLatin1Char('/')) ? path.mid(base.size() + 1)
                                                                                           : QFileInfo(path).fileName();
        items.append(shown);
    }
    if (items.isEmpty()) {
        for (const QUrl &url : e.sources)
            items.append(placeName(url));
    }
    return items;
}

/// removes the partial files outside the GUI thread, then @p then (in the GUI thread)
void removeInBackground(QWidget *parent, const PaneroJournalEntry &entry, const QStringList &partial, const std::function<void()> &then = {})
{
    auto *watcher = new QFutureWatcher<bool>();
    QPointer<QWidget> guard(parent);
    QObject::connect(watcher, &QFutureWatcher<bool>::finished, watcher, [watcher, guard, then]() {
        if (!watcher->result())
            PaneroMessage::error(guard, PANERO_TEXT(i18n("Some partial files could not be moved to the Trash."), i18n("Some partial files could not be moved to the Recycle Bin.")));
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: interrupted partial files removed=%s\n", watcher->result() ? "all" : "some");
        if (then)
            then();
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([entry, partial]() { return PaneroOperationJournal::removePartialFiles(entry, partial); }));
}

/// Answers "the file is already there" for the rest of an interrupted copy: a file
/// the copy finished is skipped, one it was still writing (KIO writes a local copy
/// under its final name) is copied again. Every other question goes to the job's usual
/// handler. KIO (KF5 >= 5.78) asks the first child of the job's UI delegate that
/// implements AskUserActionInterface, so this one takes that place and keeps the usual
/// handler below it.
class SkipExistingFiles : public KIO::AskUserActionInterface
{
public:
    SkipExistingFiles(KIO::AskUserActionInterface *next, const QDateTime &started, QObject *parent)
        : KIO::AskUserActionInterface(parent)
        , m_next(next)
        , m_started(started)
    {
        if (!m_next)
            return;
        m_next->setParent(this); // no longer found first, still alive
        connect(m_next, &AskUserActionInterface::askUserSkipResult, this, &AskUserActionInterface::askUserSkipResult);
        connect(m_next, &AskUserActionInterface::askUserDeleteResult, this, &AskUserActionInterface::askUserDeleteResult);
        connect(m_next, &AskUserActionInterface::messageBoxResult, this, &AskUserActionInterface::messageBoxResult);
        connect(m_next, &AskUserActionInterface::askUserRenameResult, this, &AskUserActionInterface::askUserRenameResult);
    }

    void askUserRename(KJob *job, const QString &, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options, KIO::filesize_t,
                       KIO::filesize_t, const QDateTime &, const QDateTime &, const QDateTime &, const QDateTime &) override
    {
        // one file at a time (Skip, not AutoSkip, so the next file is asked about too);
        // looked at on a worker: it reads the end of both files
        QPointer<KJob> guard(job);
        auto *watcher = new QFutureWatcher<bool>(this);
        connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, guard, dest]() {
            const bool again = watcher->result();
            watcher->deleteLater();
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE") && again)
                fprintf(stderr, "ui: interrupted continue copies again %s\n", qPrintable(dest.fileName()));
            if (guard)
                Q_EMIT askUserRenameResult(again ? KIO::Result_Overwrite : KIO::Result_Skip, QUrl(), guard);
        });
        const QDateTime started = m_started;
        watcher->setFuture(QtConcurrent::run([src, dest, started]() {
            return src.isLocalFile() && dest.isLocalFile()
                && PaneroOperationJournal::isUnfinishedCopy(QFileInfo(src.toLocalFile()), QFileInfo(dest.toLocalFile()), started);
        }));
    }
    void askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText) override
    {
        if (m_next)
            m_next->askUserSkip(job, options, errorText);
    }
    void askUserDelete(const QList<QUrl> &urls, DeletionType type, ConfirmationType confirmation, QWidget *parent) override
    {
        if (m_next)
            m_next->askUserDelete(urls, type, confirmation, parent);
    }
    void requestUserMessageBox(MessageDialogType type, const QString &text, const QString &title, const QString &primary,
                               const QString &secondary, const QString &primaryIcon, const QString &secondaryIcon,
                               const QString &dontAskAgain, const QString &details, const KIO::MetaData &ssl, QWidget *parent) override
    {
        if (m_next)
            m_next->requestUserMessageBox(type, text, title, primary, secondary, primaryIcon, secondaryIcon, dontAskAgain, details, ssl,
                                          parent);
    }

private:
    KIO::AskUserActionInterface *m_next;
    QDateTime m_started;
};

/// the rest of a copy or move: what is missing; files already there are skipped
void continueOperation(const PaneroJournalEntry &e)
{
    QList<QUrl> sources;
    for (const QUrl &url : e.sources) {
        // a move took some items already: only those still there move
        if (!url.isLocalFile() || QFileInfo::exists(url.toLocalFile()))
            sources.append(url);
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: interrupted continue sources=%d of %d jobman=%s\n", int(sources.size()), int(e.sources.size()),
                krJobMan ? "yes" : "no");
    if (sources.isEmpty() || !krJobMan)
        return;
    KrJob *job = KrJob::createCopyJob(e.type == QLatin1String("move") ? KIO::CopyJob::Move : KIO::CopyJob::Copy, sources, e.destination,
                                      KIO::DefaultFlags);
    // a folder that was copied under a new name goes on in that folder, not inside it
    job->setDestinationIsNewName(PaneroOperationJournal::isNewName(e));
    const QDateTime started = e.started;
    QObject::connect(job, &KrJob::started, job, [started](KIO::Job *kjob) {
        if (auto *copy = qobject_cast<KIO::CopyJob *>(kjob)) {
            // into the folders already there; files already there are skipped
            // (setAutoSkip() would skip the folders already there as a whole)
            copy->setWriteIntoExistingDirectories(true);
            if (KJobUiDelegate *ui = copy->uiDelegate()) {
                auto *next = ui->findChild<KIO::AskUserActionInterface *>(QString(), Qt::FindDirectChildrenOnly);
                new SkipExistingFiles(next, started, ui);
            }
        }
    });
    krJobMan->manageJob(job);
}
} // namespace

QString PaneroInterrupted::summary(const PaneroJournalEntry &e)
{
    const QString to = placeName(e.destination);
    if (e.type == QLatin1String("copy"))
        return i18n("A copy to %1 was interrupted", to);
    if (e.type == QLatin1String("move"))
        return i18n("Moving to %1 was interrupted", to);
    if (e.type == QLatin1String("delete"))
        return i18n("Deleting was interrupted");
    if (e.type == QLatin1String("pack"))
        return i18n("Creating %1 was interrupted", to);
    if (e.type == QLatin1String("unpack"))
        return i18n("Extracting to %1 was interrupted", to);
    return i18n("An operation was interrupted");
}

QString PaneroInterrupted::notice()
{
    const QList<PaneroJournalEntry> pending = PaneroOperationJournal::self()->pending();
    if (pending.isEmpty())
        return QString();
    if (pending.size() == 1)
        return summary(pending.first());
    return i18np("One operation was interrupted", "%1 operations were interrupted", pending.size());
}

void PaneroInterrupted::resolve(QWidget *parent)
{
    PaneroOperationJournal *journal = PaneroOperationJournal::self();
    const QList<PaneroJournalEntry> pending = journal->pending();
    const QList<QStringList> partials = journal->pendingPartialFiles();
    for (int i = 0; i < pending.size(); ++i) {
        const PaneroJournalEntry &e = pending.at(i);
        const QStringList partial = partials.value(i);
        const bool copyOrMove = e.type == QLatin1String("copy") || e.type == QLatin1String("move");

        QString text = i18n("Panero stopped while it ran (started %1).", QLocale().toString(e.started, QLocale::ShortFormat));
        if (!partial.isEmpty())
            text += QLatin1Char(' ') + i18np("One partial file was left behind.", "%1 partial files were left behind.", partial.size());
        if (!partial.isEmpty() && copyOrMove)
            text += QLatin1Char(' ') + PANERO_TEXT(i18n("Partial files go to the Trash."), i18n("Partial files go to the Recycle Bin."));
        if (copyOrMove)
            text += QLatin1Char(' ') + i18n("Continue copies what is missing and what was cut off; finished files are kept.");

        PaneroPopup popup(parent, PaneroPopup::Warning, summary(e) + QLatin1Char('.'), text);
        popup.setObjectName(QStringLiteral("paneroInterruptedQuestion"));
        popup.setWindowTitle(i18n("Interrupted Operation"));
        popup.setItems(itemsOf(e, partial));
        popup.addButton(i18n("&Keep as It Is"), QIcon(), Keep, copyOrMove || !partial.isEmpty() ? PaneroPopup::Secondary : PaneroPopup::Primary);
        if (!partial.isEmpty())
            popup.addButton(i18n("&Remove Partial Files"), QIcon::fromTheme(QStringLiteral("edit-delete")), RemovePartial,
                            copyOrMove ? PaneroPopup::Secondary : PaneroPopup::Primary);
        if (copyOrMove)
            popup.addButton(i18n("&Continue"), QIcon::fromTheme(QStringLiteral("media-playback-start")), Continue, PaneroPopup::Primary);

        switch (popup.run()) {
        case Continue:
            // the partial files first: the copy writes those files anew
            removeInBackground(parent, e, partial, [e]() { continueOperation(e); });
            break;
        case RemovePartial:
            removeInBackground(parent, e, partial);
            break;
        default:
            break;
        }
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: interrupted %s resolved\n", qPrintable(e.type));
        journal->resolve(e.id);
    }
}
