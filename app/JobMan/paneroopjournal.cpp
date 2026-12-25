/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroopjournal.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <KCoreAddons/KFileUtils>

#include <algorithm>
#include <cstdio>
#include <QtConcurrent/QtConcurrentRun>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace
{
QString defaultPath()
{
#ifdef Q_OS_WIN
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/operations.jsonl");
#else
    // XDG state: what survives a restart but is not worth a backup (Qt 5 has no
    // StateLocation)
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base))
        base = QDir::homePath() + QStringLiteral("/.local/state");
    return base + QStringLiteral("/panero/operations.jsonl");
#endif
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
                       {QStringLiteral("process"), e.process},
                       {QStringLiteral("time"), e.started.toUTC().toString(Qt::ISODate)}};
}

/// Held while the file is written: another Panero may write its lines now. Without the
/// lock (a folder that takes no new files) it goes on as before.
void lockJournal(QLockFile &lock)
{
    lock.setStaleLockTime(10000);
    lock.tryLock(10000);
}

/// The process a work folder names (".panero-pack-PID-XXXXXX"); 0 when it names none.
qint64 ownerOf(const QString &workFolder)
{
    static const QRegularExpression pattern(QStringLiteral("^\\.panero-(?:pack|extract)-(\\d+)-"));
    return pattern.match(workFolder).captured(1).toLongLong();
}

/// The work folders in @p folder that nobody works in, written since @p since.
QStringList workFolders(const QString &folder, const QString &pattern, const QDateTime &since)
{
    QStringList found;
    const QFileInfoList work = QDir(folder).entryInfoList({pattern}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : work) {
        const qint64 pid = ownerOf(info.fileName());
        if (pid > 0 && !PaneroOperationJournal::processMark(pid).isEmpty())
            continue; // a Panero that runs is filling it (or one with its number: then it stays)
        if (!since.isValid() || info.lastModified() >= since)
            found.append(info.filePath());
    }
    return found;
}

void syncFile(QFile &file)
{
    file.flush();
#ifdef Q_OS_WIN
    ::_commit(file.handle());
#else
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
    static const QString self = processMark(QCoreApplication::applicationPid());
    e.process = self;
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
        QLockFile lock(path + QStringLiteral(".lock"));
        lockJournal(lock);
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
            e.process = o.value(QStringLiteral("process")).toString();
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

QString PaneroOperationJournal::processMark(qint64 pid)
{
#ifdef Q_OS_LINUX
    // the start time is the 22nd field; the second one, the name, may hold blanks and brackets
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (stat.open(QIODevice::ReadOnly)) {
        const QByteArray line = stat.readAll();
        const QList<QByteArray> fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
        if (fields.size() > 19 && fields.at(0) != "Z")
            return QString::number(pid) + QLatin1Char('-') + QString::fromLatin1(fields.at(19));
    }
#elif defined(Q_OS_WIN)
    QString mark;
    if (HANDLE process = pid > 0 ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, DWORD(pid)) : nullptr) {
        FILETIME begun, other;
        if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT && GetProcessTimes(process, &begun, &other, &other, &other))
            mark = QStringLiteral("%1-%2").arg(pid).arg((quint64(begun.dwHighDateTime) << 32) | begun.dwLowDateTime);
        CloseHandle(process);
    }
    return mark;
#else
    Q_UNUSED(pid)
#endif
    return QString();
}

bool PaneroOperationJournal::stillRuns(const PaneroJournalEntry &entry)
{
    return !entry.process.isEmpty() && processMark(entry.process.section(QLatin1Char('-'), 0, 0).toLongLong()) == entry.process;
}

void PaneroOperationJournal::compact(const QList<PaneroJournalEntry> &keep)
{
    m_writer.waitForDone();
    QLockFile lock(m_path + QStringLiteral(".lock"));
    lockJournal(lock);
    compactNow(keep);
}

void PaneroOperationJournal::checkAtStart()
{
    // in the writer thread: lines of operations that start meanwhile come after the
    // rewrite and are kept
    QtConcurrent::run(&m_writer, [this]() {
        QList<PaneroJournalEntry> open;
        {
            QDir().mkpath(QFileInfo(m_path).path());
            QLockFile lock(m_path + QStringLiteral(".lock"));
            lockJournal(lock);
            open = interrupted();
            compactNow(open); // also what runs now: its end is still to come
        }
        open.erase(std::remove_if(open.begin(), open.end(), &PaneroOperationJournal::stillRuns), open.end());
        for (int i = open.size() - 1; i >= 0; --i) {
            if (open.at(i).type != QLatin1String("rename"))
                continue;
            const QStringList names = restoreNames(open.at(i));
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                fprintf(stderr, "ui: interrupted rename restored=%s\n", qPrintable(names.join(QLatin1Char('|'))));
            end(open.at(i).id, QStringLiteral("resolved"));
            open.removeAt(i);
        }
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

QStringList PaneroOperationJournal::restoreNames(const PaneroJournalEntry &entry)
{
    const auto taken = [](const QString &path) {
        const QFileInfo info(path);
        return info.exists() || info.isSymLink();
    };
    QStringList given;
    for (int i = 0; i + 2 < entry.sources.size(); i += 3) {
        const QString oldName = entry.sources.at(i).toLocalFile();
        const QString hidden = entry.sources.at(i + 1).toLocalFile();
        const QString newName = entry.sources.at(i + 2).toLocalFile();
        if (hidden.isEmpty() || oldName.isEmpty() || !QFileInfo(hidden).fileName().startsWith(QLatin1String(".panero-rename-")) || !taken(hidden))
            continue;
        QString name = !taken(oldName) ? oldName : newName;
        if (name.isEmpty() || taken(name)) {
            const QUrl folder = QUrl::fromLocalFile(QFileInfo(oldName).absolutePath());
            name = QFileInfo(oldName).absolutePath() + QLatin1Char('/') + KFileUtils::suggestName(folder, QFileInfo(oldName).fileName());
        }
        if (QFile::rename(hidden, name))
            given << QFileInfo(name).fileName();
    }
    return given;
}

QStringList PaneroOperationJournal::partialFiles(const PaneroJournalEntry &entry, int limit)
{
    QStringList found;
    if (!entry.destination.isLocalFile())
        return found;
    const QString dest = QDir::cleanPath(entry.destination.toLocalFile());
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
    const QDateTime workSince = entry.started.isValid() ? since : QDateTime();

    if (entry.type == QLatin1String("pack")) {
        // the packer's work folder next to the archive (KrArcHandler::pack)
        return workFolders(QFileInfo(dest).absolutePath(), QStringLiteral(".panero-pack-*"), workSince);
    }
    if (entry.type == QLatin1String("unpack")) // the same of unpacking (KrArcHandler::unpack)
        return workFolders(QFileInfo(dest).absoluteFilePath(), QStringLiteral(".panero-extract-*"), workSince);
    if (entry.type != QLatin1String("copy") && entry.type != QLatin1String("move"))
        return found; // deleting leaves no partial files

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
    if (isNewName(entry)) {
        scanFolder(dest, localSource(entry.sources.first()));
        return found;
    }
    for (const QUrl &source : entry.sources) {
        const QString name = source.adjusted(QUrl::StripTrailingSlash).fileName();
        if (name.isEmpty())
            continue;
        const QString target = dest + QLatin1Char('/') + name;
        const QFileInfo info(target);
        if (info.isDir() && !info.isSymLink()) {
            scanFolder(target, localSource(source));
        } else if (info.exists() || isPartial(target + QStringLiteral(".part"))) {
            if (isPartial(target + QStringLiteral(".part")))
                found.append(target + QStringLiteral(".part"));
            else if (isCutOff(target, localSource(source)))
                found.append(target);
        }
    }
    return found;
}

bool PaneroOperationJournal::isNewName(const PaneroJournalEntry &entry)
{
    if (entry.sources.size() != 1 || !entry.destination.isLocalFile()
        || (entry.type != QLatin1String("copy") && entry.type != QLatin1String("move")))
        return false;
    const QUrl source = entry.sources.first().adjusted(QUrl::StripTrailingSlash);
    if (!source.isLocalFile())
        return false; // cannot be told without asking the server
    const QDir from(source.toLocalFile());
    const QDir to(entry.destination.toLocalFile());
    if (!from.exists() || !to.exists() || to.exists(source.fileName())
        || (entry.started.isValid() && QFileInfo(to.absolutePath()).lastModified() < entry.started.addSecs(-60)))
        return false;
    // everything in it comes from the source: a folder the item went into (or would have,
    // had it come so far) is empty or has something else in it
    const QStringList names = to.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    return !names.isEmpty() && std::all_of(names.cbegin(), names.cend(), [&from](const QString &name) {
        return from.exists(name) || (name.endsWith(QLatin1String(".part")) && from.exists(name.left(name.size() - 5)));
    });
}

bool PaneroOperationJournal::isUnfinishedCopy(const QFileInfo &source, const QFileInfo &copy, const QDateTime &started)
{
    // a finished copy has its source's size (and KIO gives it the source's date at the end)
    if (!copy.isFile() || copy.isSymLink() || !source.isFile() || copy.size() >= source.size()
        || (started.isValid() && copy.lastModified() < started.addSecs(-60)))
        return false;
    // shorter because it was cut off, or because somebody has edited it? A cut-off copy
    // ends in the middle of its source.
    constexpr qint64 Block = 64 * 1024;
    const qint64 from = std::max<qint64>(0, copy.size() - Block);
    QFile a(source.filePath()), b(copy.filePath());
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly) || !a.seek(from) || !b.seek(from))
        return false;
    const QByteArray end = b.read(Block);
    return end.size() == copy.size() - from && a.read(end.size()) == end;
}

bool PaneroOperationJournal::removePartialFiles(const PaneroJournalEntry &entry, const QStringList &paths)
{
    // The question may have waited for hours. Only what is a partial file now: not a
    // file that somebody edited meanwhile, not one that another Panero has finished.
    const QStringList now = partialFiles(entry);
    bool all = true;
    for (const QString &path : paths) {
        if (!now.contains(path))
            continue;
        const QFileInfo info(path);
        if (info.isDir() && !info.isSymLink())
            all = QDir(path).removeRecursively() && all; // a work folder: made by Panero, for Panero
        else
            all = QFile::moveToTrash(path) && all;
    }
    return all;
}
