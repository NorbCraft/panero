/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagerating.h"
#include "panerosafewriter.h"
#include "paneroimagemetadata.h"
#include "../ToolKit/paneroaccess.h"
#include "../ToolKit/paneroimagefile.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QTemporaryFile>

namespace PaneroImageRating
{
namespace
{
/// The photo small, as shown: equal before and after when only metadata changed.
QImage shownSmall(const QString &path)
{
    QImageReader reader(path);
    paneroPrepareReader(reader, path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid())
        reader.setScaledSize(size.scaled(256, 256, Qt::KeepAspectRatio));
    return reader.read().convertToFormat(QImage::Format_ARGB32);
}

bool copyInto(const QString &path, QFile &target)
{
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly))
        return false;
    QByteArray buffer;
    while (!(buffer = source.read(1 << 20)).isEmpty()) {
        if (target.write(buffer) != buffer.size())
            return false;
    }
    return source.error() == QFileDevice::NoError && target.flush();
}
}

QString starText(int stars)
{
    stars = qBound(0, stars, 5);
    if (stars == 0)
        return QString();
    return QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));
}

/// The photo itself behind a link: the link stays one (review 3-11). A rating in a file
/// beside it (RAW, HEIC …) belongs to the name that was opened.
static QString ratedFile(const QString &path)
{
    const QFileInfo file(path);
    if (!file.isSymLink() || PaneroImageMetadata::ratingInSidecar(path))
        return path;
    const QString real = file.canonicalFilePath();
    return real.isEmpty() ? path : real;
}

QString unavailableReason(const QString &opened)
{
    if (PaneroSlowPaths::isSlowPath(opened))
        return i18n("Ratings are set for photos in folders on this computer.");
    const QString path = ratedFile(opened);
    const QFileInfo file(path);
    if (PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path))
        return i18n("Ratings are set for photos in folders on this computer.");
    if (!PaneroAccess::mayAdd(file.absolutePath()))
        return i18n("The folder is read-only.");
    if (PaneroImageMetadata::ratingInSidecar(path)) {
        const QFileInfo sidecar(path + QStringLiteral(".xmp"));
        if (sidecar.exists() && !PaneroAccess::mayWrite(sidecar.filePath()))
            return i18n("%1 is read-only.", sidecar.fileName());
    } else if (!PaneroAccess::mayWrite(path)) {
        return i18n("The photo is read-only.");
    }
    return QString();
}

Result write(const PaneroImageSave::Source &opened, int stars)
{
    PaneroImageSave::Source source = opened;
    source.path = ratedFile(opened.path);
    PaneroImageMetadata::forget(opened.path);
    Result result;
    result.after = source;
    const QString reason = unavailableReason(source.path);
    if (!reason.isEmpty()) {
        result.error = reason;
        return result;
    }
    if (PaneroImageSave::changed(source)) {
        result.sourceChanged = true;
        result.error = i18n("The photo was changed by another program.");
        return result;
    }
    if (PaneroImageMetadata::ratingInSidecar(source.path)) {
        // the photo itself stays as it is
        if (!PaneroImageMetadata::writeSidecarRating(source.path + QStringLiteral(".xmp"), stars))
            result.error = i18n("The rating could not be written to %1.", QFileInfo(source.path + QStringLiteral(".xmp")).fileName());
        PaneroImageMetadata::forget(source.path);
        return result;
    }
    auto staged = PaneroImageSave::stage(QFileInfo(source.path).absolutePath());
    if (!staged->open() || !copyInto(source.path, *staged)) {
        result.error = i18n("The photo could not be copied to save its rating.");
        return result;
    }
    if (!PaneroImageMetadata::writeRating(PaneroSafeWriter::release(*staged), stars)) { // (Exiv2 replaces it)
        result.error = i18n("This photo cannot hold a rating.");
        return result;
    }
    // Read back: the rating is there and the picture is unchanged.
    const PaneroImageMetadata::Properties written = PaneroImageMetadata::read(staged->fileName());
    if (written.rating != qBound(0, stars, 5) || shownSmall(staged->fileName()) != shownSmall(source.path)) {
        PaneroImageMetadata::forget(staged->fileName());
        result.error = i18n("The photo with its rating failed its read-back check.");
        return result;
    }
    PaneroImageMetadata::forget(staged->fileName());
    // The file date stays, one second later (as for rotation, D-041).
    if (source.modified.isValid()) {
        QFile dated(staged->fileName());
        if (!dated.open(QIODevice::ReadWrite | QIODevice::ExistingOnly) || !dated.setFileTime(source.modified.addSecs(1), QFileDevice::FileModificationTime)) {
            result.error = i18n("The photo could not keep its file date.");
            return result;
        }
    }
    result.error = PaneroImageSave::commit(*staged, source, &result.sourceChanged);
    if (!result.error.isEmpty())
        return result;
    PaneroImageMetadata::forget(source.path);
    const QFileInfo now(source.path);
    result.after.size = now.size();
    result.after.modified = now.lastModified();
    return result;
}
}
