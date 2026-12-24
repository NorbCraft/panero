/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFNEWFILES_H
#define PANEROPDFNEWFILES_H

#include "paneronewfiles.h"

#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

class PaneroToolHost;

/**
 * New PDFs written by qpdf (Extract…, Split…, Combine): each output is
 * written next to its target under a hidden name, opened again and its
 * pages counted, and only then put in place (PaneroNewFiles). Files of the
 * same names go to the Trash (the user agreed in the Save popup); on a slow
 * drive (phone, cloud) they stay and the new file gets a free name. All file
 * work runs on a worker, never in the GUI thread (D-018). Progress and
 * Stop go through Activity; the result is one "Created" entry and one
 * step of Panero's Undo, which moves the new files to the Trash and brings
 * back the ones they replaced.
 */
class PaneroPdfNewFiles : public QObject
{
    Q_OBJECT
public:
    struct Output {
        QStringList arguments; ///< qpdf's arguments; the last one is replaced by the file written
        int pages = 0; ///< the pages it must have
        QString target; ///< where it goes
    };

    /// @p name: the Activity entry ("Extracting 3 pages of Report.pdf").
    PaneroPdfNewFiles(const QList<Output> &outputs, bool keepExisting, PaneroToolHost *host, const QString &name, QObject *parent);
    ~PaneroPdfNewFiles() override;

    /// Starts; finished() follows (also when qpdf is missing).
    void start();

Q_SIGNALS:
    /// @p written: the new files, in order; @p error: empty when all went well (then
    /// nothing was left behind; when it failed, no file was put in place). Both are empty
    /// when the user stopped it.
    void finished(const QStringList &written, const QString &error);

private:
    void staged(const QStringList &files, const QString &error);
    void done(const QStringList &written, const QString &error);

    QList<Output> m_outputs;
    bool m_keepExisting;
    PaneroToolHost *m_host;
    QString m_name;
    QString m_key;
    PaneroNewFiles::Placed m_placed;
    std::shared_ptr<std::atomic<bool>> m_stop;
};

#endif // PANEROPDFNEWFILES_H
