/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROUNDO_H
#define PANEROUNDO_H

#include "../ToolKit/panerorecyclebin.h"

#include <QList>
#include <QObject>
#include <QUrl>
#include <QVector>

#include <functional>

class KJob;

/**
 * Undo for file operations (Ctrl+Z, D-022). KIO's FileUndoManager records copy, move,
 * rename, new folder and move to Trash (KrJob, DefaultFileSystem) and undoes them;
 * Windows moves to the Recycle Bin outside KIO (PaneroRecycleJob), so those are kept
 * here and restored item by item. The order of both kinds is kept: every command
 * FileUndoManager records leaves a marker on this stack.
 */
class PaneroUndo : public QObject
{
    Q_OBJECT
public:
    static PaneroUndo *self();

    bool isUndoAvailable() const;
    /// "Und&o: Move" (FileUndoManager's wording), "Und&o: Move to Recycle Bin"
    QString undoText() const;

    /// Items Panero moved to the Windows Recycle Bin, as one undo step.
    void recordRecycled(const QList<PaneroRecycleBin::Item> &items);
    /// One of Panero's own changes as an undo step, for example a photo turned
    /// in the image viewer. @p text is the menu wording ("Und&o: Rotate"),
    /// @p undo starts reverting it. Returns the step's number for forget().
    int recordCommand(const QString &text, const std::function<void()> &undo);
    /// The step @p id was undone in another way (a button of its own).
    void forget(int id);
    /// The number of the step undo() takes next; 0: none.
    int nextStep() const;

    /// undo() gives the step to FileUndoManager now, which asks before it deletes something
    bool isAsking() const { return m_asking; }
    /// … and the step is a new folder, not a copy.
    bool undoesNewFolder() const { return m_stack.isEmpty() ? false : m_stack.last().newFolder; }

    /// Folders (outermost first) made for the copy or move @p job: undoing it removes them
    /// again when they are empty, and so does a job that did nothing. To be called before
    /// FileUndoManager records the job.
    void noteMadeFolders(KJob *job, const QList<QUrl> &folders);
    /// @p urls were moved to the Trash and are the newest step: emits trashed().
    void noteTrashed(const QList<QUrl> &urls);
    /// The command recorded as @p text ("Und&o: Multi-Rename") has done its work: emits stepUndone().
    void noteUndone(const QString &text);

public Q_SLOTS:
    void undo();

Q_SIGNALS:
    void undoAvailable(bool available);
    void undoTextChanged(const QString &text);
    /// Another step is the next one to undo (a new one, or one was undone).
    void nextStepChanged();
    /// These items went to the Trash; nextStep() brings them back.
    void trashed(const QList<QUrl> &urls);
    /// An undo finished (successfully or not): panels showing the folders may refresh.
    void undone();
    /// A step was undone without an error: @p restored came back from the Trash; for any other
    /// step it is empty, and @p step names it as the menu did ("Rename").
    void stepUndone(const QString &step, const QList<QUrl> &restored);

private:
    explicit PaneroUndo(QObject *parent = nullptr);
    void kioRecorded(bool newFolder);
    void update();
    void dropStaleMarkers();
    /// the newest entry is one of Panero's own (not FileUndoManager's)
    bool ownOnTop() const;

    struct Entry {
        int id = 0;
        bool kio = true;
        bool newFolder = false;
        QList<QUrl> madeFolders; ///< for a copy into a new folder: removed after it
        QList<PaneroRecycleBin::Item> items;
        QList<QUrl> trashed; ///< what a move to the Trash took
        QString text;
        std::function<void()> command;
    };
    /// the newest of Panero's own entries, if it is the next to undo
    const Entry *ownTop() const;
    int push(Entry entry);
    /// FileUndoManager works on a step now: nothing else is undone meanwhile
    bool isUndoing() const;
    static void removeIfEmpty(QList<QUrl> folders);
    QVector<Entry> m_stack;
    int m_lastId = 0;
    bool m_asking = false;
    int m_undoing = 0;         ///< the step given to FileUndoManager (it may ask first)
    QString m_undoingText;     ///< … its name in the menu
    bool m_failed = false;     ///< … and it stopped with an error
    QList<QUrl> m_madeFolders; ///< for the step that is recorded next
    bool m_lastAvailable = false;
    QString m_lastText;
};

#endif // PANEROUNDO_H
