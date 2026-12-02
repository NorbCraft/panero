/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerothumbnailcache.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

namespace PaneroThumbnailCache
{
namespace
{
QString folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/thumbnails/large");
}

/// The file's URI as the specification wants it: percent-encoded.
QString uri(const QString &path)
{
    return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}

QString fileFor(const QString &uriText)
{
    const QByteArray hash = QCryptographicHash::hash(uriText.toUtf8(), QCryptographicHash::Md5).toHex();
    return folder() + QLatin1Char('/') + QString::fromLatin1(hash) + QStringLiteral(".png");
}
}

QString cacheFile(const QString &path)
{
    return fileFor(uri(QFileInfo(path).absoluteFilePath()));
}

QImage load(const QString &path)
{
    const QFileInfo file(path);
    if (!file.isFile())
        return QImage();
    const QString address = uri(file.absoluteFilePath());
    // QImageReader::text() cannot look up keys with a colon; the decoded
    // image (at most 256 px) has the texts.
    QImageReader reader(fileFor(address), "png");
    const QImage image = reader.read();
    // Only a thumbnail of this file at its current modification time; the
    // size, when recorded, also catches a change within the same second.
    const QString size = image.text(QStringLiteral("Thumb::Size"));
    if (image.isNull() || image.text(QStringLiteral("Thumb::URI")) != address
        || image.text(QStringLiteral("Thumb::MTime")).toLongLong() != file.lastModified().toSecsSinceEpoch()
        || (!size.isEmpty() && size.toLongLong() != file.size()) || qMax(image.width(), image.height()) > Size)
        return QImage();
    return image;
}

bool store(const QString &path, const QImage &image)
{
    const QFileInfo file(path);
    const QString cache = folder();
    if (image.isNull() || !file.isFile() || file.absoluteFilePath().startsWith(QFileInfo(cache).absolutePath() + QLatin1Char('/'))
        || PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path))
        return false;
    if (!QDir().mkpath(cache))
        return false;
    QFile::setPermissions(QFileInfo(cache).absolutePath(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QFile::setPermissions(cache, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QImage thumbnail = qMax(image.width(), image.height()) > Size ? image.scaled(Size, Size, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    const QString address = uri(file.absoluteFilePath());
    thumbnail.setText(QStringLiteral("Thumb::URI"), address);
    thumbnail.setText(QStringLiteral("Thumb::MTime"), QString::number(file.lastModified().toSecsSinceEpoch()));
    thumbnail.setText(QStringLiteral("Thumb::Size"), QString::number(file.size()));
    thumbnail.setText(QStringLiteral("Software"), QStringLiteral("Panero"));
    // Written to a temporary file and renamed, as the specification asks.
    QSaveFile out(fileFor(address));
    if (!out.open(QIODevice::WriteOnly))
        return false;
    out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    QImageWriter writer(&out, "png");
    if (!writer.write(thumbnail))
        return false;
    return out.commit();
}
}
