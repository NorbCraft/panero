/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosettingsarchive.h"
#include "../ToolKit/panerosafewriter.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <KArchive/KArchiveDirectory>
#include <KArchive/KArchiveFile>
#include <KArchive/KTar>
#include <KI18n/KLocalizedString>

namespace PaneroSettingsArchive
{
const char *const ManifestName = "PANERO-SETTINGS.txt";

namespace
{
const char ManifestHeader[] = "Panero settings export";
const char ConfigName[] = "config/panerorc";
const char GuiPrefix[] = "kxmlgui5/panero/";
const char DataPrefix[] = "data/panero/";
const int MaxEntries = 200;
const qint64 MaxFileSize = 16 * 1024 * 1024;
const qint64 MaxTotalSize = 64 * 1024 * 1024;

const QRegularExpression &guiFile()
{
    static const QRegularExpression re(QStringLiteral("^kxmlgui5/panero/[A-Za-z0-9][A-Za-z0-9._-]*\\.rc$"));
    return re;
}

const QRegularExpression &dataFile()
{
    static const QRegularExpression re(QStringLiteral("^data/panero/[A-Za-z0-9][A-Za-z0-9._-]*\\.xml$"));
    return re;
}

void setError(QString *error, const QString &text)
{
    if (error)
        *error = text;
}

void addFolder(const QString &dir, const QString &pattern, const QString &prefix, QVector<Item> *items)
{
    const QFileInfoList files = QDir(dir).entryInfoList({pattern}, QDir::Files | QDir::Hidden, QDir::Name);
    for (const QFileInfo &fi : files) {
        const QString name = prefix + fi.fileName();
        if (!isAllowedFileName(name))
            continue;
        Item item;
        item.archiveName = name;
        item.localPath = fi.absoluteFilePath();
        item.size = fi.size();
        items->append(item);
    }
}

struct Walk {
    const Locations *locations = nullptr;
    Contents *contents = nullptr;
    int entries = 0;
    qint64 total = 0;
    bool manifest = false;
    QString error;
};

bool walk(const KArchiveDirectory *dir, const QString &prefix, Walk *w)
{
    const QStringList names = dir->entries();
    for (const QString &name : names) {
        const QString path = prefix.isEmpty() ? name : prefix + QLatin1Char('/') + name;
        if (++w->entries > MaxEntries) {
            w->error = i18n("The file has too many entries for a Panero settings export.");
            return false;
        }
        if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")
            || name.contains(QLatin1Char('\\')) || name.contains(QLatin1Char(':'))) {
            w->error = i18n("The file contains an unsafe path: %1", path);
            return false;
        }
        const KArchiveEntry *entry = dir->entry(name);
        if (!entry)
            continue;
        if (!entry->symLinkTarget().isEmpty()) {
            w->error = i18n("The file contains a link, which a Panero settings export never has: %1", path);
            return false;
        }
        if (entry->isDirectory()) {
            if (!isAllowedFolderName(path)) {
                w->error = i18n("The file contains an unexpected folder: %1", path);
                return false;
            }
            if (!walk(static_cast<const KArchiveDirectory *>(entry), path, w))
                return false;
            continue;
        }
        if (!entry->isFile() || !isAllowedFileName(path)) {
            w->error = i18n("The file contains an unexpected entry: %1", path);
            return false;
        }
        const auto *file = static_cast<const KArchiveFile *>(entry);
        if (file->size() < 0 || file->size() > MaxFileSize) {
            w->error = i18n("A file in the export is too large: %1", path);
            return false;
        }
        w->total += file->size();
        if (w->total > MaxTotalSize) {
            w->error = i18n("The export is too large.");
            return false;
        }
        if (path == QLatin1String(ManifestName)) {
            const QString text = QString::fromUtf8(file->data());
            if (!text.startsWith(QLatin1String(ManifestHeader))) {
                w->error = i18n("This is not a Panero settings export.");
                return false;
            }
            w->contents->manifest = text;
            w->manifest = true;
            continue;
        }
        Item item;
        item.archiveName = path;
        item.localPath = targetPath(path, *w->locations);
        item.size = file->size();
        w->contents->items.append(item);
    }
    return true;
}
} // namespace

Locations defaultLocations()
{
    Locations l;
    l.configDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    l.dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return l;
}

bool isAllowedFileName(const QString &archiveName)
{
    return archiveName == QLatin1String(ManifestName) || archiveName == QLatin1String(ConfigName)
        || guiFile().match(archiveName).hasMatch() || dataFile().match(archiveName).hasMatch();
}

bool isAllowedFolderName(const QString &archiveName)
{
    static const QStringList folders = {QStringLiteral("config"), QStringLiteral("kxmlgui5"), QStringLiteral("kxmlgui5/panero"),
                                        QStringLiteral("data"), QStringLiteral("data/panero")};
    return folders.contains(archiveName);
}

QString targetPath(const QString &archiveName, const Locations &locations)
{
    if (archiveName == QLatin1String(ConfigName))
        return locations.configDir + QStringLiteral("/panerorc");
    if (guiFile().match(archiveName).hasMatch())
        return locations.dataDir + QLatin1Char('/') + archiveName; // kxmlgui5/panero/<name>.rc
    if (dataFile().match(archiveName).hasMatch())
        return locations.dataDir + QStringLiteral("/panero/") + archiveName.mid(int(qstrlen(DataPrefix)));
    return QString();
}

QVector<Item> collect(const Locations &locations)
{
    QVector<Item> items;
    const QFileInfo config(locations.configDir + QStringLiteral("/panerorc"));
    if (config.isFile()) {
        Item item;
        item.archiveName = QLatin1String(ConfigName);
        item.localPath = config.absoluteFilePath();
        item.size = config.size();
        items.append(item);
    }
    addFolder(locations.dataDir + QStringLiteral("/kxmlgui5/panero"), QStringLiteral("*.rc"), QLatin1String(GuiPrefix), &items);
    // only the top level: the cloud configuration lives elsewhere (<config>/panero/cloud)
    addFolder(locations.dataDir + QStringLiteral("/panero"), QStringLiteral("*.xml"), QLatin1String(DataPrefix), &items);
    return items;
}

bool isPersonal(const QStringList &group, const QString &key)
{
    static const QStringList groups = {QStringLiteral("Panero Recent"), QStringLiteral("Private"), QStringLiteral("Text Places")};
    static const QStringList keys = {QStringLiteral("Chooser Folders"), QStringLiteral("Save Folder"), QStringLiteral("Undo Folder"),
                                     QStringLiteral("Search For")};
    return groups.contains(group.value(0)) || group.contains(QLatin1String("History")) || keys.contains(key)
        || key.startsWith(QLatin1String("Recent ")) || key.endsWith(QLatin1String("History")) || key.endsWith(QLatin1String("Completion"));
}

QByteArray withoutPersonal(const QByteArray &panerorc)
{
    // KConfig's file: "[Group][Subgroup]" and "Key[options]=Value", one line each
    QByteArray kept;
    QStringList group;
    for (const QByteArray &line : panerorc.split('\n')) {
        const QString text = QString::fromUtf8(line).trimmed();
        if (text.startsWith(QLatin1Char('[')) && text.endsWith(QLatin1Char(']'))) {
            group = text.mid(1, text.size() - 2).split(QStringLiteral("]["));
            if (isPersonal(group, QString()))
                continue;
        } else {
            const QString key = text.section(QLatin1Char('='), 0, 0).section(QLatin1Char('['), 0, 0).trimmed();
            if (text.contains(QLatin1Char('=')) && isPersonal(group, key))
                continue;
        }
        kept += line + '\n';
    }
    if (!panerorc.endsWith('\n'))
        kept.chop(1);
    else if (kept.endsWith("\n\n"))
        kept.chop(1);
    return kept;
}

bool writeArchive(const QString &archivePath, const QVector<Item> &items, const QString &version, Lists lists, QString *error)
{
    // names of folders and servers are in it: only the user may read it, from the first byte on
    // (a temporary file is 0600, and KTar keeps that)
    QTemporaryFile staged(archivePath + QStringLiteral(".XXXXXX.part"));
    if (!staged.open()) {
        setError(error, i18n("Could not create %1.", archivePath));
        return false;
    }
    const QString part = PaneroSafeWriter::release(staged); // (KTar replaces it with its own)
    const QDateTime now = QDateTime::currentDateTime();
    QStringList names;
    for (const Item &item : items)
        names << item.archiveName;
    const QString manifest = QStringLiteral("%1\nVersion: %2\nCreated: %3\nFiles: %4\n"
                                            "Cloud drives, their accounts and keys are not included.\n")
                                 .arg(QLatin1String(ManifestHeader), version, now.toString(Qt::ISODate),
                                      names.join(QStringLiteral(", ")));
    {
        KTar tar(part, QStringLiteral("application/x-gzip"));
        if (!tar.open(QIODevice::WriteOnly)) {
            setError(error, i18n("Could not create %1.", archivePath));
            return false;
        }
        bool ok = tar.writeFile(QLatin1String(ManifestName), manifest.toUtf8(), 0100644, QString(), QString(), now, now, now);
        for (const Item &item : items) {
            if (!ok)
                break;
            QFile file(item.localPath);
            if (!file.open(QIODevice::ReadOnly)) {
                setError(error, i18n("Could not read %1.", item.localPath));
                tar.close();
                QFile::remove(part);
                return false;
            }
            QByteArray data = file.readAll();
            if (lists == Lists::LeaveOut && item.archiveName == QLatin1String(ConfigName))
                data = withoutPersonal(data);
            const QDateTime modified = QFileInfo(item.localPath).lastModified();
            ok = tar.writeFile(item.archiveName, data, 0100600, QString(), QString(), modified, modified, modified);
        }
        if (!tar.close() || !ok) {
            setError(error, i18n("Could not write %1.", archivePath));
            QFile::remove(part);
            return false;
        }
    }
    // in one step: an older export stays when this fails
    const bool placed = PaneroSafeWriter::renameOver(part, archivePath);
    if (!placed) {
        setError(error, i18n("Could not write %1.", archivePath));
        QFile::remove(part);
        return false;
    }
    return true;
}

bool readArchive(const QString &archivePath, const Locations &locations, Contents *contents, QString *error)
{
    *contents = Contents();
    KTar tar(archivePath);
    if (!tar.open(QIODevice::ReadOnly) || !tar.directory()) {
        setError(error, i18n("The file could not be opened as a .tar.gz archive."));
        return false;
    }
    Walk w;
    w.locations = &locations;
    w.contents = contents;
    if (!walk(tar.directory(), QString(), &w)) {
        setError(error, w.error);
        *contents = Contents();
        return false;
    }
    if (!w.manifest) {
        setError(error, i18n("This is not a Panero settings export (%1 is missing).", QLatin1String(ManifestName)));
        *contents = Contents();
        return false;
    }
    if (contents->items.isEmpty()) {
        setError(error, i18n("The export contains no settings."));
        *contents = Contents();
        return false;
    }
    return true;
}

bool stage(const QString &archivePath, const Contents &contents, const QString &stageDir, QString *error)
{
    KTar tar(archivePath);
    if (!tar.open(QIODevice::ReadOnly) || !tar.directory()) {
        setError(error, i18n("The file could not be opened as a .tar.gz archive."));
        return false;
    }
    for (const Item &item : contents.items) {
        if (!isAllowedFileName(item.archiveName) || item.archiveName == QLatin1String(ManifestName)) {
            setError(error, i18n("The file contains an unexpected entry: %1", item.archiveName));
            return false;
        }
        const KArchiveEntry *entry = tar.directory()->entry(item.archiveName);
        if (!entry || !entry->isFile() || !entry->symLinkTarget().isEmpty()) {
            setError(error, i18n("The file changed while it was read: %1", item.archiveName));
            return false;
        }
        const QString path = stageDir + QLatin1Char('/') + item.archiveName;
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
            setError(error, i18n("Could not create %1.", QFileInfo(path).absolutePath()));
            return false;
        }
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || out.write(static_cast<const KArchiveFile *>(entry)->data()) != item.size || !out.flush()) {
            setError(error, i18n("Could not write %1.", path)); // a full disk shows at the end
            return false;
        }
        out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return true;
}

const char *importScript()
{
    return "pid=$1; exe=$2; stage=$3; shift 3\n"
           "while kill -0 \"$pid\" 2>/dev/null; do sleep 0.2; done\n"
           "put() {\n"
           "  new=$1; target=$(readlink -f -- \"$2\" 2>/dev/null)\n" // a link (kept with other dotfiles) stays one
           "  [ -n \"$target\" ] || target=$2\n"
           "  mkdir -p \"$(dirname \"$target\")\" || return 1\n"
           "  if [ -e \"$target\" ]; then\n"
           "    kept=$2.before-import; n=1\n"
           "    while [ -e \"$kept\" ]; do n=$((n + 1)); kept=$2.before-import-$n; done\n"
           "    cp -p \"$target\" \"$kept\" || { rm -f \"$kept\"; return 1; }\n"
           "  fi\n"
           "  cp \"$new\" \"$target.new\" && mv -f \"$target.new\" \"$target\" || { rm -f \"$target.new\"; return 1; }\n"
           "}\n"
           "result=applied; failed=\n"
           "while [ $# -ge 2 ]; do\n"
           "  put \"$stage/$1\" \"$2\" || { result=failed; failed=\"$failed$1\n\"; }\n"
           "  shift 2\n"
           "done\n"
           "printf %s \"$failed\" > \"$stage/$result\"\n"
           "exec \"$exe\" --new-window\n";
}

void putInPlace(const QString &stageDir, const QVector<QPair<QString, QString>> &files)
{
    const auto put = [](const QString &source, const QString &target) {
        QFile in(source);
        if (!in.open(QIODevice::ReadOnly) || !QDir().mkpath(QFileInfo(target).absolutePath()))
            return false;
        if (QFileInfo::exists(target)) {
            QString kept = target + QStringLiteral(".before-import");
            for (int n = 2; QFileInfo::exists(kept); ++n)
                kept = target + QStringLiteral(".before-import-%1").arg(n);
            if (!QFile::copy(target, kept)) {
                QFile::remove(kept);
                return false;
            }
        }
        QSaveFile out(target);
        const QByteArray data = in.readAll();
        return in.error() == QFileDevice::NoError && out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
    };
    QString failed;
    for (const auto &file : files) {
        if (!put(stageDir + QLatin1Char('/') + file.first, file.second))
            failed += file.first + QLatin1Char('\n');
    }
    QFile mark(stageDir + (failed.isEmpty() ? QStringLiteral("/applied") : QStringLiteral("/failed")));
    if (mark.open(QIODevice::WriteOnly))
        mark.write(failed.toUtf8());
}
} // namespace PaneroSettingsArchive
