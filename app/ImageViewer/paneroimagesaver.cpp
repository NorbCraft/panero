/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagesaver.h"
#include "../panerowording.h"
#include "paneroimagedecoder.h"
#include "paneroimagemetadata.h"
#include "paneroimagerotate.h"
#include "panerosafewriter.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../ToolKit/paneroaccess.h"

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

QString copyName(const QString &desired, int sequence)
{
    if (sequence == 1)
        return desired;
    const QFileInfo file(desired);
    const QString name = file.completeBaseName() + QLatin1Char('-') + QString::number(sequence)
        + QLatin1Char('.') + file.suffix();
    return file.dir().filePath(name);
}

}

static bool moreThanEightBits(QImage::Format format)
{
    switch (format) {
    case QImage::Format_RGBX64:
    case QImage::Format_RGBA64:
    case QImage::Format_RGBA64_Premultiplied:
    case QImage::Format_BGR30:
    case QImage::Format_A2BGR30_Premultiplied:
    case QImage::Format_RGB30:
    case QImage::Format_A2RGB30_Premultiplied:
    case QImage::Format_Grayscale16:
        return true;
    default:
        return false;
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
    if (source.raw) {
        source.hasSidecar = PaneroImageMetadata::readRecipe(path + QStringLiteral(".xmp"), source.sidecar);
        source.sidecarText = PaneroImageMetadata::recipeText(path + QStringLiteral(".xmp"));
    }
    const QByteArray format = QImageReader::imageFormat(source.path);
    source.several = ((format == "tiff" || format == "tif") && QImageReader(source.path).imageCount() > 1)
        || (format == "png" && PaneroImageRotate::animatedPng(source.path));
    if (format == "jpeg" || format == "png" || format == "tiff" || format == "tif")
        source.replaceFormat = format;
    const QStorageInfo volume(source.path);
#ifdef Q_OS_WIN
    const bool trash = true; // (a drive without a Recycle Bin: the copy goes into the one of the profile)
#else
    const auto dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStorageInfo home(QDir::homePath());
    const auto dataRoot = QFileInfo(dataHome).exists() ? QStorageInfo(dataHome) : home;
    const bool trash = dataRoot.isValid() && volume.device() == dataRoot.device();
#endif
    source.canReplace = !source.raw && !source.heic && !source.replaceFormat.isEmpty() && !source.several && PaneroAccess::mayWrite(path) &&
        !slowPath(path) && !slowPath(source.path) && volume.isValid() &&
        !volume.isReadOnly() && trash && PaneroAccess::mayAdd(file.path());
    if (source.raw)
        source.replaceReason = i18n("RAW files are never changed.");
    else if (source.heic)
        source.replaceReason = i18n("HEIC photos cannot be replaced without losing their metadata.");
    else if (source.replaceFormat.isEmpty())
        source.replaceReason = i18n("%1 photos can only be saved as a copy.", file.suffix().toUpper());
    else if (source.several)
        source.replaceReason = i18n("Only the first page or picture of this file could be kept.");
    else if (slowPath(path) || slowPath(source.path))
        source.replaceReason = i18n("Photos in network and cloud folders can only be saved as a copy.");
    else if (!volume.isValid() || volume.isReadOnly() || !PaneroAccess::mayAdd(file.path()))
        source.replaceReason = i18n("The photo's folder is read-only.");
    else if (!PaneroAccess::mayWrite(path))
        source.replaceReason = i18n("The photo is read-only.");
    else if (!source.canReplace)
        source.replaceReason = PANERO_TEXT(i18n("The Trash is on another drive, so the original could not be kept there."), i18n("The Recycle Bin is on another drive, so the original could not be kept there."));
    const auto rotation = PaneroImageRotate::plan(source);
    source.rotateInPlace = rotation.inPlace;
    source.rotateReason = rotation.reason;
    return source;
}

bool PaneroImageSave::isRaw(const QString &path)
{
    return rawFormat(QFileInfo(path).suffix().toLower().toLatin1());
}

bool PaneroImageSave::changed(const Source &source)
{
    PaneroSafeWriter::Original original;
    original.path = source.path;
    original.size = source.size;
    original.modified = source.modified;
    return PaneroSafeWriter::changed(original);
}

PaneroImageSave::Result PaneroImageSave::save(const Source &source, const Options &options,
                                             const PaneroEditRecipe &recipe, bool allowSlowRead, const QSize &recipeSize)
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
        // an edit saved meanwhile (another window), or one this edit was never shown with, stays
        if (!recipeSize.isValid() && PaneroImageMetadata::recipeText(result.path) != source.sidecarText) {
            result.error = i18n("The saved edit of this photo was changed in another window or program, so it was not overwritten. "
                                "Leave Edit and open the photo again to see it.");
            return result;
        }
        auto fitted = recipe;
        if (recipeSize.isValid()) {
            // the RAW's size, from a small decode
            const auto probe = PaneroImageDecoder::decode(source.path, QSize(256, 256), allowSlowRead);
            if (probe.status != PaneroImageFrame::Status::Ready || probe.originalSize.isEmpty()) {
                result.error = probe.error.isEmpty() ? i18n("The original image could not be read.") : probe.error;
                return result;
            }
            fitted = PaneroImageOps::adapt(recipe, recipeSize, probe.originalSize);
        }
        result.error = PaneroImageMetadata::writeRecipe(result.path, fitted)
            ? QString() : i18n("The edit could not be saved in %1.", QFileInfo(result.path).fileName());
        result.sidecarText = PaneroImageMetadata::recipeText(result.path);
        return result;
    }

    auto frame = PaneroImageDecoder::decode(source.path, QSize(), allowSlowRead, 0, false, true);
    if (frame.status != PaneroImageFrame::Status::Ready) {
        result.error = frame.error.isEmpty() ? i18n("The original image could not be read.") : frame.error;
        return result;
    }
    auto exportRecipe = recipeSize.isValid() ? PaneroImageOps::adapt(recipe, recipeSize, frame.originalSize) : recipe;
    if (options.resize) {
        // the Resize width at the crop's ratio, as Edit's Resize
        const QSize natural = PaneroImageOps::outputSize(frame.image.size(), exportRecipe);
        const QSize wanted = options.resize(natural);
        if (wanted.isValid() && wanted.width() < natural.width())
            exportRecipe.resizeWidth = wanted.width();
    }
    const auto profile = frame.image.colorSpace();
    if (profile.isValid())
        frame.image.convertToColorSpace(QColorSpace::SRgb);
    // 16 bits only when the photo has them: else a PNG or TIFF gets many times larger (review 5-6)
    const bool deep = moreThanEightBits(frame.image.format());
    const bool grey = !deep && !profile.isValid() && (frame.image.format() == QImage::Format_Grayscale8 || frame.image.format() == QImage::Format_Indexed8)
        && frame.image.isGrayscale();
    // Photos above 64 megapixels are rendered in bands (D-042).
    auto edited = PaneroImageOps::render(frame.image, exportRecipe);
    frame.image = QImage();
    if (edited.isNull()) {
        result.error = i18n("The edited photo would be larger than 256 megapixels, or larger than its crop above 64 megapixels; "
                            "the editor cannot save it. Crop it or make it smaller with Resize.");
        return result;
    }
    if (profile.isValid())
        edited.convertToColorSpace(profile);

    const QString folder = QFileInfo(result.path).absolutePath();
    auto staged = stage(folder);
    if (!staged->open()) {
        result.error = staged->errorString();
        return result;
    }
    QImageWriter writer(staged.data(), options.format);
    if (options.format == "png" || options.format == "tiff" || options.format == "tif") {
        // (for Qt's PNG writer "quality 100" means "do not compress")
        if (!deep)
            edited = edited.convertToFormat(edited.hasAlphaChannel() ? QImage::Format_ARGB32 : grey && edited.isGrayscale() ? QImage::Format_Grayscale8
                                                                                                                            : QImage::Format_RGB32);
    } else {
        writer.setQuality(options.quality);
    }
    if (options.format == "jpeg")
        edited = edited.convertToFormat(QImage::Format_RGB32);
    if (!writer.write(edited) || !staged->flush()) {
        result.error = writer.errorString();
        return result;
    }
    const auto pixels = edited.size();
    edited = QImage();
    PaneroSafeWriter::release(*staged); // (Exiv2 replaces it with its own)

    if (options.keepMetadata && !PaneroImageMetadata::copyForEdit(source.path, staged->fileName(), pixels, options.removeLocation)) {
        result.error = i18n("The image metadata could not be kept. Choose a different format or clear Keep Metadata.");
        return result;
    }
    const auto readBack = [&]() { return QImageReader(staged->fileName()).read(); };
    auto verified = readBack();
    if (profile.isValid() && verified.colorSpace() != profile) {
        verified = QImage();
        if (!PaneroImageMetadata::writeProfile(staged->fileName(), profile.iccProfile())) {
            result.error = i18n("The embedded color profile could not be kept in this format.");
            return result;
        }
        verified = readBack();
    }
    if (verified.size() != pixels || (profile.isValid() && verified.colorSpace() != profile)) {
        result.error = i18n("The saved image failed its read-back check.");
        return result;
    }
    verified = QImage();
    if (options.keepFileDate && source.modified.isValid()) {
        // Before the rename, so the file never shows today's date (S2).
        QFile dated(staged->fileName());
        // Replacing keeps the date one second later, so thumbnail caches and
        // backup tools still see that the file changed (D-041).
        const QDateTime date = options.replace ? source.modified.addSecs(1) : source.modified;
        if (!dated.open(QIODevice::ReadWrite | QIODevice::ExistingOnly) || !dated.setFileTime(date, QFileDevice::FileModificationTime)) {
            result.error = i18n("The original file date could not be kept.");
            return result;
        }
    }

    if (options.replace) {
        // The original stays in place: it is copied to the Trash and then
        // replaced in one rename (finishReplace).
        if (!verifySource())
            return result;
        result.staged = staged;
        return result;
    }
    if (options.stageOnly) {
        result.staged = staged;
        return result;
    }

    for (int sequence = 1; sequence <= 1000; ++sequence) {
        const QString candidate = copyName(result.path, sequence);
        if (QFileInfo(candidate).exists() || QFileInfo(candidate).isSymLink())
            continue;
        const PaneroSafeWriter::Commit done = PaneroSafeWriter::create(*staged, candidate);
        if (done.outcome == PaneroSafeWriter::Outcome::Done) {
            result.path = candidate;
            return result;
        }
        if (done.outcome != PaneroSafeWriter::Outcome::Exists) {
            result.error = i18n("Could not save the copy in %1.", folder) + QLatin1Char('\n') + done.detail;
            return result;
        }
    }
    result.error = i18n("Could not save the copy in %1.", folder);
    return result;
}

PaneroImageSave::Result PaneroImageSave::finishReplace(Result result, const Source &source)
{
    result.error = commit(*result.staged, source, &result.sourceChanged);
    if (!result.error.isEmpty())
        result.error = PANERO_TEXT(i18n("The original photo is unchanged; a copy of it is in the Trash."), i18n("The original photo is unchanged; a copy of it is in the Recycle Bin.")) + QLatin1Char('\n') + result.error;
    result.staged.clear();
    return result;
}

QSharedPointer<QTemporaryFile> PaneroImageSave::stage(const QString &folder)
{
    return PaneroSafeWriter::stage(folder, QStringLiteral(".panero-image."));
}

bool PaneroImageSave::syncFile(const QString &path)
{
    return PaneroSafeWriter::syncFile(path);
}

QString PaneroImageSave::commit(QTemporaryFile &staged, const Source &source, bool *sourceChanged)
{
    PaneroSafeWriter::Original original;
    original.path = source.path;
    original.size = source.size;
    original.modified = source.modified;
    const PaneroSafeWriter::Commit done = PaneroSafeWriter::commit(staged, original);
    switch (done.outcome) {
    case PaneroSafeWriter::Outcome::Done:
        return QString();
    case PaneroSafeWriter::Outcome::Exists:
    case PaneroSafeWriter::Outcome::NotWritten:
        return i18n("The new file could not be written to the disk.");
    case PaneroSafeWriter::Outcome::Changed:
        if (sourceChanged)
            *sourceChanged = true;
        return i18n("The photo was changed by another program.");
    case PaneroSafeWriter::Outcome::ReadOnly:
        return i18n("The photo is read-only.");
    case PaneroSafeWriter::Outcome::NotReplaced:
        break;
    }
    return i18n("The photo could not be replaced: %1", done.detail);
}
