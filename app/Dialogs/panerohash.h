/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROHASH_H
#define PANEROHASH_H

#include <QAtomicInt>
#include <QString>
#include <QStringList>

/**
 * Checksums without the programs of Linux (md5sum, sha256sum …), for Windows. The answers are
 * those programs' own, line by line, so a checksum file made on one system can be checked on
 * the other. Thread-safe, for a worker: a @p stop other than 0 ends it early.
 */
namespace PaneroHash
{
struct Result {
    QStringList lines;  ///< "hash  name", or for check() "name: OK", "name: FAILED"
    QStringList errors; ///< what could not be read, for the user
    bool good = false;  ///< every file was read, and for check() is as recorded
};

/// The methods: "md5", "sha1", "sha224", "sha256", "sha384", "sha512".
bool knows(const QString &method);
/// The checksum of a file as hexadecimal digits; empty with @p error when it cannot be read.
QString ofFile(const QString &path, const QString &method, const QAtomicInt &stop, QString *error);
/// The checksums of @p files, named as seen from @p folder.
Result calculate(const QString &folder, const QString &method, const QStringList &files, const QAtomicInt &stop);
/// Checks the files that @p checksumFile (in @p folder) lists.
Result check(const QString &folder, const QString &method, const QString &checksumFile, const QAtomicInt &stop);
}

#endif // PANEROHASH_H
