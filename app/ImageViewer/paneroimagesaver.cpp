/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagesaver.h"
#include "paneroimagedecoder.h"
#include "paneroimagemetadata.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>
#include <QColorSpace>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QUrl>

namespace
{
bool slowPath(const QString &path)
{
    return PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path);
}

bool rawFormat(const QByteArray &suffix)
{
    return QByteArray(" arw cr2 cr3 crw dcr dng kdc mef mos mrw nef nrw orf pef raf raw rw2 sr2 srf srw x3f ")
        .contains(" " + suffix + " ");
}

QSharedPointer<QTemporaryFile> temporary(const QString &folder)
{
    return QSharedPointer<QTemporaryFile>::create(QDir(folder).filePath(QStringLiteral(".panero-image.XXXXXX")));
}

QString copyName(const QString &desired, int sequence)
{
    if (sequence == 1)
        return desired;
    const QFileInfo file(desired);
    const QString name = file.completeBaseName() + QLatin1Char('-') + QString::number(sequence)
        + QLatin1Char('.') + file.suffix();
    return file.dir().filePath(name);
}

bool copyBytes(const QString &source, QIODevice &target)
{
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    while (!file.atEnd()) {
        const auto bytes = file.read(1024 * 1024);
        if (bytes.isEmpty() || target.write(bytes) != bytes.size())
            return false;
    }
    return true;
}
}

PaneroImageSave::Source PaneroImageSave::inspect(const QString &path, bool allowSlowRead)
{
    Source source;
    if (!allowSlowRead && slowPath(path))
        return source;
    const QFileInfo original(path);
    source.path = original.canonicalFilePath();
    if (source.path.isEmpty() || (!allowSlowRead && slowPath(source.path)))
        return Source();

    const QFileInfo file(source.path);
    source.size = file.size();
    source.modified = file.lastModified();
    const auto suffix = file.suffix().toLower().toLatin1();
    source.raw = isRaw(source.path);
    source.heic = suffix == "heic" || suffix == "heif";
    if (source.raw)
        source.hasSidecar = PaneroImageMetadata::readRecipe(path + QStringLiteral(".xmp"), source.sidecar);
    const QByteArray format = QImageReader::imageFormat(source.path);
    if (format == "jpeg" || format == "png" || format == "tiff" || format == "tif")
        source.replaceFormat = format;
#ifndef Q_OS_WIN
    const auto dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStorageInfo home(QDir::homePath());
    const auto dataRoot = QFileInfo(dataHome).exists() ? QStorageInfo(dataHome) : home;
    const QStorageInfo volume(source.path);
    source.canReplace = !source.raw && !source.heic && !source.replaceFormat.isEmpty() &&
        !slowPath(path) && !slowPath(source.path) && volume.isValid() && dataRoot.isValid() &&
        !volume.isReadOnly() && volume.device() == dataRoot.device() && QFileInfo(file.path()).isWritable();
#endif
    return source;
}

bool PaneroImageSave::isRaw(const QString &path)
{
    return rawFormat(QFileInfo(path).suffix().toLower().toLatin1());
}

bool PaneroImageSave::changed(const Source &source)
{
    const QFileInfo current(source.path);
    return !current.isFile() || current.size() != source.size || current.lastModified() != source.modified;
}

PaneroImageSave::Result PaneroImageSave::save(const Source &source, const Options &options,
                                             const PaneroEditRecipe &recipe, bool allowSlowRead)
{
    Result result;
    result.path = options.replace ? source.path : options.path;
    auto verifySource = [&]() {
        if (!options.replace || !changed(source))
            return true;
        result.sourceChanged = true;
        result.currentSource = inspect(source.path, allowSlowRead);
        return false;
    };
    if (!verifySource())
        return result;
    if (options.sidecar) {
        result.error = PaneroImageMetadata::writeRecipe(result.path, recipe)
            ? QString() : i18n("Could not save the RAW edit sidecar.");
        return result;
    }

    auto frame = PaneroImageDecoder::decode(source.path, QSize(), allowSlowRead, 0, false, true);
    if (frame.status != PaneroImageFrame::Status::Ready) {
        result.error = frame.error.isEmpty() ? i18n("The original image could not be read.") : frame.error;
        return result;
    }
    auto exportRecipe = recipe;
    if (!options.resize.isEmpty())
        exportRecipe.fixedPixels = options.resize;
    const auto profile = frame.image.colorSpace();
    if (profile.isValid())
        frame.image.convertToColorSpace(QColorSpace::SRgb);
    auto edited = PaneroImageOps::apply(frame.image, exportRecipe);
    frame.image = QImage();
    if (edited.isNull()) {
        result.error = i18n("The requested output size exceeds the editing limit.");
        return result;
    }
    if (profile.isValid())
        edited.convertToColorSpace(profile);

    const QString folder = QFileInfo(result.path).absolutePath();
    auto staged = temporary(folder);
    if (!staged->open()) {
        result.error = staged->errorString();
        return result;
    }
    QImageWriter writer(staged.data(), options.format);
    writer.setQuality(options.quality);
    if (options.format == "jpeg")
        edited = edited.convertToFormat(QImage::Format_RGB32);
    if (!writer.write(edited) || !staged->flush()) {
        result.error = writer.errorString();
        return result;
    }
    const auto pixels = edited.size();
    edited = QImage();
    staged->close();

    if (options.keepMetadata && !PaneroImageMetadata::copyForEdit(source.path, staged->fileName(), pixels)) {
        result.error = i18n("The image metadata could not be kept. Choose a different format or clear Keep Metadata.");
        return result;
    }
    const auto readBack = [&]() { return QImageReader(staged->fileName()).read(); };
    auto verified = readBack();
    if (profile.isValid() && verified.colorSpace() != profile) {
        verified = QImage();
        if (!PaneroImageMetadata::writeProfile(staged->fileName(), profile.iccProfile())) {
            result.error = i18n("The embedded colour profile could not be kept in this format.");
            return result;
        }
        verified = readBack();
    }
    if (verified.size() != pixels || (profile.isValid() && verified.colorSpace() != profile)) {
        result.error = i18n("The saved image failed its read-back check.");
        return result;
    }
    verified = QImage();

    if (options.replace) {
        // Keep a rollback copy in the same folder until the Trash job and
        // final rename both succeed. The original is still there at this point.
        auto rollback = temporary(folder);
        if (!rollback->open() || !copyBytes(source.path, *rollback) || !rollback->flush()) {
            result.error = i18n("Could not prepare to replace the original image.");
            return result;
        }
        rollback->setPermissions(QFile::permissions(source.path));
        staged->setPermissions(QFile::permissions(source.path));
        rollback->close();
        if (!verifySource())
            return result;
        result.staged = staged;
        result.rollback = rollback;
        return result;
    }

    for (int sequence = 1; sequence <= 1000; ++sequence) {
        const QString candidate = copyName(result.path, sequence);
        if (QFileInfo(candidate).exists() || QFileInfo(candidate).isSymLink())
            continue;
        if (staged->rename(candidate)) {
            staged->setAutoRemove(false);
            result.path = candidate;
            return result;
        }
        if (!QFileInfo(candidate).exists() && !QFileInfo(candidate).isSymLink())
            break;
    }
    result.error = i18n("Could not save the copy in %1.", folder);
    return result;
}

PaneroImageSave::Result PaneroImageSave::finishReplace(Result result, const QString &trashError)
{
    if (trashError.isEmpty() && result.staged->rename(result.path)) {
        result.staged->setAutoRemove(false);
        result.staged.clear();
        result.rollback.clear();
        return result;
    }
    result.error = trashError.isEmpty() ? i18n("The prepared edit could not replace the original image.") : trashError;
    const QFileInfo target(result.path);
    if (!target.exists() && !target.isSymLink() && result.rollback->rename(result.path)) {
        result.rollback->setAutoRemove(false);
    } else if (trashError.isEmpty() || (!target.exists() && !target.isSymLink())) {
        result.rollback->setAutoRemove(false);
        result.error += QLatin1Char('\n') + i18n("A recovery copy is available at %1.", result.rollback->fileName());
    }
    result.staged.clear();
    result.rollback.clear();
    return result;
}
