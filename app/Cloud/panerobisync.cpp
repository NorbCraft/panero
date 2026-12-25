/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerobisync.h"
#include "panerocloudutils.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <KI18n/KLocalizedString>

#include <algorithm>
#include <sys/stat.h>

namespace PaneroBisync
{
namespace
{
/// rclone's name for "no times": fs.ModTimeNotSupported, a hundred years
const double NoTimes = 100.0 * 365 * 24 * 3600 * 1e9;

qint64 contentTime(const struct stat &st)
{
#ifdef Q_OS_LINUX
    return qint64(st.st_mtim.tv_sec) * 1000 + st.st_mtim.tv_nsec / 1000000;
#else
    return qint64(st.st_mtime) * 1000;
#endif
}

qint64 changeTime(const struct stat &st) // of the content or the rights; no program can set it back
{
#ifdef Q_OS_LINUX
    return qint64(st.st_ctim.tv_sec) * 1000 + st.st_ctim.tv_nsec / 1000000;
#else
    return qint64(st.st_ctime) * 1000;
#endif
}

bool lookAt(const QString &path, struct stat *st)
{
#ifdef Q_OS_WIN
    return ::stat(QFile::encodeName(path).constData(), st) == 0;
#else
    return ::lstat(QFile::encodeName(path).constData(), st) == 0;
#endif
}

/// everything below @p path that is no folder; links are not followed
template<typename Visit>
void eachFile(const QString &path, const Visit &visit)
{
    QDirIterator it(path, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        struct stat st;
        if (!lookAt(file, &st)) // gone meanwhile
            continue;
        if (!S_ISDIR(st.st_mode) && !visit(file, st))
            return;
    }
}
}

Compare compareFromFeatures(const QByteArray &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (!o.contains(QStringLiteral("Precision")))
        return Compare::Unknown;
    if (o.value(QStringLiteral("Precision")).toDouble() < NoTimes)
        return Compare::Times;
    return o.value(QStringLiteral("Hashes")).toArray().isEmpty() ? Compare::Nothing : Compare::Checksums;
}

Result parse(int exitCode, const QString &log)
{
    Result r;
    // "- Path1  Renaming Path1 copy  - …/report.conflict1.docx"
    static const QRegularExpression renaming(QStringLiteral("\\bRenaming Path[12] copy\\b.*\\.conflict\\d+"));
    const QStringList lines = log.split(QLatin1Char('\n'));
    for (const QString &line : lines)
        r.conflicts += renaming.match(line).hasMatch() ? 1 : 0;
    if (exitCode == 0) {
        r.outcome = Outcome::Done;
        return r;
    }
    // Path1 is the cloud, Path2 the folder on this device (arguments())
    static const QRegularExpression many(QStringLiteral("too many deletes \\([^)]*?(\\d+) of (\\d+)\\) on (Path[12])"));
    const QRegularExpressionMatch m = many.match(log);
    if (m.hasMatch()) {
        r.outcome = Outcome::ManyDeleted;
        r.deleted = m.captured(1).toInt();
        r.total = m.captured(2).toInt();
        r.inCloud = m.captured(3) == QLatin1String("Path1");
        return r;
    }
    static const QRegularExpression empty(QStringLiteral("empty (prior|current) (Path[12]) listing"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch e = empty.match(log);
    if (e.hasMatch()) {
        r.outcome = e.captured(1) == QLatin1String("prior") ? Outcome::WasEmpty : Outcome::ManyDeleted;
        r.inCloud = e.captured(2) == QLatin1String("Path1");
        return r;
    }
    if (log.contains(QLatin1String("Bisync critical error: directory not found"))) {
        r.outcome = Outcome::CloudFolderMissing;
        return r;
    }
    // "Bisync critical error" alone also stands before "Error is retryable without --resync"
    if (log.contains(QLatin1String("Must run --resync")) || log.contains(QLatin1String("run --resync to recover"))
        || log.contains(QLatin1String("cannot find prior Path1 or Path2 listings"))) { // called "retryable", but never is
        r.outcome = Outcome::NeedsRepair;
        return r;
    }
    static const QRegularExpression offline(QStringLiteral("dial tcp|no such host|connection refused|network is unreachable|i/o timeout|TLS handshake timeout"));
    if (offline.match(log).hasMatch()) {
        r.noConnection = true;
        r.error = i18n("The drive cannot be reached. Panero tries again.");
        return r;
    }
    // without rclone's advice for its command line
    QStringList reasons;
    for (const QString &line : lines) {
        if (!line.contains(QLatin1String("Bisync aborted")) && !line.contains(QLatin1String("Failed to bisync")))
            reasons << line;
    }
    r.error = PaneroCloudUtils::rcloneErrorSummary(reasons.join(QLatin1Char('\n')), 2);
    return r;
}

QString cloudBackupFolder()
{
    return QStringLiteral(".panero-backup");
}

QString idFile()
{
    return QStringLiteral(".panero-cloud-id");
}

QString keepFile()
{
    return QStringLiteral(".panero-keep");
}

QStringList arguments(const Run &run)
{
    QStringList args{QStringLiteral("bisync"),
                     run.remote + QLatin1Char(':') + run.pin,
                     run.mirror,
                     QStringLiteral("--workdir"),
                     run.workdir,
                     QStringLiteral("--resilient"),
                     QStringLiteral("--recover"),
                     QStringLiteral("--create-empty-src-dirs"),
                     QStringLiteral("--color"),
                     QStringLiteral("never"),
                     QStringLiteral("--max-lock"),
                     QStringLiteral("2m"),
                     // changed on both sides: the newer one keeps the name, the other becomes
                     // "report.conflict1.docx", on both sides
                     QStringLiteral("--conflict-resolve"),
                     QStringLiteral("newer"),
                     QStringLiteral("--conflict-loser"),
                     QStringLiteral("num"),
                     QStringLiteral("--suffix-keep-extension"),
                     // part files of a run that was killed never go to the other side
                     QStringLiteral("--exclude"),
                     QStringLiteral("*.{{[0-9a-f]{1,8}}}.partial")};
    if (run.pin.isEmpty())
        args << QStringLiteral("--exclude") << (QLatin1Char('/') + cloudBackupFolder() + QLatin1String("/**")) << QStringLiteral("--exclude")
             << (QLatin1Char('/') + idFile());
    if (run.compare == Compare::Checksums)
        args << QStringLiteral("--compare") << QStringLiteral("size,checksum");
    if (run.resync)
        args << QStringLiteral("--resync");
    if (run.repair) {
        args << QStringLiteral("--resync-mode") << QStringLiteral("newer");
        if (!run.cloudBackup.isEmpty())
            args << QStringLiteral("--backup-dir1") << (run.remote + QLatin1Char(':') + run.cloudBackup);
    }
    if (run.force)
        args << QStringLiteral("--force");
    if ((run.repair || run.force) && !run.backup.isEmpty())
        args << QStringLiteral("--backup-dir2") << run.backup;
    if (!run.logFile.isEmpty())
        args << QStringLiteral("--log-level") << QStringLiteral("INFO") << QStringLiteral("--log-file") << run.logFile;
    return args;
}

QStringList copiedNames(const QString &log)
{
    static const QRegularExpression copied(QStringLiteral("^\\S+ \\S+ INFO +: (.+): (?:Multi-thread )?Copied \\("));
    QStringList names;
    const QStringList lines = log.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QRegularExpressionMatch m = copied.match(line);
        if (m.hasMatch())
            names << m.captured(1);
    }
    return names;
}

bool isPartFile(const QString &name)
{
    static const QRegularExpression part(QStringLiteral("\\.[0-9a-f]{1,8}\\.partial$"));
    return part.match(name).hasMatch();
}

QHash<QString, Listed> readList(const QByteArray &list)
{
    // -     1234 - - 2026-12-25T09:04:00.387820173+0000 "sub/a \"b\".txt"   (the name as Go quotes it)
    static const QRegularExpression entry(QStringLiteral("^- +(-?\\d+) \\S+ \\S+ (\\S+) \"(.*)\"$"));
    static const QRegularExpression code(QStringLiteral("\\\\(?:x([0-9a-f]{2})|u([0-9a-f]{4})|U([0-9a-f]{8})|(.))"));
    QHash<QString, Listed> files;
    const QStringList lines = QString::fromUtf8(list).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QRegularExpressionMatch m = entry.match(line);
        if (!m.hasMatch())
            continue;
        Listed file;
        file.size = m.captured(1).toLongLong();
        const QString time = m.captured(2); // with nanoseconds and the zone, or "-"
        const QDateTime when = QDateTime::fromString(time.left(23) + time.mid(29), Qt::ISODateWithMs);
        if (when.isValid())
            file.time = when.toMSecsSinceEpoch();
        const QString quoted = m.captured(3);
        QString name;
        int at = 0;
        for (auto it = code.globalMatch(quoted); it.hasNext();) {
            const QRegularExpressionMatch c = it.next();
            name += quoted.midRef(at, c.capturedStart() - at);
            at = c.capturedEnd();
            const QString number = c.captured(1) + c.captured(2) + c.captured(3);
            if (!number.isEmpty()) {
                const uint value = number.toUInt(nullptr, 16);
                name += QString::fromUcs4(&value, 1);
            } else {
                static const QString letters = QStringLiteral("abfnrtv"), meant = QStringLiteral("\a\b\f\n\r\t\v");
                const int letter = letters.indexOf(c.captured(4));
                name += letter < 0 ? c.captured(4) : QString(meant.at(letter));
            }
        }
        files.insert(name + quoted.midRef(at), file);
    }
    return files;
}

namespace
{
/// What the last run that went well left behind, for one kept folder.
class LastRun
{
public:
    explicit LastRun(const Mirror &mirror)
        : m_root(mirror.path)
        , m_goodRun(mirror.goodRun)
    {
        if (mirror.goodRun <= 0 || mirror.lists.isEmpty())
            return;
        m_cloud = read(mirror.lists, QStringLiteral("*.path1.lst")); // (after a stop they have other names)
        m_here = read(mirror.lists, QStringLiteral("*.path2.lst"));
    }

    /// Both sides had this file as it is now.
    bool has(const QString &file, const struct stat &st) const
    {
        const QString name = m_root.relativeFilePath(file);
        const auto here = m_here.constFind(name);
        return here != m_here.constEnd() && m_cloud.contains(name) && here->size == qint64(st.st_size)
            && (here->time < 0 || here->time == contentTime(st)) && changeTime(st) < m_goodRun;
    }
    bool knows(const QString &file) const { return m_here.contains(m_root.relativeFilePath(file)); }

private:
    static QHash<QString, Listed> read(const QString &folder, const QString &pattern)
    {
        const QStringList names = QDir(folder).entryList({pattern}, QDir::Files);
        QFile list(folder + QLatin1Char('/') + names.value(0));
        return names.count() == 1 && list.open(QIODevice::ReadOnly) ? readList(list.readAll()) : QHash<QString, Listed>();
    }

    const QDir m_root;
    const qint64 m_goodRun;
    QHash<QString, Listed> m_cloud;
    QHash<QString, Listed> m_here;
};
}

Changes changes(const Mirror &mirror)
{
    Changes found;
    const LastRun last(mirror);
    const QString mark = QDir(mirror.path).filePath(idFile()); // Panero's own, never synchronised
    eachFile(mirror.path, [&](const QString &file, const struct stat &st) {
        if (!S_ISREG(st.st_mode) || isPartFile(file) || file == mark)
            return true;
        found.changed = changeTime(st) >= mirror.goodRun;
        if (!found.changed && !last.knows(file))
            found.unlisted << file;
        return !found.changed;
    });
    found.unlisted.sort();
    return found;
}

Released release(const Mirror &mirror)
{
    Released r;
    QSet<QString> copied; // by the first run
    if (mirror.firstRun && !mirror.firstLog.isEmpty()) {
        QFile log(mirror.firstLog);
        if (log.open(QIODevice::ReadOnly)) {
            const QStringList names = copiedNames(QString::fromUtf8(log.readAll()));
            copied = QSet<QString>(names.cbegin(), names.cend());
        }
    }
    const QDir root(mirror.path);
    const LastRun last(mirror);
    QStringList known;
    eachFile(mirror.path, [&](const QString &file, const struct stat &st) {
        bool inCloud = false;
        if (S_ISREG(st.st_mode)) {
            inCloud = isPartFile(file) || last.has(file, st)
                // it came with the first run and still has the time the cloud gave it
                || (contentTime(st) < mirror.firstRun && changeTime(st) >= mirror.firstRun && copied.contains(root.relativeFilePath(file)));
        }
        if (inCloud)
            known << file;
        else
            ++r.toTrash;
        return true;
    });
    for (const QString &file : qAsConst(known)) {
        if (QFile::remove(file))
            ++r.deleted;
        else
            ++r.toTrash;
    }
    // the folders that are empty now, the inner ones first
    QStringList folders;
    QDirIterator it(mirror.path, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext())
        folders << it.next();
    std::sort(folders.begin(), folders.end(), [](const QString &a, const QString &b) { return a.length() > b.length(); });
    folders << mirror.path;
    for (const QString &folder : qAsConst(folders))
        QDir().rmdir(folder);
    if (QFileInfo::exists(mirror.path) && !QFile::moveToTrash(mirror.path))
        r.error = i18np("1 file is not in the cloud and could not be moved to the Trash. It is still in %2.",
                        "%1 files are not in the cloud and could not be moved to the Trash. They are still in %2.", r.toTrash, mirror.path);
    return r;
}
} // namespace PaneroBisync
