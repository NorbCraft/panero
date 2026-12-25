/*
    SPDX-FileCopyrightText: 2001 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2001 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krarchandler.h"

// QtCore
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QSet>
#include <QThread>
// QtWidgets
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QHash>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QRegularExpression>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIO/Global>
#include <KIOCore/KProtocolManager>
#include <KCoreAddons/KShell>
#include <KWidgetsAddons/KMessageBox>
#include <utility>

#include "kr7zencryptionchecker.h"
#include "paneroarchivepasswords.h"
#include "../krglobal.h"
#include "../defaults.h"
#include "../krservices.h"
#include "../Dialogs/krpleasewait.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../ToolKit/panerosafewriter.h"
#include "../../plugins/krarc/krlinecountingprocess.h"

#ifndef Q_OS_WIN
#endif
#ifdef Q_OS_LINUX
#include <linux/fs.h>
#include <sys/ioctl.h>
#endif

static QStringList arcProtocols = QString("tar;bzip;bzip2;lzma;xz;gzip;krarc;zip").split(';');

/// A tar in a compressed file. 7z sees only the outer one: it runs twice.
static bool isCompressedTar(const QString &type)
{
    return type == QLatin1String("tgz") || type == QLatin1String("tbz") || type == QLatin1String("txz") || type == QLatin1String("tlz")
        || type == QLatin1String("tarz");
}

// Panero (Windows): there is no Info-ZIP, unrar, gzip, bzip2 or xz. The 7-Zip
// bundled in the Panero folder (KrArcBaseManager::findExecutable) does these
// types. The tar family too: Windows' own tar.exe leaves out a file that another
// program holds without a word, takes "@name" for an archive, and on Windows 10
// knows only gzip. Elsewhere nothing changes.
static bool by7z(const QString &type)
{
#ifdef Q_OS_WIN
    return type == QLatin1String("zip") || type == QLatin1String("rar") || type == QLatin1String("gzip")
        || type == QLatin1String("bzip2") || type == QLatin1String("lzma") || type == QLatin1String("xz")
        || type == QLatin1String("tar") || isCompressedTar(type);
#else
    Q_UNUSED(type)
    return false;
#endif
}

// A zip with a password goes through 7z where it is there: zip and unzip take a password
// only on their command line, which every user of the computer can read (D-016 R3). 7z
// takes only plain characters for a zip; the pop-up offers no others, and a zip made
// elsewhere with such a password still opens with unzip.
static bool by7z(const QString &type, const QString &password)
{
    return by7z(type) || (type == QLatin1String("zip") && !password.isNull() && KrArcHandler::plainPassword(password)
                          && (KrServices::cmdExist(QStringLiteral("7z")) || KrServices::cmdExist(QStringLiteral("7za"))));
}

/// The switch for the password of @p tool. 7z asks for it on its input: @p input.
static QStringList passwordSwitch(const QString &tool, const QString &password, bool packing, QByteArray *input)
{
    if (password.isNull())
        return {};
    if (tool == QLatin1String("7z")) {
        QStringList switches;
#ifdef Q_OS_WIN
        switches << QStringLiteral("-sccUTF-8"); // its input is in the code page of DOS otherwise
        *input = password.toUtf8() + '\n';
#else
        *input = password.toLocal8Bit() + '\n';
#endif
        if (!packing)
            return switches; // -p without a password would mean an empty one
        *input += *input; // some versions ask twice
        return switches << QStringLiteral("-p");
    }
    if (tool == QLatin1String("zip"))
        return {QStringLiteral("-P"), password};
    if (tool == QLatin1String("arj"))
        return {QStringLiteral("-g") + password};
    if (tool == QLatin1String("ace") || tool == QLatin1String("rar"))
        return {QStringLiteral("-p") + password};
    return {};
}

/// Starts @p proc and gives it its input; a tool that asks for more gets an end of file,
/// not a wait without end.
static bool startWithInput(KProcess &proc, const QByteArray &input)
{
    proc.start();
    if (!proc.waitForStarted())
        return false;
    if (!input.isEmpty())
        proc.write(input);
    proc.closeWriteChannel();
    return true;
}

/// A hidden folder beside the result, removed with everything in it.
class WorkFolder : public QTemporaryDir
{
public:
    explicit WorkFolder(const QString &path)
        : QTemporaryDir(path + QStringLiteral("-%1-XXXXXX").arg(QCoreApplication::applicationPid()))
    {
    }
#ifdef Q_OS_WIN
    ~WorkFolder()
    {
        // Windows removes nothing that is in use: the packer that just ended, or a virus scanner
        for (int i = 0; isValid() && !remove() && i < 30; ++i)
            QThread::msleep(50);
        setAutoRemove(false);
    }
#endif
};

/// The file in a gzip, bzip2, xz or lzma file: its name without the ending.
static QString nameInside(const QString &archive)
{
    const QString name = QFileInfo(archive).fileName();
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? name.left(dot) : i18nc("the file from a compressed file without an ending", "%1 (extracted)", name);
}

/// "name.zip" in the same folder, else "name (2).zip" …
static QString freeArchiveName(const QString &path)
{
    const QFileInfo info(path);
    QString base = info.fileName();
    const QString suffix = KrArcHandler::nameEnding(base);
    if (!suffix.isEmpty() && base.size() > suffix.size() + 1)
        base.chop(suffix.size() + 1);
    QString free = path;
    for (int n = 2; QFileInfo::exists(free); ++n)
        free = info.absolutePath() + QStringLiteral("/%1 (%2)%3").arg(base).arg(n).arg(suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix);
    return free;
}

bool KrArcObserver::moveIntoPlace(const QString &work, const QString &dest)
{
    const QFileInfoList items = QDir(work).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &item : items) {
        const QString place = dest + QLatin1Char('/') + item.fileName();
        const QFileInfo there(place);
        if (there.exists() || there.isSymLink()) {
            error(i18n("“%1” is already there.", item.fileName()));
            return false;
        }
        if (!QDir().rename(item.filePath(), place)) {
            error(i18n("“%1” could not be moved to its place.", item.fileName()));
            return false;
        }
    }
    return true;
}

QMap<QString, QString>* KrArcHandler::slaveMap = nullptr;

bool KrArcHandler::plainPassword(const QString &password)
{
    return std::all_of(password.cbegin(), password.cend(), [](QChar c) { return c.unicode() >= 0x20 && c.unicode() < 0x7f; });
}

KrArcHandler::KrArcHandler(QObject *parent) : QObject(parent)
{
    // Reminder: If a mime type is added/removed/modified in that
    // member function, it's important to research if the type has to
    // be added/removed/modified in the `krarc.protocol` file, or
    // in `KrArcBaseManager::getShortTypeFromMime(const QString &mime)`

    // These kinds of files are normally ones that, for example,
    // when the user double-clicks on one of them, Krusader is not
    // expected to browse (although e.g. when the user right-clicks on
    // one of them, Krusader has to show an option to browse it)

    // Hard-code these proven mimetypes openable by krarc protocol.
    // They cannot be listed in krarc.protocol itself
    // because it would baffle other file managers (like Dolphin).
    krarcArchiveMimetypes = { QStringLiteral("application/x-deb"),
                              QStringLiteral("application/x-debian-package"),
                              QStringLiteral("application/vnd.debian.binary-package"),
                              QStringLiteral("application/x-rpm"),
                              QStringLiteral("application/x-source-rpm"),
                              QStringLiteral("application/vnd.oasis.opendocument.chart"),
                              QStringLiteral("application/vnd.oasis.opendocument.database"),
                              QStringLiteral("application/vnd.oasis.opendocument.formula"),
                              QStringLiteral("application/vnd.oasis.opendocument.graphics"),
                              QStringLiteral("application/vnd.oasis.opendocument.presentation"),
                              QStringLiteral("application/vnd.oasis.opendocument.spreadsheet"),
                              QStringLiteral("application/vnd.oasis.opendocument.text"),
                              QStringLiteral("application/vnd.openxmlformats-officedocument.presentationml.presentation"),
                              QStringLiteral("application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"),
                              QStringLiteral("application/vnd.openxmlformats-officedocument.wordprocessingml.document"),
                              QStringLiteral("application/x-cbz"),
                              QStringLiteral("application/vnd.comicbook+zip"),
                              QStringLiteral("application/x-cbr"),
                              QStringLiteral("application/vnd.comicbook-rar"),
                              QStringLiteral("application/epub+zip"),
                              QStringLiteral("application/x-webarchive"),
                              QStringLiteral("application/x-plasma"),
                              QStringLiteral("application/vnd.rar"),
                              // The mime type for java archives changed over the years. For more information:
                              // https://stackoverflow.com/questions/44468917/whats-the-right-content-type-for-a-java-jar-file
                              QStringLiteral("application/x-java-archive"),
                              QStringLiteral("application/java-archive") };

    #ifdef KRARC_QUERY_ENABLED
    const auto mimetypes = KProtocolInfo::archiveMimetypes("krarc");
    for (const auto &mimetype : mimetypes)
        krarcArchiveMimetypes.insert(mimetype);
    #endif
}

QStringList KrArcHandler::supportedPackers()
{
    QStringList packers;

    // we will simply try to find the packers here..
    if (KrServices::cmdExist("tar")) packers.append("tar");
    if (KrServices::cmdExist("gzip")) packers.append("gzip");
    if (KrServices::cmdExist("bzip2")) packers.append("bzip2");
    if (KrServices::cmdExist("lzma")) packers.append("lzma");
    if (KrServices::cmdExist("xz")) packers.append("xz");
    if (KrServices::cmdExist("unzip")) packers.append("unzip");
    if (KrServices::cmdExist("zip")) packers.append("zip");
    if (KrServices::cmdExist("zip")) packers.append("cbz");
    if (KrServices::cmdExist("lha")) packers.append("lha");
    if (KrServices::cmdExist("cpio")) packers.append("cpio");
    if (KrServices::cmdExist("unrar")) packers.append("unrar");
    if (KrServices::cmdExist("rar")) packers.append("rar");
    if (KrServices::cmdExist("rar")) packers.append("cbr");
    if (KrServices::cmdExist("arj")) packers.append("arj");
    if (KrServices::cmdExist("unarj")) packers.append("unarj");
    if (KrServices::cmdExist("unace")) packers.append("unace");
    if (KrServices::cmdExist("dpkg")) packers.append("dpkg");
    if (KrServices::cmdExist("7z") || KrServices::cmdExist("7za")) packers.append("7z");
    if (KrServices::cmdExist("rpm") && KrServices::cmdExist("rpm2cpio")) packers.append("rpm");
#ifdef Q_OS_WIN
    if (packers.contains(QLatin1String("7z"))) { // the bundled 7-Zip (see by7z())
        packers.removeAll(QStringLiteral("tar"));
        packers << QStringLiteral("tar") << QStringLiteral("zip") << QStringLiteral("unzip") << QStringLiteral("cbz") << QStringLiteral("unrar")
                << QStringLiteral("gzip") << QStringLiteral("bzip2") << QStringLiteral("lzma") << QStringLiteral("xz");
        packers.removeDuplicates();
    }
#endif
    // qDebug() << "Supported Packers:";
    //QStringList::Iterator it;
    //for( it = packers.begin(); it != packers.end(); ++it )
    // qDebug() << *it;

    return packers;
}

QStringList KrArcHandler::configuredPackers()
{
    KConfigGroup group(krConfig, "Archives");
    if (!group.hasKey("Supported Packers"))
        group.writeEntry("Supported Packers", supportedPackers());
#ifdef Q_OS_WIN
    // Panero: what the bundled 7-Zip does, also after an upgrade
    // from a version without them (the list was stored on the first start)
    static const QStringList detected = supportedPackers();
    QStringList stored = group.readEntry("Supported Packers", QStringList());
    bool added = false;
    for (const QString &packer : detected) {
        if (!stored.contains(packer)) {
            stored << packer;
            added = true;
        }
    }
    if (added)
        group.writeEntry("Supported Packers", stored);
    return stored;
#endif
    return group.readEntry("Supported Packers", QStringList());
}

bool KrArcHandler::arcSupported(QString type)
{
    // lst will contain the supported unpacker list...
    const QStringList lst = configuredPackers();

    // Let's notice that in some cases the QString `type` that arrives here
    // represents a mimetype, and in some other cases it represents
    // a short identifier.
    // If `type` is not a short identifier then it's supposed that `type` is a mime type
    if (type.length() > maxLenType) {
        type = getShortTypeFromMime(type);
    }

    return (type == "zip" && lst.contains("unzip"))
           || (type == "tar" && lst.contains("tar"))
           || (type == "tbz" && lst.contains("tar"))
           || (type == "tgz" && lst.contains("tar"))
           || (type == "tlz" && lst.contains("tar"))
           || (type == "txz" && lst.contains("tar"))
           || (type == "tarz" && lst.contains("tar"))
           || (type == "gzip" && lst.contains("gzip"))
           || (type == "bzip2" && lst.contains("bzip2"))
           || (type == "lzma" && lst.contains("lzma"))
           || (type == "xz" && lst.contains("xz"))
           || (type == "lha" && lst.contains("lha"))
           || (type == "ace" && lst.contains("unace"))
           || (type == "rpm" && lst.contains("cpio"))
           || (type == "cpio" && lst.contains("cpio"))
           || (type == "rar" && (lst.contains("unrar") || lst.contains("rar")))
           || (type == "arj" && (lst.contains("unarj") || lst.contains("arj")))
           || (type == "deb" && (lst.contains("dpkg") && lst.contains("tar")))
           || (type == "7z" && lst.contains("7z"));
}

qulonglong KrArcHandler::arcFileCount(const QString& archive, const QString& type, const QString& password, KrArcObserver *observer)
{
    int divideWith = 1;

    // first check if supported
    if (!arcSupported(type))
        return 0;

    // bzip2, gzip, etc. archives contain only one file
    if (type == "bzip2" || type == "gzip" || type == "lzma" || type == "xz")
        return 1L;

    // set the right lister to do the job
    QStringList lister;
    const QString tool = by7z(type, password) ? QStringLiteral("7z") : type;

    if (tool == "7z" && type != "7z") lister << find7zExecutable() << "-ba" << "-y" << "l"; // -ba: one line per entry
    else if (type == "zip") lister << KrServices::fullPathName("unzip") << "-ZTs";
    else if (type == "tar") lister << KrServices::fullPathName("tar") << "-tvf";
    else if (type == "tgz") lister << KrServices::fullPathName("tar") << "-tvzf";
    else if (type == "tarz") lister << KrServices::fullPathName("tar") << "-tvzf";
    else if (type == "tbz") lister << KrServices::fullPathName("tar") << "-tjvf";
    else if (type == "tlz") lister << KrServices::fullPathName("tar") << "--lzma" << "-tvf";
    else if (type == "txz") lister << KrServices::fullPathName("tar") << "--xz" << "-tvf";
    else if (type == "lha") lister << KrServices::fullPathName("lha") << "l";
    else if (type == "rar") lister << KrServices::fullPathName(KrServices::cmdExist("rar") ? "rar" : "unrar") << "l" << "-v";
    else if (type == "ace") lister << KrServices::fullPathName("unace") << "l";
    else if (type == "arj") {
        if (KrServices::cmdExist("arj")) {
            lister << KrServices::fullPathName("arj") << "v" << "-y" << "-v";
            divideWith = 4;
        } else {
            lister << KrServices::fullPathName("unarj") << "l";
        }
    } else if (type == "rpm") lister << KrServices::fullPathName("rpm") << "--dump" << "-lpq";
    else if (type == "deb") lister << KrServices::fullPathName("dpkg") << "-c";
    else if (type == "7z")  lister << find7zExecutable() << "-y" << "l";
    else return 0L;

    QByteArray input;
    if (tool != "zip") // unzip lists without the password
        lister << passwordSwitch(tool, password, false, &input);

    // tell the user to wait
    observer->subJobStarted(i18n("Counting files in archive"), 0);

    // count the number of files in the archive
    qulonglong count = 1;
    KrLinecountingProcess list;
    list.disconnect(); // what it prints is read at the end
    list << lister << archive;
    if (type == "ace" && QFile("/dev/ptmx").exists())     // Don't remove, unace crashes if missing!!!
        list.setStandardInputFile("/dev/ptmx");
    list.setOutputChannelMode(KProcess::SeparateChannels); // without this output redirection has no effect
    // TODO make use of asynchronous process starting. waitForStarted(int msec = 30000) is blocking
    // it would be better to connect to started(), error() and finished()
    if (startWithInput(list, input)) while (list.state() == QProcess::Running) {
            observer->processEvents();
            if (observer->wasCancelled())
                list.kill();
        }
    ; // busy wait - need to find something better...

    observer->subJobStopped();

    if (list.exitStatus() != QProcess::NormalExit || !checkStatus(tool, list.exitCode())) {
        observer->detailedError(i18n("Failed to list the content of the archive (%1).", archive),
                                QString::fromLocal8Bit(list.readAllStandardError()));
        return 0;
    }

    count = list.readAllStandardOutput().count('\n');

    //make sure you call stopWait after this function return...
    //  observer->subJobStopped();

    return count / divideWith;
}

bool KrArcHandler::unpack(QString archive, const QString& type, const QString& password, const QString& dest, KrArcObserver *observer)
{
    KConfigGroup group(krConfig, "Archives");
    if (group.readEntry("Test Before Unpack", _TestBeforeUnpack)) {
        // test first - or be sorry later...
        if (!test(archive, type, password, observer, 0)) {
            observer->error(i18n("Failed to unpack %1.", archive));
            return false;
        }
    }

    // count the files in the archive
    qulonglong count = arcFileCount(archive, type, password, observer);
    if (count == 0)
        return false;   // not supported
    if (count == 1)
        count = 0;

    // Panero (review 1-2, 1-6, 1-11): everything goes into a hidden folder in the
    // destination first. What is there already stays until the archive is unpacked, the
    // observer asks before anything is replaced, and cancelling or a damaged archive
    // leaves nothing behind. On a cloud or network drive it is in the temporary folder:
    // half a tree is not uploaded and then renamed.
    WorkFolder work((PaneroSlowPaths::isSlowPath(dest) ? QDir::tempPath() : dest) + QStringLiteral("/.panero-extract"));
    if (!work.isValid()) {
        observer->detailedError(i18n("Failed to unpack %1.", archive), i18n("Nothing can be written in %1.", dest));
        return false;
    }

    // choose the right packer for the job
    QStringList packer;
    // rpm, deb and (Windows) .tar.gz and the like: their content goes straight into cpio, tar or 7z (review 1-10: before, through
    // one file with a fixed name for all of them)
    KrLinecountingProcess converter;
    bool converted = false;

    const QString tool = by7z(type, password) ? QStringLiteral("7z") : type;
    // set the right packer to do the job
    const bool oneFile = type == "bzip2" || type == "gzip" || type == "lzma" || type == "xz";
    if (tool == "7z" && isCompressedTar(type)) {
        converter << find7zExecutable() << "-y" << "-so" << "x" << "--" << archive;
        converted = true;
        packer << find7zExecutable() << "-y" << "-bb1" << "-si" << "-ttar" << "x";
    } else if (tool == "7z" && oneFile) packer << find7zExecutable() << "-y" << "-so" << "x"; // the name is Panero's
    else if (tool == "7z" && type != "7z") packer << find7zExecutable() << "-y" << "-bb1" << "x"; // -bb1: a line per file (progress)
    else if (type == "zip") packer << KrServices::fullPathName("unzip") << "-o";
    else if (type == "tar") packer << KrServices::fullPathName("tar") << "-xvf";
    else if (type == "tgz") packer << KrServices::fullPathName("tar") << "-xvzf";
    else if (type == "tarz") packer << KrServices::fullPathName("tar") << "-xvzf";
    else if (type == "tbz") packer << KrServices::fullPathName("tar") << "-xjvf";
    else if (type == "tlz") packer << KrServices::fullPathName("tar") << "--lzma" << "-xvf";
    else if (type == "txz") packer << KrServices::fullPathName("tar") << "--xz" << "-xvf";
    else if (type == "gzip") packer << KrServices::fullPathName("gzip") << "-cd";
    else if (type == "bzip2") packer << KrServices::fullPathName("bzip2") << "-cdk";
    else if (type == "lzma") packer << KrServices::fullPathName("lzma") << "-cdk";
    else if (type == "xz")  packer << KrServices::fullPathName("xz") << "-cdk";
    else if (type == "lha") packer << KrServices::fullPathName("lha") << "xf";
    else if (type == "rar") packer << KrServices::fullPathName(KrServices::cmdExist("rar") ? "rar" : "unrar") << "-y" << "x";
    else if (type == "ace") packer << KrServices::fullPathName("unace") << "x";
    else if (type == "arj") {
        if (KrServices::cmdExist("arj"))
            packer << KrServices::fullPathName("arj") << "-y" << "-v" << "x";
        else
            packer << KrServices::fullPathName("unarj") << "x";
    } else if (type == "7z")  packer << find7zExecutable() << "-y" << "x";
    else if (type == "rpm") {
        converter << KrServices::fullPathName("rpm2cpio") << archive;
        converted = true;
        packer << KrServices::fullPathName("cpio") << "--no-absolute-filenames" << "-iuvd";
    } else if (type == "deb") {
        converter << KrServices::fullPathName("dpkg") << "--fsys-tarfile" << archive;
        converted = true;
        packer << KrServices::fullPathName("tar") << "-xvf" << "-";
    } else return false;

    QByteArray input;
    packer << passwordSwitch(tool, password, false, &input);

    // unpack the files
    KrLinecountingProcess proc;
    proc << packer;
    if (converted)
        converter.setStandardOutputProcess(&proc);
    else
        proc << archive;
    if (oneFile)
        proc.setStandardOutputFile(work.filePath(nameInside(archive)));
    if (type == "ace" && QFile("/dev/ptmx").exists())    // Don't remove, unace crashes if missing!!!
        proc.setStandardInputFile("/dev/ptmx");

    proc.setWorkingDirectory(work.path());

    // tell the user to wait
    observer->subJobStarted(i18n("Unpacking File(s)"), count);
    if (count != 0) {
        connect(&proc, &KrLinecountingProcess::newOutputLines, observer, &KrArcObserver::incrementProgress);
        if (type == "rpm")
            connect(&proc, &KrLinecountingProcess::newErrorLines, observer, &KrArcObserver::incrementProgress);
    }

    // start the unpacking process
    // TODO make use of asynchronous process starting. waitForStarted(int msec = 30000) is blocking
    // it would be better to connect to started(), error() and finished()
    bool started;
    if (converted) {
        converter.start();
        proc.start(); // its input is the converter's output
        started = proc.waitForStarted();
    } else {
        started = startWithInput(proc, input);
    }
    if (started)
        while (proc.state() == QProcess::Running) {
            observer->processEvents();
            if (observer->wasCancelled()) {
                converter.kill();
                proc.kill();
            }
        }
    ; // busy wait - need to find something better...
    observer->subJobStopped();

    if (converted) {
        if (converter.state() != QProcess::NotRunning)
            converter.waitForFinished(-1); // cpio and tar read to the end: it is done
        if (!observer->wasCancelled() && (converter.exitStatus() != QProcess::NormalExit || !checkStatus(tool, converter.exitCode()))) {
            observer->detailedError(i18n("Failed to unpack %1.", archive), converter.getErrorMsg());
            return false;
        }
    }

    // check the return value
    if (!started || proc.exitStatus() != QProcess::NormalExit || !checkStatus(tool, proc.exitCode())) {
        observer->detailedError(i18n("Failed to unpack %1.", archive),
                                observer->wasCancelled() ? i18n("User cancelled.") : proc.getErrorMsg());
        return false;
    }
    if (observer->wasCancelled())
        return false;
    return observer->moveIntoPlace(work.path(), dest);
}

bool KrArcHandler::test(const QString& archive, const QString& type, const QString& password, KrArcObserver *observer, qulonglong count)
{
    // choose the right packer for the job
    QStringList packer;

    const QString tool = by7z(type, password) ? QStringLiteral("7z") : type;
    // set the right packer to do the job
    if (tool == "7z" && type != "7z") packer << find7zExecutable() << "-y" << "-bb1" << "t";
    else if (type == "zip") packer << KrServices::fullPathName("unzip") << "-t";
    else if (type == "tar") packer << KrServices::fullPathName("tar") << "-tvf";
    else if (type == "tgz") packer << KrServices::fullPathName("tar") << "-tvzf";
    else if (type == "tarz") packer << KrServices::fullPathName("tar") << "-tvzf";
    else if (type == "tbz") packer << KrServices::fullPathName("tar") << "-tjvf";
    else if (type == "tlz") packer << KrServices::fullPathName("tar") << "--lzma" << "-tvf";
    else if (type == "txz") packer << KrServices::fullPathName("tar") << "--xz" << "-tvf";
    else if (type == "gzip") packer << KrServices::fullPathName("gzip") << "-tv";
    else if (type == "bzip2") packer << KrServices::fullPathName("bzip2") << "-tv";
    else if (type == "lzma") packer << KrServices::fullPathName("lzma") << "-tv";
    else if (type == "xz")  packer << KrServices::fullPathName("xz") << "-tv";
    else if (type == "rar") packer << KrServices::fullPathName(KrServices::cmdExist("rar") ? "rar" : "unrar") << "t";
    else if (type == "ace") packer << KrServices::fullPathName("unace") << "t";
    else if (type == "lha") packer << KrServices::fullPathName("lha") << "t";
    else if (type == "arj") packer << KrServices::fullPathName(KrServices::cmdExist("arj") ? "arj" : "unarj") << "t";
    else if (type == "cpio") packer << KrServices::fullPathName("cpio") << "--only-verify-crc" << "-tvF";
    else if (type == "7z")  packer << find7zExecutable() << "-y" << "t";
    else if (type == "deb") packer << KrServices::fullPathName("dpkg") << "-c"; // reads all of the package's files
    else if (type == "rpm") packer << KrServices::fullPathName("rpm") << "-K" << "--nosignature"; // its checksums
    else return false;

    QByteArray input;
    packer << passwordSwitch(tool, password, false, &input);

    // unpack the files
    KrLinecountingProcess proc;
    proc << packer << archive;

    if (type == "ace" && QFile("/dev/ptmx").exists())    // Don't remove, unace crashes if missing!!!
        proc.setStandardInputFile("/dev/ptmx");

    // tell the user to wait
    observer->subJobStarted(i18n("Testing Archive"), count);
    if (count != 0)
        connect(&proc, &KrLinecountingProcess::newOutputLines, observer, &KrArcObserver::incrementProgress);

    // start the unpacking process
    // TODO make use of asynchronous process starting. waitForStarted(int msec = 30000) is blocking
    // it would be better to connect to started(), error() and finished()
    if (startWithInput(proc, input))
        while (proc.state() == QProcess::Running) {
            observer->processEvents();
            if (observer->wasCancelled())
                proc.kill();
        }
    ; // busy wait - need to find something better...
    observer->subJobStopped();

    // check the return value
    if (proc.exitStatus() != QProcess::NormalExit || !checkStatus(tool, proc.exitCode()))
        return false;

    return true; // SUCCESS
}

#ifdef Q_OS_LINUX
namespace
{
/// Which file below @p base the packer @p pid reads now and how far (Linux: /proc). A
/// file below @p skip (the packer's own work folder) does not count.
bool packerReads(qint64 pid, const QString &base, const QString &skip, QString *file, qulonglong *pos)
{
    const QString fdDir = QStringLiteral("/proc/%1/fd").arg(pid);
    const QStringList fds = QDir(fdDir).entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot);
    for (const QString &fd : fds) {
        const QString target = QFile::symLinkTarget(fdDir + QLatin1Char('/') + fd);
        if (!target.startsWith(base + QLatin1Char('/')) || (!skip.isEmpty() && target.startsWith(skip + QLatin1Char('/'))))
            continue;
        QFile info(QStringLiteral("/proc/%1/fdinfo/%2").arg(pid).arg(fd));
        if (!info.open(QIODevice::ReadOnly))
            continue;
        const QByteArray text = info.readAll(); // "pos:\t123\nflags: ..."
        const int at = text.indexOf("pos:");
        if (at < 0)
            continue;
        const int end = text.indexOf('\n', at);
        *pos = text.mid(at + 4, end < 0 ? -1 : end - at - 4).trimmed().toULongLong();
        *file = target;
        return true;
    }
    return false;
}
} // namespace
#endif

/// A copy of the archive @p from as the new file @p to. In blocks: a large one can be
/// cancelled, and Panero's window waits for the end of this thread (review 1-19).
static bool copyArchive(const QString &from, const QString &to, KrArcObserver *observer)
{
    QFile in(from);
    QFile out(to);
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly))
        return false;
#ifdef Q_OS_LINUX
    if (::ioctl(out.handle(), FICLONE, in.handle()) == 0) // the same blocks of the disk (Btrfs, XFS): done at once
        return out.setPermissions(in.permissions());
#endif
    const QString name = QFileInfo(from).fileName();
    const qulonglong size = qulonglong(in.size());
    QByteArray block(4 << 20, Qt::Uninitialized);
    qulonglong done = 0;
    QElapsedTimer said;
    said.start();
    for (;;) {
        observer->processEvents();
        if (observer->wasCancelled())
            return false;
        const qint64 length = in.read(block.data(), block.size());
        if (length < 0 || (length > 0 && out.write(block.constData(), length) != length))
            return false;
        if (length == 0)
            break;
        done += qulonglong(length);
        if (said.elapsed() >= 250) {
            said.restart();
            observer->bytesProgress(done, size, name, 0);
        }
    }
    return out.flush() && out.setPermissions(in.permissions());
}

bool KrArcHandler::pack(QStringList fileNames, QString type, const QString& dest, qulonglong count, QMap<QString, QString> extraProps, KrArcObserver *observer,
                        const QString &source, qulonglong bytes)
{
    const QString given = extraProps.value(QStringLiteral("Password"));
    const QString existing = extraProps.value(QStringLiteral("Existing"));
    // set the right packer to do the job
    QStringList packer;

    const bool zipBy7z = by7z(QStringLiteral("zip"), given.isEmpty() ? QString() : given);
#ifdef Q_OS_WIN
    static const QHash<QString, QStringList> tars = {{QStringLiteral("tar"), {QStringLiteral("tar"), QString()}},
                                                     {QStringLiteral("tar.gz"), {QStringLiteral("tgz"), QStringLiteral("-tgzip")}},
                                                     {QStringLiteral("tar.bz2"), {QStringLiteral("tbz"), QStringLiteral("-tbzip2")}},
                                                     {QStringLiteral("tar.xz"), {QStringLiteral("txz"), QStringLiteral("-txz")}}};
    const QString compression = tars.value(type).value(1); // a second 7z packs what the first one writes
    if (tars.contains(type)) {
        packer << find7zExecutable() << "-ttar" << "-y" << "-bb1" << "a";
        if (!compression.isEmpty())
            packer << "-so" << "-bso2";
        type = tars.value(type).constFirst();
    } else
#endif
    if ((type == "zip" || type == "cbz") && zipBy7z) {
        packer << find7zExecutable() << "-tzip" << "-y" << "-bb1" << "a"; // folders with their content
        type = "zip";
    } else if (type == "zip") {
        packer << KrServices::fullPathName("zip") << "-ry";
    } else if (type == "cbz") {
        packer << KrServices::fullPathName("zip") << "-ry";
        type = "zip";
    } else if (type == "tar") {
        packer << KrServices::fullPathName("tar") << "-cvf";
    } else if (type == "tar.gz") {
        packer << KrServices::fullPathName("tar") << "-cvzf";
        type = "tgz";
    } else if (type == "tar.bz2") {
        packer << KrServices::fullPathName("tar") << "-cvjf";
        type = "tbz";
    } else if (type == "tar.lzma") {
        packer << KrServices::fullPathName("tar") << "--lzma" << "-cvf";
        type = "tlz";
    } else if (type == "tar.xz") {
        packer << KrServices::fullPathName("tar") << "--xz" << "-cvf";
        type = "txz";
    } else if (type == "rar") {
        packer << KrServices::fullPathName("rar") << "-r" << "a";
    } else if (type == "cbr") {
        packer << KrServices::fullPathName("rar") << "-r" << "a";
        type = "rar";
    } else if (type == "lha") {
        packer << KrServices::fullPathName("lha") << "a";
    } else if (type == "arj") {
        packer << KrServices::fullPathName("arj") << "-r" << "-y" << "a";
    } else if (type == "7z") {
        packer << find7zExecutable() << "-y" << "a";
    } else return false;

    QString password;
    const QString tool = by7z(type) || (type == "zip" && zipBy7z) ? QStringLiteral("7z") : type;
    QByteArray input;

    if (extraProps.count("Password") > 0) {
        password = extraProps[ "Password" ];

        if (!password.isNull()) {
            const QStringList given = type == "rar" && extraProps.count("EncryptHeaders") > 0
                ? QStringList {QStringLiteral("-hp") + password}
                : passwordSwitch(tool, password, true, &input);
            if (given.isEmpty())
                password.clear();
            packer << given;
        }
    }

    if (extraProps.count("VolumeSize") > 0) {
        QString sizeStr = extraProps[ "VolumeSize" ];
        KIO::filesize_t size = sizeStr.toLongLong();

        if (size >= 10000) {
            if (type == "arj" || type == "rar")
                packer << QString("-v%1b").arg(sizeStr);
        }
    }

    if (extraProps.count("CompressionLevel") > 0) {
        int level = extraProps[ "CompressionLevel" ].toInt() - 1;
        if (level < 0)
            level = 0;
        if (level > 8)
            level = 8;

        if (type == "rar") {
            static const int rarLevels[] = { 0, 1, 2, 2, 3, 3, 4, 4, 5 };
            packer << QString("-m%1").arg(rarLevels[ level ]);
        } else if (type == "arj") {
            static const int arjLevels[] = { 0, 4, 4, 3, 3, 2, 2, 1, 1 };
            packer << QString("-m%1").arg(arjLevels[ level ]);
        } else if (type == "zip" && tool != "7z") {
            static const int zipLevels[] = { 0, 1, 2, 4, 5, 6, 7, 8, 9 };
            packer << QString("-%1").arg(zipLevels[ level ]);
        } else if (type == "zip" || type == "7z") {
            static const int sevenZipLevels[] = { 0, 1, 2, 4, 5, 6, 7, 8, 9 };
            packer << QString("-mx%1").arg(sevenZipLevels[ level ]);
        }
    }

    if (extraProps.count("CommandLineSwitches") > 0) {
        // several options, as they are written in a terminal (review 1-22)
        KShell::Errors wrong = KShell::NoError;
        const QStringList switches = KShell::splitArgs(extraProps[ "CommandLineSwitches" ], KShell::NoOptions, &wrong);
        if (wrong != KShell::NoError) {
            observer->detailedError(i18n("Failed to pack %1.", dest), i18n("Check the quotation marks in the packer options."));
            return false;
        }
        packer << switches;
    }

    // Panero (25A, the owner's bug): the packer writes into a hidden folder next to
    // the archive and only a complete archive is moved to its name. Cancelling or a
    // failure removes that folder with everything in it (the partial archive, zip's
    // own temporary file). An existing archive that the packer adds to (zip, 7z, rar,
    // lha, arj) is copied there first, so it stays untouched until the end; tar
    // creates a new one.
    // Panero (review 1-3): what happens to an archive that is there is the user's choice.
    // Who was not asked (the pop-up does not look on a cloud drive) gets a new name.
    const QString archive = existing.isEmpty() ? freeArchiveName(dest) : dest;
    const QFileInfo destInfo(archive);
    WorkFolder work(destInfo.absolutePath() + QStringLiteral("/.panero-pack"));
    QString target = archive;
    if (work.isValid()) {
        target = work.filePath(destInfo.fileName());
        static const QStringList creates = {QStringLiteral("tar"), QStringLiteral("tgz"), QStringLiteral("tbz"),
                                            QStringLiteral("tlz"), QStringLiteral("txz")};
        if (destInfo.exists() && existing == QLatin1String("add") && !creates.contains(type)) {
            observer->subJobStarted(i18n("Copying the Existing Archive"), 0);
            const bool copied = copyArchive(archive, target, observer);
            observer->subJobStopped();
            if (!copied) {
                observer->detailedError(i18n("Failed to pack %1.", archive),
                                        observer->wasCancelled() ? i18n("User cancelled.") : i18n("The existing archive could not be copied."));
                return false;
            }
        }
    }

    // prepare to pack
    // Panero (review 1-1): a name is only a name, never an option ("--checkpoint-action=…")
    // or a list of files ("@list"), and with 7z no pattern either ("a*b.txt")
    KrLinecountingProcess proc;
    proc.setWorkingDirectory(source); // (never the program's current folder, review 1-14)
    if (tool == "7z")
        packer << QStringLiteral("-spd") << QStringLiteral("--");
    else if (type == "rar")
        packer << QStringLiteral("-@") << QStringLiteral("--");
#ifdef Q_OS_WIN
    KrLinecountingProcess compressor;
    if (!compression.isEmpty()) {
        const QString inside = nameInside(target);
        proc << packer << inside;
        compressor << find7zExecutable() << compression << "-y" << (inside.endsWith(QLatin1String(".tar")) ? "-si" + inside : "-si" + inside + ".tar")
                   << "a" << "--" << target;
        proc.setStandardOutputProcess(&compressor);
        compressor.start();
    } else
#endif
    proc << packer << target;
    if (tool.startsWith(QLatin1Char('t')))
        proc << QStringLiteral("--"); // tar keeps a "./" in the archive
    for (const QString &fileName : qAsConst(fileNames)) {
        const bool plain = tool == "7z" || type == "rar" || tool.startsWith(QLatin1Char('t'));
        const bool special = fileName.startsWith(QLatin1Char('-')) || fileName.startsWith(QLatin1Char('@'));
        proc << (!plain && (type == "zip" || special) ? QStringLiteral("./") + fileName : fileName);
    }

    // tell the user to wait
    observer->subJobStarted(i18n("Packing File(s)"), count);
    if (count != 0)
        connect(&proc, &KrLinecountingProcess::newOutputLines, observer, &KrArcObserver::incrementProgress);

    // Panero (C3, D-060): the progress in bytes and the file packed now. The packers
    // report a file only when it is done (zip) or not at all, so Panero looks at which
    // file the packer has open and how far it has read it; the files it reported done
    // keep the count right when many small files pass between two looks.
    qulonglong linesDone = 0;
    connect(&proc, &KrLinecountingProcess::newOutputLines, observer, [&linesDone](int n) { linesDone += qulonglong(qMax(0, n)); });
    const QString base = QFileInfo(source).canonicalFilePath(); // the packer runs in the packed folder
    QString current;
    qulonglong finished = 0, currentSize = 0, seenDone = 0;
    QElapsedTimer sampled;
    sampled.start();

    // start the packing process
    // TODO make use of asynchronous process starting. waitForStarted(int msec = 30000) is blocking
    // it would be better to connect to started(), error() and finished()
    if (startWithInput(proc, input))
        while (proc.state() == QProcess::Running) {
            observer->processEvents();
            if (observer->wasCancelled())
                proc.kill();
#ifdef Q_OS_LINUX
            if (bytes > 0 && sampled.elapsed() >= 250) {
                sampled.restart();
                QString file;
                qulonglong pos = 0;
                if (packerReads(proc.processId(), base, work.isValid() ? work.path() : QString(), &file, &pos)) {
                    if (file != current) {
                        if (!current.isEmpty()) {
                            finished += currentSize;
                            ++seenDone;
                        }
                        current = file;
                        currentSize = qulonglong(qMax<qint64>(0, QFileInfo(file).size()));
                    }
                    // (a packer's lines name folders too, and tar and 7z name a file when it
                    // begins: the file that is open is not done, nor is what is left of it)
                    const qulonglong read = qMin(pos, currentSize);
                    const qulonglong filesDone = qMin(qMax(seenDone, linesDone), count > 0 ? count - 1 : 0);
                    const qulonglong byCount = count > 0 ? qulonglong(double(bytes) * double(filesDone) / double(count)) : 0;
                    const qulonglong most = bytes > currentSize - read ? bytes - (currentSize - read) : read;
                    const qulonglong done = qMin(most, qMax(finished + read, byCount));
                    observer->bytesProgress(done, bytes, file.mid(base.size() + 1), filesDone);
                }
            }
#endif
        }
    ; // busy wait - need to find something better...
    observer->subJobStopped();

#ifdef Q_OS_WIN
    if (!compression.isEmpty()) {
        while (compressor.state() != QProcess::NotRunning && !compressor.waitForFinished(50)) { // it reads to the end
            observer->processEvents();
            if (observer->wasCancelled())
                compressor.kill();
        }
        if (!observer->wasCancelled() && (compressor.exitStatus() != QProcess::NormalExit || compressor.exitCode() != 0)) {
            observer->detailedError(i18n("Failed to pack %1.", archive), compressor.getErrorMsg());
            return false;
        }
    }
#endif

    // check the return value
    // (exit code 1 of 7z, zip, rar and tar: done, but something could not be read or changed
    // meanwhile; zip also 18. The archive stays, and it is said: review 1-4)
    static const QStringList warns = {QStringLiteral("7z"), QStringLiteral("zip"), QStringLiteral("rar"), QStringLiteral("tar"), QStringLiteral("tgz"),
                                      QStringLiteral("tbz"), QStringLiteral("tlz"), QStringLiteral("txz")};
    const bool incomplete = !observer->wasCancelled() && proc.exitStatus() == QProcess::NormalExit && warns.contains(tool)
        && (proc.exitCode() == 1 || (tool == "zip" && proc.exitCode() == 18)) && QFileInfo::exists(target);
    // (cancelled in the moment the packer was done: cancelled all the same)
    if (!incomplete && (observer->wasCancelled() || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)) {
        observer->detailedError(i18n("Failed to pack %1.", archive),
                                observer->wasCancelled() ? i18n("User cancelled.") : proc.getErrorMsg());
        return false; // the work folder and the partial archive in it are removed
    }
    if (work.isValid()) {
        // the archive, or all its volumes (rar -v: name.part1.rar ...), to their place
        const QFileInfoList made = QDir(work.path()).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
        for (const QFileInfo &file : made) {
            const QString to = destInfo.absolutePath() + QLatin1Char('/') + file.fileName();
            if (!PaneroSafeWriter::renameOver(file.filePath(), to)) {
                observer->detailedError(i18n("Failed to pack %1.", archive), i18n("The archive could not be moved to %1.", to));
                return false;
            }
        }
    }

    KConfigGroup group(krConfig, "Archives");
    if (group.readEntry("Test Archives", _TestArchives) &&
            !test(archive, type, password, observer, count)) {
        observer->error(i18n("Failed to pack %1.", archive));
        return false;
    }
    if (incomplete)
        observer->warning(i18n("“%1” is there, but not with everything", destInfo.fileName()), proc.getLastOutput());
    return true; // SUCCESS
}

QString KrArcHandler::getPassword(const QString& path)
{
    return PaneroArchivePasswords::self()->ask(path);
}

bool KrArcHandler::isArchive(const QUrl &url)
{
    QString protocol = url.scheme();
    if (arcProtocols.indexOf(protocol) != -1)
        return true;
    else return false;
}

QString KrArcHandler::getType(bool &encrypted, QString fileName, const QString& mime, bool check7zEncrypted)
{
    QString result = detectArchive(encrypted, std::move(fileName), check7zEncrypted);
    if (result.isNull()) {
        // Then the type is based on the mime type
        return getShortTypeFromMime(mime);
    }
    return result;
}

bool KrArcHandler::checkStatus(const QString& type, int exitCode)
{
    return KrArcBaseManager::checkStatus(type, exitCode);
}

void KrArcHandler::checkIf7zIsEncrypted(bool &encrypted, QString fileName)
{
    // Reminder: If that function is modified, it's important to research if the
    // changes must also be applied to `kio_krarcProtocol::checkIf7zIsEncrypted()`

    Kr7zEncryptionChecker proc;
    // TODO incorporate all this in Kr7zEncryptionChecker
    // Note: That command uses information given in a comment from
    // https://stackoverflow.com/questions/5248572/how-do-i-know-if-7zip-used-aes256
    proc << find7zExecutable() << "l" << "-slt" << fileName;
    proc.start();
    proc.waitForFinished();
    encrypted = proc.isEncrypted();
}

QString KrArcHandler::nameEnding(const QString &name)
{
    // Qt's own list of types (Windows, and Linux without shared-mime-info) knows "gz", not "tar.gz"
    static const QRegularExpression compressedTar(QStringLiteral("\\.(tar\\.(gz|bz2|xz|lzma|lz|lz4|lzo|zst|z))$"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = compressedTar.match(name);
    if (match.hasMatch())
        return match.captured(1);
    const QString suffix = QMimeDatabase().suffixForFileName(name);
    return suffix.isEmpty() ? QFileInfo(name).suffix() : suffix;
}

QString KrArcHandler::registeredProtocol(const QString& mimetype)
{
    if (slaveMap == nullptr) {
        slaveMap = new QMap<QString, QString>();

        KConfigGroup group(krConfig, "Protocols");
        QStringList protList = group.readEntry("Handled Protocols", QStringList());
        for (auto & it : protList) {
            QStringList mimes = group.readEntry(QString("Mimes For %1").arg(it), QStringList());
            for (auto & mime : mimes)
                (*slaveMap)[mime] = it;
        }
    }
    QString protocol = (*slaveMap)[mimetype];
    if (protocol.isEmpty()) {
        if (krarcArchiveMimetypes.contains(mimetype)) {
            return QStringLiteral("krarc");
        }
        protocol = KProtocolManager::protocolForArchiveMimetype(mimetype);
        if (protocol.isEmpty()) {
            // The mimetypes of tar archives that can be decompressed using the bzip2 program
            static const QSet<QString> tarBMimes = {"application/x-tbz", "application/x-tbz2",
                "application/x-bzip-compressed-tar", "application/x-bzip1-compressed-tar",
                "application/x-bzip2-compressed-tar"};
            // Note: On <https://invent.kde.org/utilities/ark/-/blob/a751cf8c12c05e23280a8e60c51baa6c35e9d04a/README.md>,
            // that table could be seen:
            // Format                |  Supported Mimetype                    |  Notes
            // [...]                 |  [...]                                 |  [...]
            // BZip2-compressed TAR  |  `application/x-bzip2-compressed-tar`  |  (`application/x-bzip-compressed-tar`
            // with shared-mime-info < 2.3)

            // If the archive is a .tar.bz2, .tbz or similar
            if (tarBMimes.contains(mimetype)) {
                protocol = QStringLiteral("tar");
            }

            // Note: At this point, the `protocol` variable is empty when,
            // for example, the file is a text one (therefore, it's not an archive)
        }
    }
#ifdef KRARC_ENABLED
    // Panero (D-060 O2): KIO's gzip:, bzip2:, xz: and lzma: are filters that cannot list
    // a folder, so Enter on "notes.txt.gz" ended in an error; krarc opens such a file like
    // a folder with its one file inside
    if (!protocol.isEmpty() && protocol != QLatin1String("krarc") && arcProtocols.contains(protocol)
        && !KProtocolManager::supportsListing(QUrl(protocol + QStringLiteral(":/"))))
        return QStringLiteral("krarc");
#endif
#ifdef Q_OS_WIN
    // Panero (Windows): no tar:/zip: KIO workers; krarc opens these with the bundled 7-Zip
    static const QSet<QString> windowsKrarc = {
        "application/x-tar", "application/x-compressed-tar", "application/x-bzip-compressed-tar",
        "application/x-bzip1-compressed-tar", "application/x-bzip2-compressed-tar", "application/x-xz-compressed-tar",
        "application/x-lzma-compressed-tar", "application/x-tbz", "application/x-tbz2", "application/x-tgz",
        "application/gzip", "application/x-gzip", "application/x-bzip", "application/x-bzip2", "application/x-xz",
        "application/x-lzma", "application/zip", "application/x-zip", "application/x-zip-compressed",
        "application/vnd.rar", "application/x-rar", "application/x-7z-compressed"};
    if ((protocol.isEmpty() || protocol == QLatin1String("tar") || protocol == QLatin1String("zip"))
        && windowsKrarc.contains(mimetype) && !find7zExecutable().isEmpty())
        return QStringLiteral("krarc");
#endif
    return protocol;
}

void KrArcHandler::clearProtocolCache()
{
    if (slaveMap)
        delete slaveMap;
    slaveMap = nullptr;
}

