/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroopjournal.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

#include <cstdio>
#include <QtConcurrent/QtConcurrentRun>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

namespace
{
QString defaultPath()
{
    // XDG state: what survives a restart but is not worth a backup (Qt 5 has no
    // StateLocation)
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base))
        base = QDir::homePath() + QStringLiteral("/.local/state");
    return base + QStringLiteral("/panero/operations.jsonl");
}

QString urlText(const QUrl &url)
{
    return url.toString(QUrl::RemovePassword);
}

QByteArray lineOf(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

QJsonObject beginObject(const PaneroJournalEntry &e)
{
    QJsonArray sources;
    for (const QUrl &url : e.sources)
        sources.append(urlText(url));
    return QJsonObject{{QStringLiteral("id"), e.id},
                       {QStringLiteral("event"), QStringLiteral("begin")},
                       {QStringLiteral("type"), e.type},
                       {QStringLiteral("sources"), sources},
                       {QStringLiteral("destination"), urlText(e.destination)},
                       {QStringLiteral("time"), e.started.toUTC().toString(Qt::ISODate)}};
}

void syncFile(QFile &file)
{
    file.flush();
#ifndef Q_OS_WIN
    ::fsync(file.handle());
#endif
}
} // namespace

PaneroOperationJournal::PaneroOperationJournal(const QString &path, QObject *parent)
    : QObject(parent)
    , m_path(path.isEmpty() ? defaultPath() : path)
{
    m_writer.setMaxThreadCount(1);
    m_writer.setExpiryTimeout(5000);
}

PaneroOperationJournal::~PaneroOperationJournal()
{
    m_writer.waitForDone();
}

PaneroOperationJournal *PaneroOperationJournal::self()
{
    static auto *journal = new PaneroOperationJournal();
    return journal;
}

QString PaneroOperationJournal::begin(const QString &type, const QList<QUrl> &sources, const QUrl &destination)
{
    PaneroJournalEntry e;
    e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    e.type = type;
    e.sources = sources;
    e.destination = destination;
    e.started = QDateTime::currentDateTime();
    append(lineOf(beginObject(e)));
    return e.id;
}

void PaneroOperationJournal::end(const QString &id, const QString &result)
{
    if (id.isEmpty())
        return;
    append(lineOf(QJsonObject{{QStringLiteral("id"), id},
                              {QStringLiteral("event"), QStringLiteral("end")},
                              {QStringLiteral("result"), result}}));
}

void PaneroOperationJournal::append(const QByteArray &line)
{
    const QString path = m_path;
    QtConcurrent::run(&m_writer, [path, line]() {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
            return;
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        file.write(line);
        syncFile(file);
    });
}

void PaneroOperationJournal::flush()
{
    m_writer.waitForDone();
}

QList<PaneroJournalEntry> PaneroOperationJournal::interrupted() const
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QList<PaneroJournalEntry> begun;
    QHash<QString, int> index;
    while (!file.atEnd()) {
        // a line cut off by the crash is not valid JSON and is skipped
        const QJsonObject o = QJsonDocument::fromJson(file.readLine()).object();
        const QString id = o.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        const QString event = o.value(QStringLiteral("event")).toString();
        if (event == QLatin1String("begin")) {
            PaneroJournalEntry e;
            e.id = id;
            e.type = o.value(QStringLiteral("type")).toString();
            for (const QJsonValue &v : o.value(QStringLiteral("sources")).toArray())
                e.sources.append(QUrl(v.toString()));
            e.destination = QUrl(o.value(QStringLiteral("destination")).toString());
            e.started = QDateTime::fromString(o.value(QStringLiteral("time")).toString(), Qt::ISODate).toLocalTime();
            index.insert(id, int(begun.size()));
            begun.append(e);
        } else if (event == QLatin1String("end") && index.contains(id)) {
            begun[index.value(id)].id.clear(); // ended
        }
    }
    QList<PaneroJournalEntry> open;
    for (const PaneroJournalEntry &e : qAsConst(begun)) {
        if (!e.id.isEmpty())
            open.append(e);
    }
    return open;
}

void PaneroOperationJournal::compact(const QList<PaneroJournalEntry> &keep)
{
    m_writer.waitForDone();
    compactNow(keep);
}

void PaneroOperationJournal::checkAtStart()
{
    // in the writer thread: lines of operations that start meanwhile come after the
    // rewrite and are kept
    QtConcurrent::run(&m_writer, [this]() {
        const QList<PaneroJournalEntry> open = interrupted();
        compactNow(open);
        QList<QStringList> partial;
        for (const PaneroJournalEntry &e : open)
            partial.append(partialFiles(e));
        QMetaObject::invokeMethod(
            this,
            [this, open, partial]() {
                m_pending = open;
                m_pendingPartial = partial;
                if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
                    for (int i = 0; i < open.size(); ++i)
                        fprintf(stderr, "ui: interrupted %s to %s partial=%d\n", qPrintable(open.at(i).type),
                                qPrintable(open.at(i).destination.toDisplayString(QUrl::PreferLocalFile)), int(partial.at(i).size()));
                    fprintf(stderr, "ui: journal checked interrupted=%d\n", int(open.size()));
                }
                Q_EMIT interruptedFound();
                Q_EMIT pendingChanged();
            },
            Qt::QueuedConnection);
    });
}

void PaneroOperationJournal::resolve(const QString &id)
{
    for (int i = 0; i < m_pending.size(); ++i) {
        if (m_pending.at(i).id == id) {
            m_pending.removeAt(i);
            m_pendingPartial.removeAt(i);
            end(id, QStringLiteral("resolved"));
            Q_EMIT pendingChanged();
            return;
        }
    }
}

void PaneroOperationJournal::compactNow(const QList<PaneroJournalEntry> &keep)
{
    QSaveFile file(m_path);
    if (keep.isEmpty() && !QFile::exists(m_path))
        return;
    QDir().mkpath(QFileInfo(m_path).path());
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    for (const PaneroJournalEntry &e : keep)
        file.write(lineOf(beginObject(e)));
    file.commit(); // QSaveFile syncs before the rename
}

QStringList PaneroOperationJournal::partialFiles(const PaneroJournalEntry &entry, int limit)
{
    QStringList found;
    if (!entry.destination.isLocalFile())
        return found;
    const QString dest = entry.destination.toLocalFile();
    int looked = 0;
    // a ".part" file counts only if it was written after the operation began: one of
    // a browser's downloads in the same folder is not Panero's
    const QDateTime since = entry.started.addSecs(-60);
    auto isPartial = [&](const QString &path) {
        const QFileInfo info(path);
        return path.endsWith(QLatin1String(".part")) && info.isFile() && !info.isSymLink()
            && (!entry.started.isValid() || info.lastModified() >= since);
    };
    // KIO copies a local file under its final name (no ".part"): a file of the copy
    // that was written after the operation began and differs in size from its source
    // was cut off
    auto isCutOff = [&](const QString &path, const QString &source) {
        return !source.isEmpty() && isUnfinishedCopy(QFileInfo(source), QFileInfo(path), entry.started);
    };
    // folder: in the destination; from: the matching source folder (empty when unknown)
    auto scanFolder = [&](const QString &folder, const QString &from) {
        QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext() && looked < limit) {
            const QString path = it.next();
            ++looked;
            if (isPartial(path) || isCutOff(path, from.isEmpty() ? QString() : from + path.mid(folder.size())))
                found.append(path);
        }
    };
    auto localSource = [](const QUrl &url) {
        return url.isLocalFile() ? url.adjusted(QUrl::StripTrailingSlash).toLocalFile() : QString();
    };

    if (entry.type == QLatin1String("pack")) {
        // the packer's work folder next to the archive (KrArcHandler::pack)
        const QFileInfo archive(dest);
        const QStringList work = QDir(archive.absolutePath())
                                     .entryList({QStringLiteral(".panero-pack-*")}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
        for (const QString &name : work)
            found.append(archive.absolutePath() + QLatin1Char('/') + name);
        return found;
    }
    if (entry.type != QLatin1String("copy") && entry.type != QLatin1String("move"))
        return found; // delete and unpack leave no partial files Panero knows of

    if (!QFileInfo(dest).isDir()) {
        // one file copied to a new name: "name.part", or the name itself cut off
        if (isPartial(dest + QStringLiteral(".part")))
            found.append(dest + QStringLiteral(".part"));
        else if (entry.sources.size() == 1 && isCutOff(dest, localSource(entry.sources.first())))
            found.append(dest);
        return found;
    }
    // into a folder: the items keep their names there. One folder copied to a new
    // name (the destination did not exist before) is the destination itself.
    bool inside = false;
    for (const QUrl &source : entry.sources) {
        const QString name = source.adjusted(QUrl::StripTrailingSlash).fileName();
        if (name.isEmpty())
            continue;
        const QString target = dest + QLatin1Char('/') + name;
        const QFileInfo info(target);
        if (info.isDir() && !info.isSymLink()) {
            inside = true;
            scanFolder(target, localSource(source));
        } else if (info.exists() || isPartial(target + QStringLiteral(".part"))) {
            inside = true;
            if (isPartial(target + QStringLiteral(".part")))
                found.append(target + QStringLiteral(".part"));
            else if (isCutOff(target, localSource(source)))
                found.append(target);
        }
    }
    if (!inside && entry.sources.size() == 1 && QFileInfo(dest).lastModified() >= since)
        scanFolder(dest, localSource(entry.sources.first()));
    return found;
}

bool PaneroOperationJournal::isUnfinishedCopy(const QFileInfo &source, const QFileInfo &copy, const QDateTime &started)
{
    // a finished copy has its source's size (and KIO gives it the source's date at the end)
    return copy.isFile() && !copy.isSymLink() && source.isFile() && copy.size() != source.size()
        && (!started.isValid() || copy.lastModified() >= started.addSecs(-60));
}

bool PaneroOperationJournal::removePartialFiles(const QStringList &paths, const QDateTime &started)
{
    bool all = true;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        // only what partialFiles() finds: ".part" files, the packer's work folders, and
        // files a copy cut off (written since the operation began); never a folder and
        // never an older file
        const bool cutOff = started.isValid() && info.isFile() && !info.isSymLink() && info.lastModified() >= started.addSecs(-60);
        if (info.isDir() && !info.isSymLink() && info.fileName().startsWith(QLatin1String(".panero-pack-"))) {
            all = QDir(path).removeRecursively() && all;
        } else if ((path.endsWith(QLatin1String(".part")) && (info.isFile() || info.isSymLink())) || cutOff) {
            all = QFile::remove(path) && all;
        } else if (info.exists() || info.isSymLink()) {
            all = false;
        }
    }
    return all;
}
