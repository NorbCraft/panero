/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSEARCH_H
#define PANEROSEARCH_H

#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

/**
 * The search of the search bar (FM-2, TOOLS-SPEC §5.2) without the window:
 * names (every word in the name, or a pattern with * and ?), the chips (the
 * kind of file, the date, the size) and the words inside documents. Runs in
 * the caller's thread (a worker) and hands the hits over as it finds them.
 *
 * Inside documents: a document matches when its name or its text holds every
 * word. The text is read here for text files (Markdown, CSV, source code …)
 * and through @c Query::documentText for PDF and office documents, those after
 * everything else. The desktop's index only names hits sooner (@c Query::indexed):
 * it leaves out numbers, parts of words, long texts and whole folders, so a file
 * it does not name is read here like any other.
 * Never followed: symbolic links to folders. @c Query::skip decides about
 * folders (Panero: cloud and network folders are never read, D-018).
 */
namespace PaneroSearch
{
enum Kind {
    AnyKind = 0,
    Photos = 1,
    Documents = 2,
    Music = 4,
    Videos = 8,
    Archives = 16,
};

struct Query {
    QString words; ///< "holiday 2025", "*.pdf"
    QStringList roots;
    bool subfolders = true;
    int kinds = AnyKind; ///< Kind flags; any of them matches
    QDateTime since;     ///< changed at or after; invalid: any time
    qint64 minSize = 0;  ///< bytes; 0: any size
    bool insideDocuments = false;
    bool hidden = false;
    /// True for a folder that must not be read (its files and subfolders).
    std::function<bool(const QString &folder)> skip;
    /// The text of a PDF or office document (Panero: PaneroFileFacts::documentText).
    std::function<QString(const QString &path)> documentText;
    /// Inside documents: the documents whose text holds the words, as the
    /// desktop's index knows them. They need not be read.
    QSet<QString> indexed;

    /// True when the query can run: words, or at least one chip.
    bool isEmpty() const;
};

struct Hit {
    QString path;
    qint64 size = 0;
    qint64 modified = 0; ///< seconds since the epoch
    bool isDir = false;
};

struct Progress {
    qint64 folders = 0;
    qint64 files = 0;
    qint64 found = 0;
};

struct Result {
    qint64 found = 0;
    qint64 files = 0;
    qint64 read = 0; ///< documents whose text was read
    QStringList unreadable;
    int skipped = 0; ///< folders not read (@c Query::skip)
    bool stopped = false;
};

/// Runs @p query. @p stop (may be null) is checked between files; @p found gets the
/// hits in small groups; @p progress (may be empty) is called now and then.
Result run(const Query &query, const std::atomic<bool> *stop, const std::function<void(const QList<Hit> &)> &found,
           const std::function<void(const Progress &)> &progress);

/// The words of @p text, lower case ("Holiday  2025" → holiday, 2025).
QStringList words(const QString &text);
/// True when @p name holds every one of @p words (lower case), or matches the
/// pattern when one has * or ?.
bool nameMatches(const QString &name, const QStringList &words);
/// The kind of a file by its extension (Kind flag), AnyKind when none.
int kindOf(const QString &name);
/// True for files whose text the search reads itself (text files) or asks for (documents).
bool hasText(const QString &name);
}

#endif // PANEROSEARCH_H
