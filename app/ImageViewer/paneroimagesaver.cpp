/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagesaver.h"
#include "paneroimagedecoder.h"
#include "paneroimagemetadata.h"
#include "paneroimagerotate.h"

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

#include <cerrno>
#include <cstring>
#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef Q_OS_LINUX
#include <sys/xattr.h>
#endif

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

bool syncFolder(const QString &folder)
{
#ifdef Q_OS_WIN
    Q_UNUSED(folder);
    return true; // NTFS orders the rename itself
#else
    const int fd = ::open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
#endif
}

/// Tags, ratings and comments (user.*) and the access ACL follow the photo.
void copyAttributes(const QString &from, const QString &to)
{
#ifdef Q_OS_LINUX
    const QByteArray source = QFile::encodeName(from);
    const QByteArray target = QFile::encodeName(to);
    ssize_t size = ::listxattr(source.constData(), nullptr, 0);
    if (size <= 0)
        return;
    QByteArray names(int(size), '\0');
    size = ::listxattr(source.constData(), names.data(), size_t(names.size()));
    if (size <= 0)
        return;
    for (const QByteArray &name : names.left(int(size)).split('\0')) {
        if (!name.startsWith("user.") && name != "system.posix_acl_access")
            continue;
        const ssize_t length = ::getxattr(source.constData(), name.constData(), nullptr, 0);
        if (length < 0)
            continue;
        QByteArray value(int(length), '\0');
        const ssize_t read = ::getxattr(source.constData(), name.constData(), value.data(), size_t(value.size()));
        if (read >= 0)
            ::setxattr(target.constData(), name.constData(), value.constData(), size_t(read), 0);
    }
#else
    Q_UNUSED(from);
    Q_UNUSED(to);
#endif
}

/// Renames @p staged over @p target in one step (no moment without @p target).
bool replaceFile(const QString &staged, const QString &target, QString *error)
{
#ifdef Q_OS_WIN
    if (MoveFileExW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(staged).utf16()),
                    reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(target).utf16()),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    *error = QStringLiteral("error %1").arg(GetLastError());
    return false;
#else
    if (::rename(QFile::encodeName(staged).constData(), QFile::encodeName(target).constData()) == 0)
        return true;
    *error = QString::fromLocal8Bit(std::strerror(errno));
    return false;
#endif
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
    if (source.raw)
        source.replaceReason = i18n("RAW files are never changed.");
    else if (source.heic)
        source.replaceReason = i18n("HEIC photos cannot be replaced without losing their metadata.");
    else if (source.replaceFormat.isEmpty())
        source.replaceReason = i18n("%1 photos can only be saved as a copy.", file.suffix().toUpper());
    else if (slowPath(path) || slowPath(source.path))
        source.replaceReason = i18n("Photos in network and cloud folders can only be saved as a copy.");
    else if (!volume.isValid() || volume.isReadOnly() || !QFileInfo(file.path()).isWritable())
        source.replaceReason = i18n("The photo's folder is read-only.");
    else if (!source.canReplace)
        source.replaceReason = i18n("The Trash is on another drive, so the original could not be kept there.");
#else
    source.replaceReason = i18n("Replace Original is not available on Windows yet.");
#endif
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
    const auto &exportRecipe = recipe;
    const auto profile = frame.image.colorSpace();
    if (profile.isValid())
        frame.image.convertToColorSpace(QColorSpace::SRgb);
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

    if (options.keepMetadata && !PaneroImageMetadata::copyForEdit(source.path, staged->fileName(), pixels, options.removeLocation)) {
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
    if (options.keepFileDate && source.modified.isValid()) {
        // Before the rename, so the file never shows today's date (S2).
        QFile dated(staged->fileName());
        // Replacing keeps the date one second later, so thumbnail caches and
        // backup tools still see that the file changed (D-041).
        const QDateTime date = options.replace ? source.modified.addSecs(1) : source.modified;
        if (!dated.open(QIODevice::ReadOnly) || !dated.setFileTime(date, QFileDevice::FileModificationTime)) {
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

    if (!syncFile(staged->fileName())) {
        result.error = i18n("The photo could not be written to the disk.");
        return result;
    }
    for (int sequence = 1; sequence <= 1000; ++sequence) {
        const QString candidate = copyName(result.path, sequence);
        if (QFileInfo(candidate).exists() || QFileInfo(candidate).isSymLink())
            continue;
        if (staged->rename(candidate)) {
            staged->setAutoRemove(false);
            syncFolder(folder);
            result.path = candidate;
            return result;
        }
        if (!QFileInfo(candidate).exists() && !QFileInfo(candidate).isSymLink())
            break;
    }
    result.error = i18n("Could not save the copy in %1.", folder);
    return result;
}

PaneroImageSave::Result PaneroImageSave::finishReplace(Result result, const Source &source)
{
    result.error = commit(*result.staged, source, &result.sourceChanged);
    if (!result.error.isEmpty())
        result.error = i18n("The original photo is unchanged; a copy of it is in the Trash.") + QLatin1Char('\n') + result.error;
    result.staged.clear();
    return result;
}

QSharedPointer<QTemporaryFile> PaneroImageSave::stage(const QString &folder)
{
    return QSharedPointer<QTemporaryFile>::create(QDir(folder).filePath(QStringLiteral(".panero-image.XXXXXX")));
}

bool PaneroImageSave::syncFile(const QString &path)
{
#ifdef Q_OS_WIN
    QFile file(path);
    return file.open(QIODevice::ReadWrite) && _commit(file.handle()) == 0;
#else
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
#endif
}

QString PaneroImageSave::commit(QTemporaryFile &staged, const Source &source, bool *sourceChanged)
{
    const QString name = staged.fileName();
    staged.close();
    if (!syncFile(name))
        return i18n("The new file could not be written to the disk.");
    if (changed(source)) {
        if (sourceChanged)
            *sourceChanged = true;
        return i18n("The photo was changed by another program.");
    }
    QFile::setPermissions(name, QFile::permissions(source.path));
    copyAttributes(source.path, name);
    QString error;
    if (!replaceFile(name, source.path, &error))
        return i18n("The photo could not be replaced: %1", error);
    staged.setAutoRemove(false);
    syncFolder(QFileInfo(source.path).absolutePath());
    return QString();
}
