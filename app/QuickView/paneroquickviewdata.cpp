/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroquickviewdata.h"
#include "../ToolKit/paneroimagefile.h"

#include "../ToolKit/paneromarkdown.h"
#include "../ToolKit/paneroprogram.h"
#include "../compat/paneroqtcompat.h"
#include "../paneroenglish.h"

#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QMimeType>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtEndian>

#include <KArchive/K7Zip>
#include <KArchive/KArchiveDirectory>
#include <KArchive/KArchiveFile>
#include <KArchive/KCompressionDevice>
#include <KArchive/KZip>
#include <karchive_version.h>
#include <KCodecs/KEncodingProber>

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>

namespace PaneroQuickViewData
{
namespace
{
const QStringList &zipMimes()
{
    static const QStringList m{QStringLiteral("application/zip"), QStringLiteral("application/x-zip-compressed"),
                               QStringLiteral("application/java-archive"), QStringLiteral("application/vnd.android.package-archive"),
                               QStringLiteral("application/x-xpinstall")};
    return m;
}
const QStringList &tarMimes()
{
    static const QStringList m{QStringLiteral("application/x-tar"), QStringLiteral("application/x-compressed-tar"),
                               QStringLiteral("application/x-bzip-compressed-tar"), QStringLiteral("application/x-bzip2-compressed-tar"),
                               QStringLiteral("application/x-xz-compressed-tar"), QStringLiteral("application/x-lzma-compressed-tar"),
                               QStringLiteral("application/x-zstd-compressed-tar"), QStringLiteral("application/x-gtar")};
    return m;
}
const QStringList &rarMimes()
{
    static const QStringList m{QStringLiteral("application/vnd.rar"), QStringLiteral("application/x-rar"),
                               QStringLiteral("application/x-rar-compressed")};
    return m;
}
const QString sevenZipMime = QStringLiteral("application/x-7z-compressed");

bool hasNul(const QByteArray &data)
{
    return data.indexOf('\0') >= 0;
}

/// strict UTF-8 check; an incomplete sequence at the very end is allowed (cut-off read)
bool isValidUtf8(const QByteArray &data)
{
    const auto *p = reinterpret_cast<const unsigned char *>(data.constData());
    const int n = data.size();
    int i = 0;
    while (i < n) {
        const unsigned char c = p[i];
        int extra;
        if (c < 0x80) {
            ++i;
            continue;
        } else if (c >= 0xC2 && c <= 0xDF) {
            extra = 1;
        } else if (c >= 0xE0 && c <= 0xEF) {
            extra = 2;
        } else if (c >= 0xF0 && c <= 0xF4) {
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= n) {
            // the sequence runs past the end: fine when the data was cut there
            for (int k = i + 1; k < n; ++k)
                if ((p[k] & 0xC0) != 0x80)
                    return false;
            return true;
        }
        for (int k = 1; k <= extra; ++k)
            if ((p[i + k] & 0xC0) != 0x80)
                return false;
        i += extra + 1;
    }
    return true;
}

quint16 rd16(const uchar *p, bool le)
{
    return le ? qFromLittleEndian<quint16>(p) : qFromBigEndian<quint16>(p);
}
quint32 rd32(const uchar *p, bool le)
{
    return le ? qFromLittleEndian<quint32>(p) : qFromBigEndian<quint32>(p);
}

/// reads an ASCII tag from an IFD inside the TIFF block @p t (size @p n). The offsets and
/// counts come from the file: their sums are made in 64 bits, so a damaged one cannot wrap
/// round and pass the check.
QString ifdAscii(const uchar *t, int n, quint32 ifd, quint16 wanted, bool le, quint32 *exifPointer = nullptr)
{
    if (quint64(ifd) + 2 > quint64(n))
        return QString();
    const quint16 count = rd16(t + ifd, le);
    QString result;
    for (int e = 0; e < count; ++e) {
        const quint64 off = quint64(ifd) + 2 + 12 * e;
        if (off + 12 > quint64(n))
            break;
        const quint16 tag = rd16(t + off, le);
        const quint16 type = rd16(t + off + 2, le);
        const quint32 cnt = rd32(t + off + 4, le);
        if (exifPointer && tag == 0x8769)
            *exifPointer = rd32(t + off + 8, le);
        if (tag == wanted && type == 2 && cnt > 0) {
            const quint64 at = cnt <= 4 ? off + 8 : rd32(t + off + 8, le);
            if (at + cnt <= quint64(n))
                result = QString::fromLatin1(reinterpret_cast<const char *>(t + at), int(cnt)).trimmed();
            result.remove(QChar(0));
        }
    }
    return result;
}

QString normalizeExifDate(QString d)
{
    // "2024:05:01 12:34:56" -> "2024-05-01 12:34:56"
    if (d.size() >= 10 && d[4] == QLatin1Char(':') && d[7] == QLatin1Char(':')) {
        d[4] = QLatin1Char('-');
        d[7] = QLatin1Char('-');
    }
    if (d.startsWith(QLatin1String("0000")))
        return QString();
    return d;
}

QString findTool(const QStringList &names)
{
    for (const QString &n : names) {
        const QString p = PaneroProgram::find(n);
        if (!p.isEmpty())
            return p;
    }
#ifdef Q_OS_WIN
    for (const QString &dir : {QStringLiteral("C:/Program Files/7-Zip"), QStringLiteral("C:/Program Files (x86)/7-Zip")}) {
        const QString p = QStandardPaths::findExecutable(QStringLiteral("7z"), {dir});
        if (!p.isEmpty() && names.contains(QStringLiteral("7z")))
            return p;
    }
#endif
    return QString();
}

void addArchiveDir(const KArchiveDirectory *dir, const QString &prefix, ArchiveResult &r, int maxEntries)
{
    const QStringList names = dir->entries();
    for (const QString &name : names) {
        if (r.entries.size() >= maxEntries) {
            r.truncated = true;
            return;
        }
        const KArchiveEntry *e = dir->entry(name);
        if (!e)
            continue;
        ArchiveEntry a;
        a.path = prefix + name;
        a.date = e->date();
        if (e->isDirectory()) {
            a.isDir = true;
            ++r.folders;
            r.entries.append(a);
            addArchiveDir(static_cast<const KArchiveDirectory *>(e), a.path + QLatin1Char('/'), r, maxEntries);
        } else {
            a.size = static_cast<const KArchiveFile *>(e)->size();
            r.totalSize += a.size;
            ++r.files;
            r.entries.append(a);
        }
    }
}

bool runTool(const QString &program, const QStringList &args, QString *out, QString *error, const std::atomic<bool> *cancel)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.setProcessEnvironment(paneroEnglishEnvironment()); // its lists are read here
    p.start(program, args, QIODevice::ReadOnly);
    if (!p.waitForStarted(5000)) {
        *error = p.errorString();
        return false;
    }
    p.closeWriteChannel();
    QElapsedTimer clock;
    clock.start();
    while (!p.waitForFinished(100) && clock.elapsed() < 20000 && !(cancel && *cancel)) { }
    if (p.state() != QProcess::NotRunning) {
        p.kill();
        p.waitForFinished(2000);
        *error = QStringLiteral("timeout");
        return false;
    }
    *out = QString::fromLocal8Bit(p.readAllStandardOutput());
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        *error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        if (error->isEmpty())
            *error = QStringLiteral("exit code %1").arg(p.exitCode());
        return !out->isEmpty();
    }
    return true;
}
} // namespace

namespace
{
std::atomic<bool> s_pdfSupported{false};
}

bool pdfSupported()
{
    return s_pdfSupported;
}

void setPdfSupported(bool supported)
{
    s_pdfSupported = supported;
}

bool isArchiveMime(const QString &mimeName)
{
    if (zipMimes().contains(mimeName) || tarMimes().contains(mimeName) || rarMimes().contains(mimeName) || mimeName == sevenZipMime)
        return true;
    const QMimeType t = QMimeDatabase().mimeTypeForName(mimeName);
    return t.isValid() && (t.inherits(QStringLiteral("application/x-tar")));
}

bool isMarkdown(const QString &mimeName, const QString &fileName)
{
    if (mimeName == QLatin1String("text/markdown") || mimeName == QLatin1String("text/x-markdown"))
        return true;
    const QString lower = fileName.toLower();
    return lower.endsWith(QLatin1String(".md")) || lower.endsWith(QLatin1String(".markdown")) || lower.endsWith(QLatin1String(".mdown"))
        || lower.endsWith(QLatin1String(".mkd"));
}

QString markdownImagePath(const QString &baseDir, const QUrl &url)
{
    return PaneroMarkdown::localPath(baseDir, url);
}

QString mimeTypeOf(const QString &path)
{
    return QMimeDatabase().mimeTypeForFile(path).name();
}

Kind classify(const QString &mimeName, bool isDir, const QByteArray &head)
{
    if (isDir || mimeName == QLatin1String("inode/directory"))
        return Kind::Folder;
    const QMimeDatabase db;
    const QMimeType t = db.mimeTypeForName(mimeName);
    const bool looksText = !head.isEmpty() && !hasNul(head);

    if (mimeName.startsWith(QLatin1String("image/"))) {
        const QList<QByteArray> supported = QImageReader::supportedMimeTypes();
        if (supported.contains(mimeName.toLatin1()))
            return Kind::Image;
        if (t.isValid()) {
            for (const QString &alias : t.aliases())
                if (supported.contains(alias.toLatin1()))
                    return Kind::Image;
        }
        if (mimeName == QLatin1String("image/svg+xml") || mimeName == QLatin1String("image/svg+xml-compressed"))
            return looksText ? Kind::Text : Kind::Other;
        return Kind::Other;
    }
    if (mimeName == QLatin1String("application/pdf"))
        return pdfSupported() ? Kind::Pdf : Kind::Other;
    if (isArchiveMime(mimeName))
        return Kind::Archive;
    if (mimeName.startsWith(QLatin1String("audio/")) || mimeName.startsWith(QLatin1String("video/"))) {
        // ".ts" is TypeScript as often as an MPEG stream; media files have NUL bytes early
        if (looksText && QString::fromLatin1(head.left(64)).contains(QRegularExpression(QStringLiteral("^[\\x09\\x0a\\x0d\\x20-\\x7e]+$"))))
            return Kind::Text;
        return Kind::Media;
    }
    if (t.isValid() && (t.inherits(QStringLiteral("text/plain")) || mimeName.startsWith(QLatin1String("text/"))))
        return Kind::Text;
    static const QStringList textLike{QStringLiteral("application/json"), QStringLiteral("application/xml"),
                                      QStringLiteral("application/javascript"), QStringLiteral("application/x-shellscript"),
                                      QStringLiteral("application/x-yaml"), QStringLiteral("application/toml"),
                                      QStringLiteral("application/sql"), QStringLiteral("application/x-desktop"),
                                      QStringLiteral("application/x-subrip"), QStringLiteral("application/x-wine-extension-ini")};
    if (textLike.contains(mimeName))
        return Kind::Text;
    if (mimeName == QLatin1String("application/x-zerosize"))
        return Kind::Text;
    if (looksText)
        return Kind::Text;
    return Kind::Other;
}

// ----- text -----

QByteArray detectEncoding(const QByteArray &data)
{
    const auto *u = reinterpret_cast<const uchar *>(data.constData());
    const int n = data.size();
    if (n >= 3 && u[0] == 0xEF && u[1] == 0xBB && u[2] == 0xBF)
        return QByteArrayLiteral("UTF-8");
    if (n >= 4 && u[0] == 0xFF && u[1] == 0xFE && u[2] == 0 && u[3] == 0)
        return QByteArrayLiteral("UTF-32LE");
    if (n >= 4 && u[0] == 0 && u[1] == 0 && u[2] == 0xFE && u[3] == 0xFF)
        return QByteArrayLiteral("UTF-32BE");
    if (n >= 2 && u[0] == 0xFF && u[1] == 0xFE)
        return QByteArrayLiteral("UTF-16LE");
    if (n >= 2 && u[0] == 0xFE && u[1] == 0xFF)
        return QByteArrayLiteral("UTF-16BE");
    if (isValidUtf8(data))
        return QByteArrayLiteral("UTF-8");
    KEncodingProber prober(KEncodingProber::Universal);
    prober.feed(data.left(256 * 1024));
    const QByteArray guess = prober.encoding();
    if (!guess.isEmpty() && prober.confidence() >= 0.5f && PaneroQt::isKnownEncoding(guess)
        && guess.toUpper() != "UTF-8") // not valid UTF-8 (checked above)
        return PaneroQt::encodingName(guess);
    return QByteArrayLiteral("windows-1252");
}

QString decodeText(const QByteArray &data, QByteArray *encoding)
{
    const QByteArray enc = detectEncoding(data);
    if (encoding)
        *encoding = enc;
    return PaneroQt::decode(data, enc);
}

TextResult loadText(const QString &path, qint64 limit)
{
    TextResult r;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = f.errorString();
        return r;
    }
    r.fileSize = f.size();
    QByteArray data = f.read(limit);
    r.truncated = r.fileSize > data.size();
    if (r.truncated) {
        // end on a whole line: no half character at the cut
        const int nl = data.lastIndexOf('\n');
        if (nl > data.size() - 8192)
            data.truncate(nl + 1);
    }
    r.text = decodeText(data, &r.encoding);
    r.shown = breakLongLines(r.text, &r.breaks);
    return r;
}

QString breakLongLines(const QString &text, QVector<int> *breaks)
{
    breaks->clear();
    QString shown;
    int line = 0; // of what is shown
    int from = 0; // what is not in `shown` yet
    for (int start = 0; start < text.size();) {
        int end = text.indexOf(QLatin1Char('\n'), start);
        if (end < 0)
            end = text.size();
        while (end - start > LineLimit) {
            // after a space, a comma or a bracket close to the limit, never inside a character
            int cut = start + LineLimit;
            for (int i = cut; i > cut - 200; --i) {
                const QChar c = text.at(i - 1);
                if (c.isSpace() || c == QLatin1Char(',') || c == QLatin1Char(';') || c == QLatin1Char('>') || c == QLatin1Char('}')) {
                    cut = i;
                    break;
                }
            }
            if (text.at(cut).isLowSurrogate())
                --cut;
            shown += text.midRef(from, cut - from);
            shown += QLatin1Char('\n');
            breaks->append(++line);
            from = start = cut;
        }
        start = end + 1;
        ++line;
    }
    if (breaks->isEmpty())
        return text;
    return shown + text.midRef(from);
}

// ----- images -----

QString exifDate(const QByteArray &jpeg)
{
    const auto *d = reinterpret_cast<const uchar *>(jpeg.constData());
    const int n = jpeg.size();
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8)
        return QString();
    int pos = 2;
    while (pos + 4 <= n) {
        if (d[pos] != 0xFF)
            return QString();
        const uchar marker = d[pos + 1];
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) {
            pos += 2;
            continue;
        }
        if (marker == 0xDA || marker == 0xD9)
            return QString(); // image data: no more metadata
        const int len = (d[pos + 2] << 8) | d[pos + 3];
        if (len < 2)
            return QString();
        if (marker == 0xE1 && pos + 4 + 6 <= n && memcmp(d + pos + 4, "Exif\0\0", 6) == 0) {
            const int tiffStart = pos + 10;
            const int tiffLen = qMin(n, pos + 2 + len) - tiffStart;
            if (tiffLen < 8)
                return QString();
            const uchar *t = d + tiffStart;
            bool le;
            if (t[0] == 'I' && t[1] == 'I')
                le = true;
            else if (t[0] == 'M' && t[1] == 'M')
                le = false;
            else
                return QString();
            const quint32 ifd0 = rd32(t + 4, le);
            quint32 exifIfd = 0;
            const QString dateTime = ifdAscii(t, tiffLen, ifd0, 0x0132, le, &exifIfd);
            QString original;
            if (exifIfd)
                original = ifdAscii(t, tiffLen, exifIfd, 0x9003, le);
            return normalizeExifDate(original.isEmpty() ? dateTime : original);
        }
        pos += 2 + len;
    }
    return QString();
}

ImageResult loadImage(const QString &path, int maxSide)
{
    ImageResult r;
    QImageReader reader(path);
    paneroPrepareReader(reader, path);
    reader.setAutoTransform(true);
    r.format = reader.format();
    r.originalSize = reader.size();
    r.frameCount = reader.imageCount();
    const bool vector = r.format.startsWith("svg");
    const bool animated = reader.supportsAnimation() && r.frameCount != 1 && !vector;
    if (r.originalSize.isValid()) {
        QSize target = r.originalSize;
        if (vector)
            target.scale(QSize(2048, 2048), Qt::KeepAspectRatio); // vector: render sharp
        else if (qMax(target.width(), target.height()) > maxSide)
            target.scale(QSize(maxSide, maxSide), Qt::KeepAspectRatio);
        if (target != r.originalSize && !animated)
            reader.setScaledSize(target);
    }
    if (r.format == "jpeg" || r.format == "jpg") {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
            r.exifDate = exifDate(f.read(256 * 1024));
    } else {
        for (const char *key : {"DateTimeOriginal", "DateTime", "CreationDate"}) {
            const QString v = reader.text(QLatin1String(key));
            if (!v.isEmpty()) {
                r.exifDate = normalizeExifDate(v);
                break;
            }
        }
    }
    if (animated) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly) && f.size() < 96 * 1024 * 1024)
            r.animationData = f.readAll();
    }
    if (!reader.read(&r.image)) {
        r.error = reader.errorString();
        return r;
    }
    if (!r.originalSize.isValid())
        r.originalSize = r.image.size();
    if (!animated)
        r.frameCount = 1;
    return r;
}

// ----- folders -----

FolderStats folderStats(const QString &path, const std::atomic<bool> &cancel,
                        const std::function<void(const FolderStats &)> &progress, int largestCount)
{
    FolderStats s;
    QElapsedTimer clock;
    clock.start();
    qint64 lastReport = 0;
    const QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
    QVector<FolderEntry> top;

    auto sortTop = [&](QVector<FolderEntry> list) {
        std::sort(list.begin(), list.end(), [](const FolderEntry &a, const FolderEntry &b) {
            return a.size != b.size ? a.size > b.size : a.name < b.name;
        });
        if (list.size() > largestCount)
            list.resize(largestCount);
        return list;
    };
    auto report = [&]() {
        if (progress && clock.elapsed() - lastReport >= 250) {
            lastReport = clock.elapsed();
            FolderStats partial = s;
            partial.largest = sortTop(top);
            progress(partial);
        }
    };
    auto isLink = [](const QFileInfo &fi) {
#ifdef Q_OS_WIN
        return fi.isSymLink() || fi.isJunction();
#else
        return fi.isSymLink();
#endif
    };

    QDir root(path);
    if (!root.exists() || !root.isReadable()) {
        s.errors = 1;
        s.finished = true;
        return s;
    }
    QDirIterator topIt(path, filters);
    while (topIt.hasNext()) {
        if (cancel) {
            s.cancelled = true;
            return s;
        }
        topIt.next();
        const QFileInfo fi = topIt.fileInfo();
        FolderEntry entry;
        entry.name = fi.fileName();
        if (fi.isDir() && !isLink(fi)) {
            entry.isDir = true;
            ++s.folders;
            QStringList stack{fi.filePath()};
            while (!stack.isEmpty()) {
                if (cancel) {
                    s.cancelled = true;
                    return s;
                }
                const QString dir = stack.takeLast();
                QDirIterator it(dir, filters);
                if (!QFileInfo(dir).isReadable())
                    ++s.errors;
                while (it.hasNext()) {
                    it.next();
                    const QFileInfo sub = it.fileInfo();
                    if (sub.isDir() && !isLink(sub)) {
                        ++s.folders;
                        stack.append(sub.filePath());
                    } else {
                        ++s.files;
                        if (!isLink(sub)) {
                            entry.size += sub.size();
                            s.totalSize += sub.size();
                        }
                    }
                    if (cancel) {
                        s.cancelled = true;
                        return s;
                    }
                }
                report();
            }
        } else {
            ++s.files;
            if (!isLink(fi)) {
                entry.size = fi.size();
                s.totalSize += entry.size;
            }
        }
        top.append(entry);
        report();
    }
    s.largest = sortTop(top);
    s.finished = true;
    return s;
}

// ----- archives -----

QVector<ArchiveEntry> parse7zSlt(const QString &output)
{
    QVector<ArchiveEntry> result;
    const int start = output.indexOf(QLatin1String("\n----------"));
    const QString body = start >= 0 ? output.mid(start + 11) : output;
    const QStringList blocks = body.split(QRegularExpression(QStringLiteral("\\r?\\n\\s*\\r?\\n")), Qt::SkipEmptyParts);
    for (const QString &block : blocks) {
        ArchiveEntry e;
        bool hasPath = false, archiveHeader = false;
        for (const QString &rawLine : block.split(QLatin1Char('\n'))) {
            const QString line = rawLine.trimmed();
            const int eq = line.indexOf(QLatin1String(" = "));
            const QString key = eq > 0 ? line.left(eq) : line.endsWith(QLatin1String(" =")) ? line.left(line.size() - 2) : QString();
            const QString value = eq > 0 ? line.mid(eq + 3) : QString();
            if (key == QLatin1String("Path")) {
                e.path = QDir::fromNativeSeparators(value);
                hasPath = true;
            } else if (key == QLatin1String("Type")) {
                archiveHeader = true;
            } else if (key == QLatin1String("Size")) {
                e.size = value.toLongLong();
            } else if (key == QLatin1String("Modified")) {
                e.date = QDateTime::fromString(value.left(19), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            } else if (key == QLatin1String("Folder")) {
                e.isDir = e.isDir || value == QLatin1String("+");
            } else if (key == QLatin1String("Attributes")) {
                e.isDir = e.isDir || value.startsWith(QLatin1Char('D'));
            }
        }
        if (hasPath && !archiveHeader)
            result.append(e);
    }
    return result;
}

namespace
{
/// A tar archive's names, read from start to end: of a compressed one nothing is kept, of a
/// plain one the contents are skipped. (KTar unpacks the whole archive into the temporary
/// folder before it lists it.)
class TarNames
{
public:
    TarNames(QIODevice *device, bool canSkip, int maxEntries, const std::atomic<bool> *cancel, ArchiveResult *result)
        : m_device(device)
        , m_canSkip(canSkip)
        , m_maxEntries(maxEntries)
        , m_cancel(cancel)
        , m_result(result)
    {
        m_clock.start();
    }

    /// False when it is not a tar archive.
    bool read()
    {
        QString longName;
        qint64 paxSize = -1;
        bool any = false;
        while (true) {
            const QByteArray header = take(Block);
            if (header.size() < Block || header.count('\0') == Block)
                return any || (!header.isEmpty() && header.size() == Block) || stopped(); // the end, or cut off
            if (!isHeader(header))
                return any;
            any = true;
            qint64 size = number(header.mid(124, 12));
            const char type = header.at(156);
            if (type == 'L' || type == 'K' || type == 'x' || type == 'g') { // words about the next entry
                const QByteArray text = size >= 0 && size <= MaxWords ? take(padded(size)).left(int(size)) : QByteArray();
                if (text.isEmpty() && !skip(padded(size)))
                    return true;
                if (type == 'L')
                    longName = QString::fromLocal8Bit(text.constData()); // (up to its first zero)
                else if (type == 'x')
                    readPax(text, &longName, &paxSize);
                continue;
            }
            if (paxSize >= 0)
                size = paxSize;
            QString name = longName;
            if (name.isEmpty()) {
                name = QString::fromLocal8Bit(QByteArray(header.constData(), int(qstrnlen(header.constData(), 100))));
                const QByteArray prefix = header.mid(345, 155);
                if (header.mid(257, 6) == QByteArray("ustar\0", 6) && prefix.at(0))
                    name.prepend(QString::fromLocal8Bit(prefix.constData()) + QLatin1Char('/'));
            }
            longName.clear();
            paxSize = -1;
            const bool isDir = type == '5' || name.endsWith(QLatin1Char('/'));
            // links and devices have no content, whatever they say
            const bool isFile = type == '0' || type == '\0' || type == '7' || type == 'S';
            if (!add(name, isDir, isFile ? qMax<qint64>(0, size) : 0, QDateTime::fromSecsSinceEpoch(qMax<qint64>(0, number(header.mid(136, 12))))))
                return true;
            if ((isFile || (type != '1' && type != '2' && !isDir)) && !skip(padded(size)))
                return true;
        }
    }

private:
    static constexpr int Block = 512;
    static constexpr int MaxWords = 1024 * 1024;
    static constexpr int Piece = 256 * 1024;

    static qint64 padded(qint64 size) { return size <= 0 ? 0 : (size + Block - 1) / Block * Block; }
    static qint64 number(const QByteArray &field)
    {
        if (uchar(field.at(0)) & 0x80) { // GNU: too large for octal digits
            quint64 value = uchar(field.at(0)) & 0x3f;
            for (int i = 1; i < field.size(); ++i)
                value = (value << 8) | uchar(field.at(i));
            return value > quint64(std::numeric_limits<qint64>::max()) / 2 ? -1 : qint64(value);
        }
        return QByteArray(field.constData(), int(qstrnlen(field.constData(), uint(field.size())))).trimmed().toLongLong(nullptr, 8);
    }
    static bool isHeader(const QByteArray &header)
    {
        qint64 sum = 0;
        for (int i = 0; i < Block; ++i)
            sum += i >= 148 && i < 156 ? ' ' : uchar(header.at(i));
        return number(header.mid(148, 8)) == sum;
    }
    static void readPax(const QByteArray &text, QString *name, qint64 *size)
    {
        // "30 path=folder/file.txt\n" (the number is the length of the line)
        for (int at = 0; at < text.size();) {
            const int space = text.indexOf(' ', at);
            const int length = space < 0 ? 0 : text.mid(at, space - at).toInt();
            if (length <= space - at || at + length > text.size())
                return;
            const QByteArray line = text.mid(space + 1, at + length - space - 2);
            if (line.startsWith("path="))
                *name = QString::fromUtf8(line.mid(5));
            else if (line.startsWith("size="))
                *size = line.mid(5).toLongLong();
            at += length;
        }
    }

    bool stopped()
    {
        if (m_cancel && *m_cancel)
            return true;
        if (m_clock.elapsed() > ArchiveMs)
            m_result->truncated = true;
        return m_result->truncated;
    }
    QByteArray take(qint64 count)
    {
        QByteArray data;
        while (data.size() < count && !stopped()) {
            const QByteArray piece = m_device->read(qMin<qint64>(Piece, count - data.size()));
            if (piece.isEmpty())
                break;
            data += piece;
        }
        return data;
    }
    bool skip(qint64 count)
    {
        if (m_canSkip)
            return m_device->seek(m_device->pos() + count) && !m_device->atEnd();
        while (count > 0) {
            if (stopped())
                return false;
            const qint64 read = m_device->read(m_waste.data(), qMin<qint64>(m_waste.size(), count));
            if (read <= 0)
                return false;
            count -= read;
        }
        return true;
    }
    /// False when there are enough.
    bool add(QString name, bool isDir, qint64 size, const QDateTime &date)
    {
        while (name.startsWith(QLatin1String("./")))
            name.remove(0, 2);
        while (name.endsWith(QLatin1Char('/')))
            name.chop(1);
        if (name.isEmpty() || name == QLatin1String("."))
            return true;
        // folders that have no entry of their own are listed all the same
        for (int slash = name.indexOf(QLatin1Char('/'), 1); slash > 0; slash = name.indexOf(QLatin1Char('/'), slash + 1)) {
            if (!m_folders.contains(name.left(slash)) && !append(name.left(slash), true, 0, date))
                return false;
        }
        return (isDir && m_folders.contains(name)) || append(name, isDir, size, date);
    }
    bool append(const QString &path, bool isDir, qint64 size, const QDateTime &date)
    {
        if (m_result->entries.size() >= m_maxEntries) {
            m_result->truncated = true;
            return false;
        }
        ArchiveEntry entry;
        entry.path = path;
        entry.isDir = isDir;
        entry.size = size;
        entry.date = date;
        m_result->entries.append(entry);
        if (isDir) {
            m_folders.insert(path);
            ++m_result->folders;
        } else {
            ++m_result->files;
            m_result->totalSize += size;
        }
        return true;
    }

    QIODevice *m_device;
    const bool m_canSkip;
    const int m_maxEntries;
    const std::atomic<bool> *m_cancel;
    ArchiveResult *m_result;
    QElapsedTimer m_clock;
    QSet<QString> m_folders;
    QByteArray m_waste = QByteArray(Piece, Qt::Uninitialized);
};

bool listTar(const QString &path, const QString &mimeName, int maxEntries, const std::atomic<bool> *cancel, ArchiveResult *result)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result->error = file.errorString();
        return false;
    }
    result->tool = QStringLiteral("tar");
    if (mimeName == QLatin1String("application/x-tar") || mimeName == QLatin1String("application/x-gtar"))
        return TarNames(&file, true, maxEntries, cancel, result).read();
    // (the compression by its first bytes: the type "tar, compressed" covers several)
    KCompressionDevice::CompressionType type = KCompressionDevice::None;
    const QByteArray head = file.peek(6);
    if (head.startsWith("\x1f\x8b"))
        type = KCompressionDevice::GZip;
    else if (head.startsWith("BZh"))
        type = KCompressionDevice::BZip2;
    else if (head.startsWith("\xfd" "7zXZ") || head.startsWith(QByteArray("\x5d\x00\x00", 3)))
        type = KCompressionDevice::Xz;
    else if (head.startsWith("\x28\xb5\x2f\xfd"))
        type = KCompressionDevice::Zstd;
    if (type == KCompressionDevice::None)
        return TarNames(&file, true, maxEntries, cancel, result).read();
    KCompressionDevice unpacked(&file, false, type);
    if (!unpacked.open(QIODevice::ReadOnly)) {
        result->error = unpacked.errorString();
        return false;
    }
    return TarNames(&unpacked, false, maxEntries, cancel, result).read();
}
}

namespace
{
/// The names of a .7z are encrypted, too ("7z a -mhe"): the header at its end names 7-Zip's
/// AES-256 as its packing.
bool hidesNames(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray start = file.read(32);
    if (start.size() < 32 || !start.startsWith("7z\xbc\xaf\x27\x1c"))
        return false;
    const auto offset = qFromLittleEndian<quint64>(start.constData() + 12);
    if (offset > quint64(file.size()) || !file.seek(32 + qint64(offset)))
        return false;
    return file.read(4096).contains(QByteArray::fromHex("06f10701"));
}

/// What 7-Zip and unrar say of an archive whose names need a password.
bool saysLocked(const QString &message)
{
    return message.contains(QLatin1String("encrypted archive"), Qt::CaseInsensitive) || message.contains(QLatin1String("encrypted headers"), Qt::CaseInsensitive)
        || message.contains(QLatin1String("wrong password"), Qt::CaseInsensitive) || message.contains(QLatin1String("password is incorrect"), Qt::CaseInsensitive);
}
}

ArchiveResult listArchive(const QString &path, const QString &mimeName, int maxEntries, const std::atomic<bool> *cancel)
{
    ArchiveResult r;
    std::unique_ptr<KArchive> archive;
    if (zipMimes().contains(mimeName))
        archive.reset(new KZip(path));
    else if (mimeName == sevenZipMime)
        archive.reset(new K7Zip(path));
    else if (tarMimes().contains(mimeName) || QMimeDatabase().mimeTypeForName(mimeName).inherits(QStringLiteral("application/x-tar"))) {
        if (listTar(path, mimeName, maxEntries, cancel, &r))
            return r;
        if (r.error.isEmpty())
            r.error = QStringLiteral("not a tar archive");
        r.tool.clear();
    }

    if (archive) {
        if (archive->open(QIODevice::ReadOnly)) {
            r.tool = QStringLiteral("KArchive");
            addArchiveDir(archive->directory(), QString(), r, maxEntries);
            archive->close();
            return r;
        }
        r.error = archive->errorString();
        if (mimeName == sevenZipMime && hidesNames(path)) {
            r.error = QStringLiteral("locked");
            return r;
        }
    }

    // rar (and whatever KArchive could not open): the archive tools, when installed
    QString out, error;
    const QString sevenZip = findTool({QStringLiteral("7z"), QStringLiteral("7zz"), QStringLiteral("7za")});
    QVector<ArchiveEntry> listed;
    if (!sevenZip.isEmpty() && runTool(sevenZip, {QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("--"), path}, &out, &error, cancel)
        && !(listed = parse7zSlt(out)).isEmpty()) {
        r.entries = listed;
        r.tool = QStringLiteral("7z");
        r.error.clear();
    } else if (rarMimes().contains(mimeName)) {
        const QString unrar = findTool({QStringLiteral("unrar"), QStringLiteral("rar")});
        if (!unrar.isEmpty() && runTool(unrar, {QStringLiteral("lb"), QStringLiteral("--"), path}, &out, &error, cancel)) {
            for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                ArchiveEntry e;
                e.path = QDir::fromNativeSeparators(line.trimmed());
                r.entries.append(e);
            }
            r.tool = QStringLiteral("unrar");
            r.error.clear();
        } else if (r.error.isEmpty()) {
            r.error = error.isEmpty() ? QStringLiteral("no-tool") : error;
        }
    } else if (r.error.isEmpty()) {
        r.error = error.isEmpty() ? QStringLiteral("no-tool") : error;
    }
    if (r.entries.isEmpty() && (saysLocked(error) || saysLocked(out)))
        r.error = QStringLiteral("locked");
    if (r.entries.size() > maxEntries) {
        r.entries.resize(maxEntries);
        r.truncated = true;
    }
    for (const ArchiveEntry &e : qAsConst(r.entries)) {
        if (e.isDir) {
            ++r.folders;
        } else {
            ++r.files;
            r.totalSize += e.size;
        }
    }
    return r;
}

// ----- other -----

QString hexDump(const QByteArray &data, qint64 offset)
{
    QString out;
    out.reserve(data.size() * 5);
    static const char hex[] = "0123456789abcdef";
    for (int line = 0; line < data.size(); line += 16) {
        out += QStringLiteral("%1  ").arg(offset + line, 8, 16, QLatin1Char('0'));
        QString ascii;
        for (int i = 0; i < 16; ++i) {
            if (line + i < data.size()) {
                const uchar c = uchar(data[line + i]);
                out += QLatin1Char(hex[c >> 4]);
                out += QLatin1Char(hex[c & 15]);
                out += QLatin1Char(' ');
                ascii += (c >= 0x20 && c < 0x7f) ? QChar(QLatin1Char(char(c))) : QChar(QLatin1Char('.'));
            } else {
                out += QLatin1String("   ");
            }
            if (i == 7)
                out += QLatin1Char(' ');
        }
        out += QLatin1String(" |") + ascii + QLatin1String("|\n");
    }
    return out;
}

QByteArray readHead(const QString &path, qint64 limit, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return QByteArray();
    }
    return f.read(limit);
}
} // namespace PaneroQuickViewData
