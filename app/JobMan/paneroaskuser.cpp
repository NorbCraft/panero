/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroaskuser.h"
#include "paneroundo.h"

#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QFileInfo>
#include <QApplication>
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <KCoreAddons/KFileUtils>
#include <KI18n/KLocalizedString>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/Global>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/WidgetsAskUserActionHandler>
#include <KJobWidgets/KJobWidgets>

#include <cstdio>

namespace
{
enum Answer { Skip = 1, KeepBoth, Replace, SkipAll, Retry, Stop, ReplaceChars };

/// the job's delegate with Panero's questions (KIO finds the first AskUserActionInterface
/// child of a job's delegate)
class PaneroJobUiDelegate : public KIO::JobUiDelegate
{
public:
    PaneroJobUiDelegate(KJobUiDelegate::Flags flags, QWidget *window)
        : KIO::JobUiDelegate(KIO::JobUiDelegate::Version::V2, flags, window, {new PaneroAskUser})
    {
    }
};

class PaneroDelegateFactory : public KIO::JobUiDelegateFactoryV2
{
public:
    KJobUiDelegate *createDelegate() const override
    {
        return new PaneroJobUiDelegate(KJobUiDelegate::AutoHandlingDisabled, nullptr);
    }
    KJobUiDelegate *createDelegate(KJobUiDelegate::Flags flags, QWidget *window) const override
    {
        return new PaneroJobUiDelegate(flags, window);
    }
};

QWidget *windowFor(KJob *job)
{
    QWidget *window = job ? KJobWidgets::window(job) : nullptr;
    if (!window)
        window = QApplication::activeWindow();
    return window;
}

bool isMove(KJob *job)
{
    auto *copy = qobject_cast<KIO::CopyJob *>(job);
    return copy && copy->operationMode() == KIO::CopyJob::Move;
}

QString place(const QUrl &url)
{
    const QUrl folder = url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    const QString name = folder.fileName();
    return name.isEmpty() ? folder.toDisplayString(QUrl::PreferLocalFile) : name;
}

QString when(const QDateTime &time)
{
    if (!time.isValid())
        return QString();
    const QDateTime local = time.toLocalTime();
    const QDate today = QDate::currentDate();
    const QString clock = QLocale().toString(local.time(), QLocale::ShortFormat);
    if (local.date() == today)
        return i18nc("@info file date", "today %1", clock);
    if (local.date() == today.addDays(-1))
        return i18nc("@info file date", "yesterday %1", clock);
    return QLocale().toString(local, QLocale::ShortFormat);
}

QWidget *fileCard(const QString &title, const QUrl &url, bool folder, KIO::filesize_t size, const QDateTime &time, const QString &mark,
                  QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("paneroFileCard"));
    card->setStyleSheet(QStringLiteral("QFrame#paneroFileCard { border: 1px solid palette(midlight); border-radius: 8px; background: palette(base); }"));
    auto *row = new QHBoxLayout(card);
    row->setContentsMargins(10, 8, 10, 8);
    row->setSpacing(10);
    auto *pic = new QLabel(card);
    const QString icon = folder ? QStringLiteral("folder") : QMimeDatabase().mimeTypeForFile(url.fileName(), QMimeDatabase::MatchExtension).iconName();
    pic->setPixmap(QIcon::fromTheme(icon, QIcon::fromTheme(QStringLiteral("text-plain"))).pixmap(32, 32));
    row->addWidget(pic, 0, Qt::AlignTop);
    auto *col = new QVBoxLayout;
    col->setSpacing(1);
    auto *t = new QLabel(title, card);
    QFont f = t->font();
    f.setBold(true);
    t->setFont(f);
    col->addWidget(t);
    QStringList facts;
    if (!folder)
        facts << KIO::convertSize(size);
    if (time.isValid())
        facts << when(time);
    col->addWidget(PaneroPopupParts::note(facts.join(QStringLiteral(" · ")), card));
    if (!mark.isEmpty()) {
        auto *m = new QLabel(mark, card);
        m->setStyleSheet(QStringLiteral("QLabel { color: palette(highlight); font-weight: 600; }"));
        col->addWidget(m);
    }
    row->addLayout(col, 1);
    return card;
}

/// runs @p popup after the call into this handler has returned (KIO waits for a signal)
/// and closes it with @p onGone's answer when the job ends meanwhile
void ask(PaneroPopup *popup, KJob *job, int onGone, const std::function<void(int answer, bool same)> &answered, QCheckBox *same)
{
    QPointer<KJob> guard(job);
    QTimer::singleShot(0, popup, [popup, guard, onGone, answered, same]() {
        if (!guard) {
            popup->deleteLater();
            return;
        }
        QObject::connect(guard.data(), &QObject::destroyed, popup, [popup, onGone]() { popup->done(onGone); });
        const int answer = popup->run();
        const bool all = same && same->isChecked();
        popup->deleteLater();
        if (guard)
            answered(answer, all);
    });
}
/// the "already there" question; @p src empty: asked by Split or Combine (no cards for
/// the new one, Stop instead of Skip)
struct Exists {
    PaneroPopup *popup = nullptr;
    QCheckBox *same = nullptr;
    QUrl renamed;
};

Exists buildExists(QWidget *parent, const QString &mine, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options options,
                   KIO::filesize_t sizeSrc, KIO::filesize_t sizeDest, const QDateTime &mtimeSrc, const QDateTime &mtimeDest)
{
    const bool srcFolder = options & KIO::RenameDialog_SourceIsDirectory;
    const bool destFolder = options & KIO::RenameDialog_DestIsDirectory;
    const QString name = dest.fileName();
    const bool itself = options & KIO::RenameDialog_OverwriteItself;
    const bool mismatch = srcFolder != destFolder; // a file onto a folder or the other way
    const bool canReplace = !itself && !mismatch && (options & KIO::RenameDialog_Overwrite);
    const bool multiple = options & KIO::RenameDialog_MultipleItems;
    const bool keepBoth = !(options & KIO::RenameDialog_NoRename);
    const QUrl renamed = PaneroAskUser::keepBothUrl(dest);

    QString heading;
    QString text;
    if (itself) {
        heading = i18n("“%1” cannot replace itself", name);
        text = i18n("Keep Both makes a second one next to it.");
    } else if (mismatch) {
        heading = i18n("“%1” is already there", name);
        text = destFolder ? i18n("“%1” has a folder with this name.", place(dest)) : i18n("“%1” has a file with this name.", place(dest));
    } else {
        heading = i18n("Replace “%1”?", name);
        text = i18n("“%1” already has a file with this name.", place(dest));
    }
    auto *popup = new PaneroPopup(parent, PaneroPopup::Warning, heading, text);
    popup->setObjectName(QStringLiteral("paneroFileExists"));
    popup->setBadgeIcon(QIcon::fromTheme(QStringLiteral("document-replace"), QIcon::fromTheme(QStringLiteral("dialog-warning"))));

    if (!itself && !src.isEmpty()) {
        const bool newer = mtimeSrc.isValid() && mtimeDest.isValid() && mtimeSrc > mtimeDest.addSecs(1);
        const bool older = mtimeSrc.isValid() && mtimeDest.isValid() && mtimeDest > mtimeSrc.addSecs(1);
        auto mark = [](bool newerOne, bool largerOne) {
            QStringList marks;
            if (newerOne)
                marks << i18nc("@info the newer of two files", "Newer");
            if (largerOne)
                marks << i18nc("@info the larger of two files", "Larger");
            return marks.join(QStringLiteral(" · "));
        };
        auto *cards = new QWidget(popup);
        auto *row = new QHBoxLayout(cards);
        row->setContentsMargins(0, 6, 0, 0);
        row->setSpacing(8);
        row->addWidget(fileCard(mine, src, srcFolder, sizeSrc, mtimeSrc, mark(newer, !srcFolder && sizeSrc > sizeDest), cards), 1);
        auto *arrow = new QLabel(cards);
        arrow->setPixmap(QIcon::fromTheme(QStringLiteral("go-next")).pixmap(20, 20));
        row->addWidget(arrow);
        row->addWidget(fileCard(i18n("Already in “%1”", place(dest)), dest, destFolder, sizeDest, mtimeDest,
                                mark(older, !destFolder && sizeDest > sizeSrc), cards),
                       1);
        popup->addContent(cards);
        if (!srcFolder && sizeSrc == sizeDest && mtimeSrc.isValid() && !newer && !older)
            popup->addContent(PaneroPopupParts::note(i18n("Both have the same size and date."), popup));
    } else if (src.isEmpty() && mtimeDest.isValid()) {
        popup->addContent(fileCard(i18n("Already in “%1”", place(dest)), dest, destFolder, sizeDest, mtimeDest, QString(), popup));
    }
    if (keepBoth)
        popup->addContent(PaneroPopupParts::note(i18n("Keep Both saves the new one as “%1”.", renamed.fileName()), popup));
    popup->setMinimumWidth(560);
    popup->setMaximumWidth(660);

    QCheckBox *same = multiple && !itself ? popup->addCheckBox(i18n("S&ame for the others already there")) : nullptr;
    // Split and Combine ask by themselves: not taking it stops them
    popup->addButton(src.isEmpty() ? i18n("Stop") : i18n("&Skip"), QIcon(), Skip, PaneroPopup::Cancel);
    if (canReplace)
        popup->addButton(i18n("&Replace"), QIcon::fromTheme(QStringLiteral("document-replace")), Replace,
                         keepBoth ? PaneroPopup::Secondary : PaneroPopup::Primary);
    if (keepBoth) {
        // the filled button and Enter: Keep Both, which never loses a file (D-059 P4)
        popup->addButton(i18n("&Keep Both"), QIcon::fromTheme(QStringLiteral("edit-copy")), KeepBoth, PaneroPopup::Primary);
        popup->setDefaultResult(KeepBoth);
    } else {
        popup->setDefaultResult(Skip); // without Keep Both, Enter loses nothing either
    }
    Exists e;
    e.popup = popup;
    e.same = same;
    e.renamed = renamed;
    return e;
}

KIO::RenameDialog_Result renameResult(int answer, bool all)
{
    switch (answer) {
    case Replace:
        return all ? KIO::Result_OverwriteAll : KIO::Result_Overwrite;
    case KeepBoth:
        return all ? KIO::Result_AutoRename : KIO::Result_Rename;
    default:
        return all ? KIO::Result_AutoSkip : KIO::Result_Skip;
    }
}
} // namespace

PaneroAskUser::PaneroAskUser(QObject *parent)
    : KIO::AskUserActionInterface(parent)
    , m_kio(new KIO::WidgetsAskUserActionHandler(this))
{
    connect(m_kio, &AskUserActionInterface::askUserDeleteResult, this, &AskUserActionInterface::askUserDeleteResult);
    connect(m_kio, &AskUserActionInterface::messageBoxResult, this, &AskUserActionInterface::messageBoxResult);
}

void PaneroAskUser::install()
{
    static PaneroDelegateFactory factory;
    KIO::setDefaultJobUiDelegateFactoryV2(&factory);
}

QUrl PaneroAskUser::keepBothUrl(const QUrl &dest)
{
    const QUrl folder = dest.adjusted(QUrl::RemoveFilename);
    const QString name = dest.fileName();
    // a local folder that is not slow is looked at; elsewhere KIO asks again if the name
    // happens to be taken too
    const bool look = dest.isLocalFile() && !PaneroSlowPaths::isSlowPath(dest.toLocalFile());
    QUrl result = folder;
    result.setPath(folder.path() + (look ? KFileUtils::suggestName(folder, name) : KFileUtils::makeSuggestedName(name)));
    return result;
}

void PaneroAskUser::askUserRename(KJob *job, const QString &, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options given,
                                  KIO::filesize_t sizeSrc, KIO::filesize_t sizeDest, const QDateTime &, const QDateTime &,
                                  const QDateTime &mtimeSrc, const QDateTime &mtimeDest)
{
    KIO::RenameDialog_Options options = given;
    // a move that tries to rename first does not say that the source is a folder, although
    // KIO has just looked (copyjob.cpp, slotResultRenaming): it would not be merged
    if ((options & KIO::RenameDialog_DestIsDirectory) && !(options & KIO::RenameDialog_SourceIsDirectory) && src.isLocalFile()) {
        const QFileInfo info(src.toLocalFile());
        if (info.isDir() && !info.isSymLink())
            options |= KIO::RenameDialog_SourceIsDirectory;
    }
    const bool srcFolder = options & KIO::RenameDialog_SourceIsDirectory;
    const bool destFolder = options & KIO::RenameDialog_DestIsDirectory;
    const bool trace = qEnvironmentVariableIsSet("PANERO_UI_TRACE");

    // a folder onto a folder: merged (D-059 P3); its files are asked one by one
    if (srcFolder && destFolder && !(options & KIO::RenameDialog_OverwriteItself)) {
        if (trace)
            fprintf(stderr, "ui: ask exists folder merged %s\n", qPrintable(dest.fileName()));
        QPointer<KJob> guard(job);
        QTimer::singleShot(0, this, [this, guard]() {
            if (guard)
                Q_EMIT askUserRenameResult(KIO::Result_Overwrite, QUrl(), guard);
        });
        return;
    }

    const QString mine = job && job->property("paneroExtract").toBool() ? i18n("The one from the archive") : isMove(job) ? i18n("The one you move") : i18n("The one you copy");
    const Exists e = buildExists(windowFor(job), mine, src, dest, options, sizeSrc, sizeDest, mtimeSrc, mtimeDest);
    const QUrl renamed = e.renamed;

    ask(e.popup, job, Skip, [this, job, renamed, trace](int answer, bool all) {
        const KIO::RenameDialog_Result result = renameResult(answer, all);
        const QUrl newUrl = answer == KeepBoth ? renamed : QUrl();
        if (trace)
            fprintf(stderr, "ui: ask exists answer=%d all=%d new=%s\n", int(result), int(all), qPrintable(newUrl.fileName()));
        Q_EMIT askUserRenameResult(result, newUrl, job);
    }, e.same);
}

void PaneroAskUser::askUserSkip(KJob *job, KIO::SkipDialog_Options options, const QString &errorText)
{
    QString heading;
    if (qobject_cast<KIO::DeleteJob *>(job))
        heading = i18n("Something could not be deleted");
    else if (isMove(job))
        heading = i18n("Something could not be moved");
    else
        heading = i18n("Something could not be copied");
    auto *popup = new PaneroPopup(windowFor(job), PaneroPopup::Warning, heading, errorText);
    popup->setObjectName(QStringLiteral("paneroSkipQuestion"));
    const bool multiple = options & KIO::SkipDialog_MultipleItems;
    popup->addButton(i18n("Stop"), QIcon::fromTheme(QStringLiteral("process-stop")), Stop, PaneroPopup::Cancel)
        ->setToolTip(i18n("Stop the whole operation"));
    if (options & KIO::SkipDialog_Replace_Invalid_Chars)
        popup->addButton(i18n("Replace Characters"), QIcon(), ReplaceChars, PaneroPopup::Secondary)
            ->setToolTip(i18n("Use “_” for the characters the drive cannot store"));
    if (!(options & KIO::SkipDialog_Hide_Retry))
        popup->addButton(i18n("&Retry"), QIcon::fromTheme(QStringLiteral("view-refresh")), Retry, PaneroPopup::Secondary);
    if (multiple)
        popup->addButton(i18n("Skip &All"), QIcon(), SkipAll, PaneroPopup::Secondary)->setToolTip(i18n("Skip this and the other problems"));
    popup->addButton(i18n("&Skip"), QIcon(), Skip, PaneroPopup::Primary);

    const bool trace = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    ask(popup, job, Stop, [this, job, multiple, trace](int answer, bool) {
        KIO::SkipDialog_Result result = KIO::Result_Skip;
        switch (answer) {
        case Stop:
            result = KIO::Result_Cancel;
            break;
        case Retry:
            result = KIO::Result_Retry;
            break;
        case SkipAll:
            result = KIO::Result_AutoSkip;
            break;
        case ReplaceChars:
            result = multiple ? KIO::Result_ReplaceAllInvalidChars : KIO::Result_ReplaceInvalidChars;
            break;
        default:
            result = KIO::Result_Skip;
            break;
        }
        if (trace)
            fprintf(stderr, "ui: ask skip answer=%d\n", int(result));
        Q_EMIT askUserSkipResult(result, job);
    }, nullptr);
}

void PaneroAskUser::askUserDelete(const QList<QUrl> &urls, DeletionType deletionType, ConfirmationType confirmationType, QWidget *parent)
{
    // Ctrl+Z after a copy or a new folder deletes what was made: Panero's question, with
    // the words for it (KIO's says only "permanently delete")
    if (deletionType == Delete && PaneroUndo::self()->isAsking()) {
        const bool folder = PaneroUndo::self()->undoesNewFolder();
        const int count = int(urls.size());
        auto *popup = new PaneroPopup(parent ? parent : QApplication::activeWindow(), PaneroPopup::Danger,
                                      folder ? i18n("Undo: delete the new folder?") : i18np("Undo: delete the copy?", "Undo: delete the %1 copies?", count),
                                      folder ? i18n("Only when it is empty.") : i18n("The copies are deleted permanently. The originals stay as they are."));
        popup->setObjectName(QStringLiteral("paneroUndoQuestion"));
        QStringList names;
        QSet<QString> folders;
        for (const QUrl &url : urls) {
            names << url.adjusted(QUrl::StripTrailingSlash).fileName();
            if (folder)
                folders << names.last();
        }
        popup->setItems(names, folders);
        popup->addButton(i18n("Cancel"), QIcon(), 1, PaneroPopup::Cancel);
        popup->addButton(i18n("&Delete Permanently"), QIcon::fromTheme(QStringLiteral("edit-delete")), 2, PaneroPopup::Primary);
        QTimer::singleShot(0, popup, [this, popup, urls, deletionType, parent]() {
            const bool allowed = popup->run() == 2;
            popup->deleteLater();
            Q_EMIT askUserDeleteResult(allowed, urls, deletionType, parent);
        });
        return;
    }
    m_kio->askUserDelete(urls, deletionType, confirmationType, parent);
}

void PaneroAskUser::requestUserMessageBox(MessageDialogType type, const QString &text, const QString &title, const QString &primaryActionText,
                                          const QString &secondaryActionText, const QString &primaryActionIconName,
                                          const QString &secondaryActionIconName, const QString &dontAskAgainName, const QString &details,
                                          const KIO::MetaData &sslMetaData, QWidget *parent)
{
    m_kio->requestUserMessageBox(type, text, title, primaryActionText, secondaryActionText, primaryActionIconName, secondaryActionIconName,
                                 dontAskAgainName, details, sslMetaData, parent);
}

KIO::RenameDialog_Result PaneroAskUser::askExists(QWidget *parent, const QUrl &dest, KIO::RenameDialog_Options options, QUrl *newUrl)
{
    KIO::filesize_t size = 0;
    QDateTime mtime;
    if (dest.isLocalFile() && !PaneroSlowPaths::isSlowPath(dest.toLocalFile())) {
        const QFileInfo info(dest.toLocalFile());
        size = KIO::filesize_t(info.size());
        mtime = info.lastModified();
    }
    const Exists e = buildExists(parent, QString(), QUrl(), dest, options, 0, size, QDateTime(), mtime);
    const int answer = e.popup->run();
    const bool all = e.same && e.same->isChecked();
    delete e.popup;
    const KIO::RenameDialog_Result result = renameResult(answer, all);
    if (newUrl)
        *newUrl = answer == KeepBoth ? e.renamed : QUrl();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: ask exists answer=%d all=%d new=%s\n", int(result), int(all), qPrintable(answer == KeepBoth ? e.renamed.fileName() : QString()));
    return result;
}
