/*
    SPDX-FileCopyrightText: 2006 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2006-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "synchronizerdirlist.h"
#include "../Dialogs/paneromessage.h"

#include <qplatformdefs.h>
// QtCore
#include <QDir>

#include <KI18n/KLocalizedString>
#include <KIO/JobUiDelegate>
#include <KIO/ListJob>

#include "../FileSystem/filesystem.h"
#include "../FileSystem/filesystemprovider.h"
#include "../ToolKit/panerowork.h"
#include "../krservices.h"

namespace
{
/// A local folder as a worker read it: the drive may be a cloud drive or a server (review 1-25).
struct Listing {
    struct Entry {
        FileSystem::LocalStat file;
        QString acl, defaultAcl;
    };
    bool opened = false;
    int code = 0; ///< errno, when it could not be opened
    QVector<Entry> entries;
};

Listing readFolder(const QString &dir, bool ignoreHidden)
{
    Listing listing;
    const auto add = [&listing, &dir, ignoreHidden](const QString &name) {
        if (ignoreHidden && name.startsWith(QLatin1Char('.')))
            return;
        Listing::Entry entry;
        entry.file = FileSystem::statLocalFile(name, dir);
        if (entry.file.ok)
            FileSystemProvider::readACL(dir + name, entry.file.isDir, entry.acl, entry.defaultAcl);
        listing.entries << entry;
    };
#ifdef Q_OS_WIN
    const QDir folder(dir);
    listing.opened = folder.exists() && folder.isReadable();
    if (listing.opened) {
        for (const QString &name : folder.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort))
            add(name);
    }
#else
    QT_DIR *folder = QT_OPENDIR(dir.toLocal8Bit().constData());
    listing.opened = folder != nullptr;
    if (!folder) {
        listing.code = errno;
        return listing;
    }
    while (const QT_DIRENT *entry = QT_READDIR(folder)) {
        const QString name = QString::fromLocal8Bit(entry->d_name);
        if (name != QLatin1String(".") && name != QLatin1String(".."))
            add(name);
    }
    QT_CLOSEDIR(folder);
#endif
    return listing;
}
}

SynchronizerDirList::SynchronizerDirList(QWidget *w, bool hidden) : fileIterator(nullptr),
        parentWidget(w), ignoreHidden(hidden), currentUrl()
{
}

SynchronizerDirList::~SynchronizerDirList()
{
    if (fileIterator)
        delete fileIterator;

    QHashIterator< QString, FileItem *> lit(*this);
    while (lit.hasNext())
        delete lit.next().value();
}

FileItem *SynchronizerDirList::search(const QString &name, bool ignoreCase)
{
    if (!ignoreCase) {
        if (!contains(name))
            return nullptr;
        return (*this)[ name ];
    }

    QHashIterator<QString, FileItem *> iter(*this);
    iter.toFront();

    QString file = name.toLower();

    while (iter.hasNext()) {
        FileItem *item = iter.next().value();
        if (file == item->getName().toLower())
            return item;
    }
    return nullptr;
}

FileItem *SynchronizerDirList::first()
{
    if (fileIterator == nullptr)
        fileIterator = new QHashIterator<QString, FileItem *> (*this);

    fileIterator->toFront();
    if (fileIterator->hasNext())
        return fileIterator->next().value();
    return nullptr;
}

FileItem *SynchronizerDirList::next()
{
    if (fileIterator == nullptr)
        fileIterator = new QHashIterator<QString, FileItem *> (*this);

    if (fileIterator->hasNext())
        return fileIterator->next().value();
    return nullptr;
}

void SynchronizerDirList::load(const QString &urlIn)
{
    currentUrl = urlIn;
    // (fromUserInput() asks the drive whether the folder is there)
    const QUrl url = QDir::isAbsolutePath(urlIn) ? QUrl::fromLocalFile(urlIn) : QUrl::fromUserInput(urlIn, QString(), QUrl::AssumeLocalFile);

    if (url.isLocalFile()) {
#ifdef Q_OS_WIN
        const QString dir = FileSystem::ensureTrailingSlash(url).toLocalFile();
#else
        const QString dir = FileSystem::ensureTrailingSlash(url).path();
#endif
        const bool leaveOutHidden = ignoreHidden;
        PaneroWork::run(this, [dir, leaveOutHidden]() { return readFolder(dir, leaveOutHidden); }, [this, dir](const Listing &listing) {
            if (!listing.opened) {
                PaneroMessage::error(parentWidget, FileSystem::cannotOpen(dir, listing.code), i18n("Error"));
                emit finished(false);
                return;
            }
            for (const Listing::Entry &entry : listing.entries) {
                FileItem *item = FileSystem::createFileItemFromStat(entry.file, dir);
                item->setACL(entry.acl, entry.defaultAcl);
                insert(entry.file.name, item);
            }
            emit finished(true);
        });
        return;
    }
    KIO::ListJob *job = KIO::listDir(KrServices::escapeFileUrl(url), KIO::HideProgressInfo, true);
    connect(job, &KIO::ListJob::entries, this, &SynchronizerDirList::slotEntries);
    connect(job, &KIO::ListJob::result, this, &SynchronizerDirList::slotListResult);
}

void SynchronizerDirList::slotEntries(KIO::Job *job, const KIO::UDSEntryList& entries)
{
    auto *listJob = dynamic_cast<KIO::ListJob *>(job);
    for (const KIO::UDSEntry& entry : entries) {
        FileItem *item = FileSystem::createFileItemFromKIO(entry, listJob->url());
        if (item) {
            insert(item->getName(), item);
        }
    }
}

void SynchronizerDirList::slotListResult(KJob *job)
{
    if (job && job->error()) {
        job->uiDelegate()->showErrorMessage();
        emit finished(false);
        return;
    }
    emit finished(true);
}

