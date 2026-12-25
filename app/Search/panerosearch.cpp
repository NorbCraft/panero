/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosearch.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVector>

#include <algorithm>

namespace PaneroSearch
{
namespace
{
constexpr qint64 TextLimit = 32 * 1024 * 1024;      ///< text files read up to this
constexpr qint64 DocumentLimit = 200 * 1024 * 1024; ///< larger documents are not opened

QString suffixOf(const QString &name)
{
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? name.mid(dot + 1).toLower() : QString();
}

const QSet<QString> &photoSuffixes()
{
    static const QSet<QString> set = {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"), QStringLiteral("jfif"),
                                      QStringLiteral("dib"), QStringLiteral("png"), QStringLiteral("gif"),
                                      QStringLiteral("webp"), QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("avif"),
                                      QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("bmp"), QStringLiteral("jxl"),
                                      QStringLiteral("cr2"), QStringLiteral("cr3"), QStringLiteral("nef"), QStringLiteral("arw"),
                                      QStringLiteral("dng"), QStringLiteral("orf"), QStringLiteral("rw2"), QStringLiteral("raf"),
                                      QStringLiteral("svg")};
    return set;
}
const QSet<QString> &documentSuffixes()
{
    static const QSet<QString> set = {QStringLiteral("pdf"), QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("odt"),
                                      QStringLiteral("ott"), QStringLiteral("rtf"), QStringLiteral("txt"), QStringLiteral("md"),
                                      QStringLiteral("markdown"), QStringLiteral("xls"), QStringLiteral("xlsx"), QStringLiteral("ods"),
                                      QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("odp"), QStringLiteral("odg"),
                                      QStringLiteral("csv"), QStringLiteral("epub"), QStringLiteral("tex"), QStringLiteral("pages"),
                                      QStringLiteral("numbers"), QStringLiteral("key")};
    return set;
}
const QSet<QString> &musicSuffixes()
{
    static const QSet<QString> set = {QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"),
                                      QStringLiteral("opus"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("wav"),
                                      QStringLiteral("wma"), QStringLiteral("aif"), QStringLiteral("aiff"), QStringLiteral("ape"),
                                      QStringLiteral("mka")};
    return set;
}
const QSet<QString> &videoSuffixes()
{
    static const QSet<QString> set = {QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("avi"),
                                      QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("wmv"), QStringLiteral("mpg"),
                                      QStringLiteral("mpeg"), QStringLiteral("mts"), QStringLiteral("m2ts"), QStringLiteral("3gp"),
                                      QStringLiteral("flv"), QStringLiteral("ogv")};
    return set;
}
const QSet<QString> &archiveSuffixes()
{
    static const QSet<QString> set = {QStringLiteral("zip"), QStringLiteral("7z"), QStringLiteral("rar"), QStringLiteral("tar"),
                                      QStringLiteral("gz"), QStringLiteral("tgz"), QStringLiteral("bz2"), QStringLiteral("tbz2"),
                                      QStringLiteral("xz"), QStringLiteral("txz"), QStringLiteral("zst"), QStringLiteral("lz"),
                                      QStringLiteral("lzma"), QStringLiteral("iso"), QStringLiteral("cab"), QStringLiteral("deb"),
                                      QStringLiteral("rpm")};
    return set;
}
/// Read here: their bytes are the text.
const QSet<QString> &textSuffixes()
{
    static const QSet<QString> set = {
        QStringLiteral("txt"),  QStringLiteral("md"),   QStringLiteral("markdown"), QStringLiteral("csv"),  QStringLiteral("tsv"),
        QStringLiteral("log"),  QStringLiteral("json"), QStringLiteral("xml"),      QStringLiteral("html"), QStringLiteral("htm"),
        QStringLiteral("rst"),  QStringLiteral("tex"),  QStringLiteral("ini"),      QStringLiteral("conf"), QStringLiteral("cfg"),
        QStringLiteral("yaml"), QStringLiteral("yml"),  QStringLiteral("toml"),     QStringLiteral("org"),  QStringLiteral("srt"),
        QStringLiteral("vtt"),  QStringLiteral("c"),    QStringLiteral("cc"),       QStringLiteral("cpp"),  QStringLiteral("h"),
        QStringLiteral("hpp"),  QStringLiteral("py"),   QStringLiteral("js"),       QStringLiteral("ts"),   QStringLiteral("java"),
        QStringLiteral("kt"),   QStringLiteral("rs"),   QStringLiteral("go"),       QStringLiteral("rb"),   QStringLiteral("php"),
        QStringLiteral("sh"),   QStringLiteral("css"),  QStringLiteral("scss"),     QStringLiteral("sql")};
    return set;
}
/// Read through Query::documentText (the extractors).
const QSet<QString> &extractedSuffixes()
{
    static const QSet<QString> set = {QStringLiteral("pdf"),  QStringLiteral("odt"), QStringLiteral("ods"),  QStringLiteral("odp"),
                                      QStringLiteral("odg"),  QStringLiteral("ott"), QStringLiteral("docx"), QStringLiteral("xlsx"),
                                      QStringLiteral("pptx"), QStringLiteral("doc"), QStringLiteral("xls"),  QStringLiteral("ppt"),
                                      QStringLiteral("epub"), QStringLiteral("fb2")};
    return set;
}

/// The words compiled once: plain words and patterns.
struct Matcher {
    QStringList plain;
    QVector<QRegularExpression> patterns;

    explicit Matcher(const QStringList &words)
    {
        for (const QString &word : words) {
            if (word.contains(QLatin1Char('*')) || word.contains(QLatin1Char('?')))
                patterns << QRegularExpression(QRegularExpression::wildcardToRegularExpression(word), QRegularExpression::CaseInsensitiveOption);
            else
                plain << word;
        }
    }
    bool isEmpty() const
    {
        return plain.isEmpty() && patterns.isEmpty();
    }
    bool name(const QString &name) const
    {
        const QString lower = name.toLower();
        for (const QString &word : plain) {
            if (!lower.contains(word))
                return false;
        }
        for (const QRegularExpression &pattern : patterns) {
            if (!pattern.match(name).hasMatch())
                return false;
        }
        return true;
    }
    /// The text holds every plain word (patterns are for names only).
    bool text(const QString &text) const
    {
        if (plain.isEmpty())
            return false;
        for (const QString &word : plain) {
            if (!text.contains(word, Qt::CaseInsensitive))
                return false;
        }
        return true;
    }
};

QString readText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.read(TextLimit));
}

} // namespace

bool Query::isEmpty() const
{
    return PaneroSearch::words(words).isEmpty() && kinds == AnyKind && !since.isValid() && minSize <= 0;
}

QStringList words(const QString &text)
{
    return text.toLower().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
}

bool nameMatches(const QString &name, const QStringList &words)
{
    return Matcher(words).name(name);
}

int kindOf(const QString &name)
{
    const QString suffix = suffixOf(name);
    if (suffix.isEmpty())
        return AnyKind;
    if (photoSuffixes().contains(suffix))
        return Photos;
    if (documentSuffixes().contains(suffix))
        return Documents;
    if (musicSuffixes().contains(suffix))
        return Music;
    if (videoSuffixes().contains(suffix))
        return Videos;
    if (archiveSuffixes().contains(suffix))
        return Archives;
    return AnyKind;
}

bool hasText(const QString &name)
{
    const QString suffix = suffixOf(name);
    return textSuffixes().contains(suffix) || extractedSuffixes().contains(suffix);
}

Result run(const Query &query, const std::atomic<bool> *stop, const std::function<void(const QList<Hit> &)> &found,
           const std::function<void(const Progress &)> &progress)
{
    Result result;
    if (query.isEmpty())
        return result;
    const Matcher matcher(words(query.words));
    const bool chips = query.kinds != AnyKind || query.since.isValid() || query.minSize > 0;
    const qint64 since = query.since.isValid() ? query.since.toSecsSinceEpoch() : 0;
    const auto stopped = [stop]() { return stop && stop->load(); };

    Progress state;
    QList<Hit> batch;
    QElapsedTimer sinceSent;
    sinceSent.start();
    const auto send = [&](bool now) {
        if (batch.isEmpty() || (!now && batch.size() < 32 && sinceSent.elapsed() < 150))
            return;
        if (found)
            found(batch);
        batch.clear();
        sinceSent.restart();
    };
    const auto report = [&]() {
        if (progress)
            progress(state);
    };
    const auto hit = [&](const QFileInfo &info, bool isDir) {
        Hit h;
        h.path = info.absoluteFilePath();
        h.size = isDir ? 0 : info.size();
        h.modified = info.lastModified().toSecsSinceEpoch();
        h.isDir = isDir;
        batch << h;
        ++result.found;
        ++state.found;
    };

    QSet<QString> seen; // folders reached twice (a root inside another) are read once
    QVector<QString> pending;
    QVector<QFileInfo> documents;
    for (int i = query.roots.size() - 1; i >= 0; --i)
        pending << QDir::cleanPath(query.roots.at(i));
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (query.hidden)
        filters |= QDir::Hidden;

    while (!pending.isEmpty()) {
        if (stopped()) {
            result.stopped = true;
            break;
        }
        const QString folder = pending.takeLast();
        if (seen.contains(folder))
            continue;
        seen.insert(folder);
        if (!QFileInfo(folder).isReadable()) {
            result.unreadable << folder;
            continue;
        }
        ++state.folders;
        QStringList subfolders;
        QDirIterator it(folder, filters);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            const QString name = info.fileName();
            // (Windows does not hide these, the panels do)
            if (!query.hidden && name.startsWith(QLatin1Char('.')))
                continue;
            if (info.isDir()) {
                if (!chips && !matcher.isEmpty() && matcher.name(name))
                    hit(info, true);
                if (query.subfolders && !info.isSymLink()) {
                    const QString path = info.absoluteFilePath();
                    if (query.skip && query.skip(path))
                        ++result.skipped;
                    else
                        subfolders << path;
                }
                continue;
            }
            if (!info.isFile())
                continue;
            ++result.files;
            ++state.files;
            if (state.files % 256 == 0) {
                report();
                send(false);
                if (stopped())
                    break;
            }
            if (query.kinds != AnyKind && !(kindOf(name) & query.kinds))
                continue;
            if (query.minSize > 0 && info.size() < query.minSize)
                continue;
            if (since > 0 && info.lastModified().toSecsSinceEpoch() < since)
                continue;
            if (matcher.isEmpty() || matcher.name(name)) {
                hit(info, false);
                continue;
            }
            if (!query.insideDocuments || !hasText(name))
                continue;
            // inside documents: a hit of the index at once, else the text read now
            const QString path = info.absoluteFilePath();
            if (query.indexed.contains(path)) {
                hit(info, false);
            } else if (textSuffixes().contains(suffixOf(name))) {
                ++result.read;
                if (matcher.text(readText(path)))
                    hit(info, false);
            } else if (query.documentText && info.size() <= DocumentLimit) {
                documents << info; // (slow to read: after everything else)
            }
            if (stopped())
                break;
        }
        // depth first, in name order
        std::sort(subfolders.begin(), subfolders.end(), [](const QString &a, const QString &b) { return QString::localeAwareCompare(a, b) > 0; });
        for (const QString &sub : qAsConst(subfolders))
            pending << sub;
        report();
        send(false);
    }
    // The PDF and office documents the index did not name are read as well: it leaves out
    // numbers, parts of words, long texts, hidden files and more, and does not say so.
    for (const QFileInfo &info : qAsConst(documents)) {
        if (stopped())
            break;
        ++result.read;
        if (matcher.text(query.documentText(info.absoluteFilePath())))
            hit(info, false);
        send(false);
    }
    if (stopped())
        result.stopped = true;
    send(true);
    report();
    return result;
}
} // namespace PaneroSearch
