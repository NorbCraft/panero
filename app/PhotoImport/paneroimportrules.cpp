/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimportrules.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>

namespace
{
const QSet<QString> &photoSuffixes()
{
    static const QSet<QString> suffixes{QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("heic"), QStringLiteral("heif"),
                                        QStringLiteral("png"),  QStringLiteral("webp"), QStringLiteral("gif"),  QStringLiteral("avif"),
                                        QStringLiteral("dng"),  QStringLiteral("arw"),  QStringLiteral("cr2"),  QStringLiteral("cr3"),
                                        QStringLiteral("nef"),  QStringLiteral("nrw"),  QStringLiteral("orf"),  QStringLiteral("raf"),
                                        QStringLiteral("rw2"),  QStringLiteral("pef"),  QStringLiteral("srw"),  QStringLiteral("x3f"),
                                        QStringLiteral("tif"),  QStringLiteral("tiff")};
    return suffixes;
}

const QSet<QString> &videoSuffixes()
{
    static const QSet<QString> suffixes{QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("3gp"),
                                        QStringLiteral("avi"), QStringLiteral("mkv"), QStringLiteral("mts"), QStringLiteral("m2ts"),
                                        QStringLiteral("webm")};
    return suffixes;
}

bool writeRecord(const QString &file, const QSet<QString> &keys)
{
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QStringList sorted(keys.cbegin(), keys.cend());
    sorted.sort();
    const QByteArray text = sorted.join(QLatin1Char('\n')).toUtf8() + (sorted.isEmpty() ? QByteArray() : QByteArray("\n"));
    return out.write(text) == text.size() && out.commit();
}
}

PaneroImportRules::Kind PaneroImportRules::kindOf(const QString &name)
{
    const QString suffix = QFileInfo(name).suffix().toLower();
    // phones' hidden thumbnails and trashed items (".trashed-…") are not photos
    if (name.startsWith(QLatin1Char('.')))
        return Kind::None;
    if (photoSuffixes().contains(suffix))
        return Kind::Photo;
    if (videoSuffixes().contains(suffix))
        return Kind::Video;
    return Kind::None;
}

QUrl PaneroImportRules::deviceRoot(const QUrl &url, const QStringList &mounts)
{
    if (url.isLocalFile()) {
        const QString path = QDir::cleanPath(url.toLocalFile());
        // phones and cameras mounted by gvfs
        static const QRegularExpression gvfs(QStringLiteral("^(/run/user/\\d+/gvfs/(?:mtp|gphoto2|afc):host=[^/]+)"));
        const QRegularExpressionMatch match = gvfs.match(path);
        if (match.hasMatch())
            return QUrl::fromLocalFile(match.captured(1));
        // a card or a camera as a drive: its mount point
        QString best;
        for (const QString &mount : mounts) {
            const QString clean = QDir::cleanPath(mount);
            if ((path == clean || path.startsWith(clean + QLatin1Char('/'))) && clean.size() > best.size() && clean != QLatin1String("/"))
                best = clean;
        }
        return best.isEmpty() ? QUrl() : QUrl::fromLocalFile(best);
    }
    // KIO's phones and cameras: the device is the first part of the path
    const QString scheme = url.scheme();
    if (scheme != QLatin1String("mtp") && scheme != QLatin1String("afc") && scheme != QLatin1String("camera")
        && scheme != QLatin1String("gphoto2"))
        return QUrl();
    const QStringList parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return QUrl();
    QUrl root = url;
    root.setPath(QLatin1Char('/') + parts.first());
    root.setQuery(QString());
    root.setFragment(QString());
    return root;
}

QString PaneroImportRules::deviceName(const QUrl &root)
{
    if (root.isLocalFile()) {
        const QString folder = QFileInfo(QDir::cleanPath(root.toLocalFile())).fileName();
        const int host = folder.indexOf(QLatin1String(":host="));
        if (host < 0)
            return folder;
        // "vivo_V2515_10AD0B1C" → "vivo V2515": the last part is the serial number
        QStringList parts = folder.mid(host + 6).split(QLatin1Char('_'), Qt::SkipEmptyParts);
        static const QRegularExpression serial(QStringLiteral("^[0-9A-Fa-f]{6,}$|^[0-9A-Za-z]{12,}$"));
        if (parts.size() > 1 && serial.match(parts.last()).hasMatch())
            parts.removeLast();
        return parts.join(QLatin1Char(' '));
    }
    return root.path().section(QLatin1Char('/'), 1, 1);
}

QStringList PaneroImportRules::removableMounts(const QStringList &mountPoints)
{
    QStringList result;
    for (const QString &mount : mountPoints) {
        if (mount.startsWith(QLatin1String("/media/")) || mount.startsWith(QLatin1String("/run/media/")) || mount.startsWith(QLatin1String("/mnt/")))
            result.append(mount);
    }
    return result;
}

QString PaneroImportRules::monthFolder(const QDateTime &when)
{
    return when.isValid() ? when.toString(QStringLiteral("yyyy-MM")) : QString();
}

QString PaneroImportRules::freeName(const QString &name, const std::function<bool(const QString &)> &exists)
{
    if (!exists(name))
        return name;
    const QFileInfo file(name);
    const QString base = file.completeBaseName();
    const QString suffix = file.suffix().isEmpty() ? QString() : QLatin1Char('.') + file.suffix();
    for (int n = 2; n < 100000; ++n) {
        const QString candidate = QStringLiteral("%1 (%2)%3").arg(base).arg(n).arg(suffix);
        if (!exists(candidate))
            return candidate;
    }
    return QString();
}

QString PaneroImportRules::recordKey(const QString &name, qint64 size, const QDateTime &modified)
{
    return QStringLiteral("%1|%2|%3").arg(name).arg(size).arg(modified.isValid() ? modified.toSecsSinceEpoch() : 0);
}

QSet<QString> PaneroImportRules::readRecord(const QString &file)
{
    QSet<QString> keys;
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
        return keys;
    QTextStream stream(&in);
    stream.setCodec("UTF-8");
    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (!line.isEmpty())
            keys.insert(line);
    }
    return keys;
}

bool PaneroImportRules::addToRecord(const QString &file, const QStringList &keys)
{
    QSet<QString> all = readRecord(file);
    for (const QString &key : keys)
        all.insert(key);
    return writeRecord(file, all);
}

bool PaneroImportRules::removeFromRecord(const QString &file, const QStringList &keys)
{
    QSet<QString> all = readRecord(file);
    for (const QString &key : keys)
        all.remove(key);
    return writeRecord(file, all);
}

QString PaneroImportRules::recordFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/imported-photos.txt");
}
