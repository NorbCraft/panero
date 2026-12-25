/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotextwriter.h"

#include "../ToolKit/paneroaccess.h"

#include <KCompressionDevice>
#include <KLocalizedString>

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QTextCodec>

#include <cerrno>
#include <cstring>
#include <memory>

#ifdef Q_OS_WIN
#include "../windows/paneroadminfiles.h"

#include <QDir>
#include <QTemporaryDir>

#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
/// All of @p bytes, flushed out of the program; false: file.errorString() says why.
bool writeAll(QFileDevice &file, const QByteArray &bytes)
{
    qint64 done = 0;
    while (done < bytes.size()) {
        const qint64 part = file.write(bytes.constData() + done, bytes.size() - done);
        if (part <= 0)
            return false;
        done += part;
    }
    return file.flush();
}

/// A new file in its place would belong to somebody else, or leave its other names behind.
bool staysInPlace(const QString &path)
{
#ifdef Q_OS_WIN
    Q_UNUSED(path);
    return false;
#else
    struct stat file;
    if (::stat(QFile::encodeName(path).constData(), &file) != 0)
        return false;
    return file.st_uid != ::geteuid() || file.st_nlink > 1;
#endif
}

PaneroTextWriter::Written writeInPlace(const QByteArray &bytes, const PaneroSafeWriter::Original &original)
{
    using Written = PaneroTextWriter::Written;
    Written result;
    QFile file(original.path);
    if (!file.open(QIODevice::ReadWrite)) { // (does not cut it off)
        result.outcome = Written::Failed;
        result.error = file.errorString();
        return result;
    }
    const QByteArray before = file.readAll();
    if (before.size() != original.size) {
        result.outcome = Written::Changed;
        return result;
    }
#if defined(Q_OS_LINUX)
    // the room for it first: nothing is touched when the disk is full
    if (bytes.size() > before.size()) {
        const int error = ::posix_fallocate(file.handle(), 0, bytes.size());
        if (error == ENOSPC || error == EDQUOT || error == EFBIG) {
            file.resize(before.size());
            result.outcome = Written::Failed;
            result.error = QString::fromLocal8Bit(std::strerror(error));
            return result;
        }
    }
#endif
    if (file.seek(0) && writeAll(file, bytes) && file.resize(bytes.size()) && PaneroSafeWriter::syncFile(original.path)) {
        file.close();
        result.now = PaneroSafeWriter::snapshot(original.path);
        return result;
    }
    result.error = file.errorString();
    file.unsetError();
    const bool back = file.seek(0) && writeAll(file, before) && file.resize(before.size());
    result.outcome = back ? Written::Failed : Written::Damaged;
    return result;
}
}

bool PaneroTextWriter::canEncode(const QString &text, const QByteArray &encoding)
{
    const QTextCodec *codec = QTextCodec::codecForName(encoding);
    return !codec || codec->canEncode(text);
}

QByteArray PaneroTextWriter::encode(const QString &text, const Format &format, bool *ok)
{
    const QTextCodec *codec = QTextCodec::codecForName(format.encoding);
    *ok = codec;
    if (!codec)
        return QByteArray();
    const std::unique_ptr<QTextEncoder> encoder(codec->makeEncoder(format.byteOrderMark ? QTextCodec::DefaultConversion : QTextCodec::IgnoreHeader));
    QByteArray bytes;
    if (format.lineEnd == "\n") {
        bytes = encoder->fromUnicode(text);
    } else {
        QString ended = text;
        ended.replace(QLatin1Char('\n'), QString::fromLatin1(format.lineEnd));
        bytes = encoder->fromUnicode(ended);
    }
    const auto compression = KCompressionDevice::compressionTypeForMimeType(format.mimeType);
    if (compression == KCompressionDevice::None)
        return bytes;
    QBuffer buffer;
    KCompressionDevice device(&buffer, false, compression);
    *ok = device.open(QIODevice::WriteOnly) && device.write(bytes) == bytes.size();
    device.close();
    *ok = *ok && device.error() == QFileDevice::NoError;
    return buffer.data();
}

PaneroTextWriter::Written PaneroTextWriter::replace(const QByteArray &bytes, const PaneroSafeWriter::Original &original)
{
    Written result;
    if (PaneroSafeWriter::changed(original)) {
        result.outcome = Written::Changed;
        return result;
    }
    const QString folder = QFileInfo(original.path).absolutePath();
    if (staysInPlace(original.path) || !PaneroAccess::mayAdd(folder))
        return writeInPlace(bytes, original);
    const QSharedPointer<QTemporaryFile> staged = PaneroSafeWriter::stage(folder, QStringLiteral(".panero-text-"));
    if (!staged->open() || !writeAll(*staged, bytes)) {
        result.outcome = Written::Failed;
        result.error = staged->errorString();
        return result;
    }
    const PaneroSafeWriter::Commit done = PaneroSafeWriter::commit(*staged, original);
    switch (done.outcome) {
    case PaneroSafeWriter::Outcome::Done:
        result.now = PaneroSafeWriter::snapshot(original.path);
        break;
    case PaneroSafeWriter::Outcome::Changed:
        result.outcome = Written::Changed;
        break;
    case PaneroSafeWriter::Outcome::ReadOnly:
        result.outcome = Written::Failed;
        result.error = i18n("The file is read-only.");
        break;
    case PaneroSafeWriter::Outcome::NotReplaced: // (a folder in which only a file's owner may replace it)
        return writeInPlace(bytes, original);
    case PaneroSafeWriter::Outcome::NotWritten:
    case PaneroSafeWriter::Outcome::Exists:
        result.outcome = Written::Failed;
        result.error = i18n("The disk did not take the file.");
        break;
    }
    return result;
}

PaneroTextWriter::Written PaneroTextWriter::create(const QByteArray &bytes, const QString &path)
{
    Written result;
    const QSharedPointer<QTemporaryFile> staged = PaneroSafeWriter::stage(QFileInfo(path).absolutePath(), QStringLiteral(".panero-text-"));
    if (!staged->open() || !writeAll(*staged, bytes)) {
        result.outcome = Written::Failed;
        result.error = staged->errorString();
        return result;
    }
    const PaneroSafeWriter::Commit done = PaneroSafeWriter::create(*staged, path);
    if (done.outcome != PaneroSafeWriter::Outcome::Done) {
        result.outcome = Written::Failed;
        result.error = done.outcome == PaneroSafeWriter::Outcome::Exists ? i18n("There is a file “%1” already.", QFileInfo(path).fileName())
            : done.detail.isEmpty()                                      ? i18n("The disk did not take the file.")
                                                                         : done.detail;
        return result;
    }
    result.now = PaneroSafeWriter::snapshot(path);
    return result;
}

#ifdef Q_OS_WIN
PaneroTextWriter::Written PaneroTextWriter::writeAsAdministrator(const QByteArray &bytes, const PaneroSafeWriter::Original &original, const QString &path,
                                                                  quintptr window)
{
    Written result;
    if (path.isEmpty() && PaneroSafeWriter::changed(original)) {
        result.outcome = Written::Changed;
        return result;
    }
    const QFileInfo target(path.isEmpty() ? original.path : path);
    const bool isNew = !target.exists();
    // Windows copies this file over the one that is there; that one keeps its rights
    const QTemporaryDir folder;
    QFile file(folder.filePath(target.fileName()));
    if (!folder.isValid() || !file.open(QIODevice::WriteOnly) || !writeAll(file, bytes)) {
        result.outcome = Written::Failed;
        result.error = folder.isValid() ? file.errorString() : folder.errorString();
        return result;
    }
    file.close();
    const auto native = [](const QString &name) {
        return QDir::toNativeSeparators(name).toStdWString();
    };
    const DWORD marks = GetFileAttributesW(native(target.absoluteFilePath()).c_str());
    if (marks != INVALID_FILE_ATTRIBUTES)
        SetFileAttributesW(native(file.fileName()).c_str(), marks & (FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM));
    using PaneroAdminFiles::Step;
    const PaneroAdminFiles::Result done = PaneroAdminFiles::run({Step{Step::Copy, file.fileName(), target.absolutePath(), target.fileName()}}, true, window);
    // what the file has now counts, not what Windows says about the copy
    QFile now(target.absoluteFilePath());
    if (now.open(QIODevice::ReadOnly) && now.size() == bytes.size() && now.readAll() == bytes) {
        result.now = PaneroSafeWriter::snapshot(target.absoluteFilePath());
        return result;
    }
    now.close();
    const bool untouched = isNew ? !QFileInfo::exists(target.absoluteFilePath()) : !PaneroSafeWriter::changed(original);
    result.outcome = !untouched ? Written::Damaged : done.stopped ? Written::Stopped : Written::Failed;
    result.error = done.error.isEmpty() ? i18n("Windows did not write the file.") : done.error;
    return result;
}
#endif

bool PaneroTextWriter::isWide(const QByteArray &head)
{
    return head.startsWith("\xff\xfe") || head.startsWith("\xfe\xff") || head.startsWith(QByteArray("\0\0\xfe\xff", 4));
}

PaneroTextWriter::LineEnds PaneroTextWriter::lineEnds(const QByteArray &bytes)
{
    LineEnds ends;
    const auto *data = reinterpret_cast<const uchar *>(bytes.constData());
    const qint64 size = bytes.size();
    if (size >= 2 && ((data[0] == 0xff && data[1] == 0xfe) || (data[0] == 0xfe && data[1] == 0xff))) {
        if (size >= 4 && data[0] == 0xff && data[2] == 0 && data[3] == 0) // UTF-32
            return ends;
        const int low = data[0] == 0xff ? 0 : 1;
        const auto unit = [data, low](qint64 at) {
            return uint(data[at + low]) | uint(data[at + 1 - low]) << 8;
        };
        for (qint64 at = 2; at + 1 < size; at += 2) {
            const uint one = unit(at);
            if (one == '\n') {
                ends.lf = true;
            } else if (one == '\r') {
                if (at + 3 < size && unit(at + 2) == '\n') {
                    ends.crlf = true;
                    at += 2;
                } else {
                    ends.cr = true;
                }
            } else if (one == 0x2028) {
                ends.separator = true;
            }
        }
        return ends;
    }
    for (qint64 at = 0; at < size; ++at) {
        const uchar one = data[at];
        if (one == '\n') {
            ends.lf = true;
        } else if (one == '\r') {
            if (at + 1 < size && data[at + 1] == '\n') {
                ends.crlf = true;
                ++at;
            } else {
                ends.cr = true;
            }
        } else if (one == 0xe2 && at + 2 < size && data[at + 1] == 0x80 && data[at + 2] == 0xa8) {
            ends.separator = true;
        }
    }
    return ends;
}
