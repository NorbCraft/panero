/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROUNSAVED_H
#define PANEROUNSAVED_H

#include "panerosafewriter.h"

#include <QJsonObject>
#include <QObject>
#include <QScopedPointer>
#include <QStringList>
#include <QTimer>

#include <functional>

class PaneroInhibit;
class QLockFile;

/**
 * The unsaved work on one open file (review 3-8): an edit in Photos, changed pages, a filled
 * form. A log-out, a restart, a crash or a power cut ends Panero without a question, so
 *
 * - the desktop is asked to name the unsaved work before it ends the session
 *   (PaneroInhibit), and Panero asks itself where the desktop lets it (askable());
 * - the work is kept in a small file in Panero's data folder (~/.local/share/panero/unsaved,
 *   readable by the user only) from a moment after each change until it is saved or given
 *   up. The tool offers it when the same file is opened again (find()).
 *
 * One object for each window or mode; what is kept ends with clear(), never with the object.
 */
class PaneroUnsaved : public QObject
{
    Q_OBJECT
public:
    /// @p tool: "photos", "pdf-pages"; part of the kept file's name.
    PaneroUnsaved(const QString &tool, QObject *parent);
    ~PaneroUnsaved() override;

    /// There is unsaved work on @p original; call it after every change. @p state gives what is
    /// to be kept (called on this thread); without it the tool keeps the work itself.
    void keep(const PaneroSafeWriter::Original &original, const std::function<QJsonObject()> &state = {});
    /// The work was saved, or the user gave it up.
    void clear();

    /// What was kept for @p original by a Panero that has ended, when the file is still as it
    /// was then; empty otherwise.
    static QJsonObject find(const QString &tool, const PaneroSafeWriter::Original &original);
    /// The names of the files with unsaved work in this process, whichever tool has them.
    static QStringList names();

private:
    static QString fileFor(const QString &tool, const QString &path);
    void write();

    const QString m_tool;
    PaneroSafeWriter::Original m_original;
    std::function<QJsonObject()> m_state;
    QTimer m_soon;
    QString m_file; ///< the kept file, while there is unsaved work
    QScopedPointer<QLockFile> m_lock; ///< held while this process has the work
    PaneroInhibit *m_logout;
};

#endif // PANEROUNSAVED_H
