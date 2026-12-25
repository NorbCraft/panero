/*
    SPDX-FileCopyrightText: 2005 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2007-2008 Csaba Karai <cskarai@freemail.hu>
    SPDX-FileCopyrightText: 2008 Jonas Bähr <jonas.baehr@web.de>
    SPDX-FileCopyrightText: 2005-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef CHECKSUMDLG_H
#define CHECKSUMDLG_H

// QtCore
#include <QString>
#include <QStringList>
#include <QSharedPointer>
#include <QTemporaryFile>

#include "panerohash.h"

#include <functional>

#include <KCoreAddons/KProcess>

/**
 * Checksums (D-059 P5): one pop-up each, with the result in it.
 * - create(): the method as choices (the last one used first); it calculates at once,
 *   shows the checksums (Copy) and Save writes the checksum file next to the files.
 * - verify(): checks the files a checksum file lists and says which differ.
 * The work is done by the coreutils tools (md5sum, sha256sum, …) in a process, on Windows by
 * Panero itself; the folders are listed in a worker thread.
 */
namespace Checksum
{
void create(const QString &path, const QStringList &fileNames);
void verify(const QString &path, const QString &checksumFile);
/// what a checksum tool's "-c" output says: files checked and files that differ
void countCheck(const QStringList &output, int *checked, int *differ);
}

/**
 * One calculation or check: by the coreutils tool of the method, or, where it is not installed
 * (Windows), by Panero itself (PaneroHash) in a worker thread. Deleting it stops the work.
 */
class ChecksumRun : public QObject
{
    Q_OBJECT
public:
    ChecksumRun(QObject *parent, const QString &folder);
    ~ChecksumRun() override;
    void calculate(const QString &method, const QStringList &files);
    void check(const QString &method, const QString &checksumFile);
    const PaneroHash::Result &result() const { return m_result; }

signals:
    void resultReady();

private:
    void startTool(const QString &tool, const QStringList &arguments);
    void startOwn(const std::function<PaneroHash::Result(const QAtomicInt &)> &work);

    QString m_folder;
    PaneroHash::Result m_result;
    QSharedPointer<QAtomicInt> m_stop;
};

/** Runs a checksum tool; its output is read from temporary files when it ends. */
class ChecksumProcess : public KProcess
{
    Q_OBJECT
public:
    ChecksumProcess(QObject *parent, const QString &path);
    ~ChecksumProcess() override;
    QStringList stdOutput() const { return m_outputLines; }
    QStringList errOutput() const { return m_errorLines; }
    /// why it could not run ("" when it ran)
    QString failure() const { return m_failure; }

signals:
    void resultReady();

private slots:
    void slotError(QProcess::ProcessError error);
    void slotFinished(int, QProcess::ExitStatus exitStatus);

private:
    QStringList m_outputLines;
    QStringList m_errorLines;
    QString m_failure;
    QTemporaryFile m_tmpOutFile;
    QTemporaryFile m_tmpErrFile;
};

#endif // CHECKSUMDLG_H
