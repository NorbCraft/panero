/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROOPJOURNAL_H
#define PANEROOPJOURNAL_H

#include <QDateTime>
#include <QFileInfo>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QUrl>

/// One operation that began and never ended: Panero was stopped while it ran, or another
/// Panero still runs it.
struct PaneroJournalEntry {
    QString id;
    QString type;      ///< "copy", "move", "delete", "pack", "unpack"; "rename": see restoreNames()
    QList<QUrl> sources;
    QUrl destination;  ///< the folder or the new name (copy, move, unpack); the archive (pack)
    QDateTime started;
    QString process;   ///< the Panero it belongs to (PaneroOperationJournal::processMark)
};

/**
 * The operations journal (D-057 C1, `dev/TOOLS-SPEC.md` §6): before a copy, move,
 * delete, pack or unpack starts, one line goes to
 * ~/.local/state/panero/operations.jsonl with its type, sources and destination; when
 * it ends, a second line. A beginning without an end marks an operation that was
 * interrupted (a crash, a power cut, a killed process).
 *
 * The lines are written and synced to disk (fsync) in one background thread, in
 * order: the GUI thread never waits for the disk. Only URLs are stored, without
 * passwords (D-016 R3).
 *
 * At start, interrupted() reads the journal and compact() rewrites it with only the
 * entries still to be resolved. partialFiles() finds what such an operation left
 * behind (KIO's ".part" files, local files a copy cut off, the work folders of
 * packing and extracting); removePartialFiles() removes exactly those, after it has
 * looked again.
 *
 * Several Paneros share the file: each operation carries the mark of its process, the
 * ones of a living process are not interrupted, and a lock file keeps two processes from
 * writing at once.
 */
class PaneroOperationJournal : public QObject
{
    Q_OBJECT
public:
    /// @p path: the journal file (tests); empty: ~/.local/state/panero/operations.jsonl
    explicit PaneroOperationJournal(const QString &path = QString(), QObject *parent = nullptr);
    ~PaneroOperationJournal() override;
    static PaneroOperationJournal *self();

    QString path() const { return m_path; }

    /// Records the start; returns the id for end().
    QString begin(const QString &type, const QList<QUrl> &sources, const QUrl &destination);
    /// Records the end (@p result: "done", "failed", "canceled", or "resolved" when
    /// the user has dealt with an interrupted one).
    void end(const QString &id, const QString &result);
    /// Waits until every line written so far is on disk (tests, quitting).
    void flush();

    /// The operations that began and never ended, oldest first. Reads the file.
    QList<PaneroJournalEntry> interrupted() const;
    /// Rewrites the journal with only the beginnings in @p keep (atomically).
    void compact(const QList<PaneroJournalEntry> &keep);
    /// This process as the journal names it ("PID-start time"); empty where it cannot be told.
    static QString processMark(qint64 pid);
    /// True when the Panero that began @p entry still runs (also when it is this one).
    static bool stillRuns(const PaneroJournalEntry &entry);

    /// At start: in the background, reads the journal, keeps only the operations that
    /// never ended, looks for their partial files, then emits interruptedFound() in
    /// the GUI thread (also when there are none).
    void checkAtStart();
    /// What checkAtStart() found and the user has not dealt with yet.
    QList<PaneroJournalEntry> pending() const { return m_pending; }
    QList<QStringList> pendingPartialFiles() const { return m_pendingPartial; }
    /// The user has dealt with an interrupted operation: it ends in the journal and
    /// leaves pending().
    void resolve(const QString &id);

    /// What @p entry left behind: ".part" files of the copied items (local folders
    /// only, at most @p limit entries looked at), files a copy cut off and the work
    /// folders of packing and extracting. Reads files: not in the GUI thread.
    static QStringList partialFiles(const PaneroJournalEntry &entry, int limit = 20000);
    /// Multi-Rename gives some files a hidden name on the way (a <-> b). A "rename" entry has
    /// three URLs in its sources for each of them: the old, the hidden and the new name. A
    /// file that is still hidden gets its old name back; when that is taken, the new one, or
    /// a free one. Returns the names given. checkAtStart() does it, without a question.
    static QStringList restoreNames(const PaneroJournalEntry &entry);
    /// True when @p copy is a file an operation begun at @p started was still writing
    /// (KIO writes a local copy under its final name): written since then, shorter than
    /// @p source and the same as its beginning. A file somebody has edited since is not.
    static bool isUnfinishedCopy(const QFileInfo &source, const QFileInfo &copy, const QDateTime &started);
    /// True when the one folder of @p entry was copied under a new name: the
    /// destination is the folder itself, not the place it went into.
    static bool isNewName(const PaneroJournalEntry &entry);
    /// Removes what partialFiles() found (@p paths), files to the Trash. Looks again
    /// first: what is no longer a partial file stays. False if a partial file stayed.
    static bool removePartialFiles(const PaneroJournalEntry &entry, const QStringList &paths);

Q_SIGNALS:
    void interruptedFound();
    /// pending() changed (found at start, or resolved).
    void pendingChanged();

private:
    void append(const QByteArray &line);
    void compactNow(const QList<PaneroJournalEntry> &keep);

    QString m_path;
    QThreadPool m_writer; ///< one thread: the lines stay in order
    QList<PaneroJournalEntry> m_pending;
    QList<QStringList> m_pendingPartial;
};

#endif // PANEROOPJOURNAL_H
