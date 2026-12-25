/*
    SPDX-FileCopyrightText: 2003 Rafi Yanai <yanai@users.sf.net>
    SPDX-FileCopyrightText: 2003 Shie Erlich <yanai@users.sf.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2022 Harald Sitter <sitter@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#ifndef KRARC_H
#define KRARC_H

// QtCore
#include <QString>
#include <QHash>
#include <QFile>
#include <QUrl>

#include <KIO/Global>
#include <kservice_version.h>
    #include <KIO/WorkerBase>

#include <KCoreAddons/KProcess>

#include "krarcbasemanager.h"
#include "krlinecountingprocess.h"
#include "../../app/krdebuglogger.h"

class KFileItem;
class QByteArray;
class QTextCodec;

class kio_krarcProtocol : public QObject, public KIO::WorkerBase, public KrArcBaseManager
{
    Q_OBJECT
public:
    kio_krarcProtocol(const QByteArray &pool_socket, const QByteArray &app_socket);
    ~kio_krarcProtocol() override;
    KIO::WorkerResult stat(const QUrl &url) override;
    KIO::WorkerResult get(const QUrl &url) override;
    KIO::WorkerResult put(const QUrl &url, int permissions, KIO::JobFlags flags) override;
    KIO::WorkerResult mkdir(const QUrl &url, int permissions) override;
    KIO::WorkerResult listDir(const QUrl &url) override;
    KIO::WorkerResult del(QUrl const & url, bool isFile) override;
    KIO::WorkerResult copy(const QUrl &src, const QUrl &dest, int permissions, KIO::JobFlags flags) override;
    KIO::WorkerResult rename(const QUrl &src, const QUrl & dest, KIO::JobFlags flags) override;
public slots:
    void receivedData(KProcess *, QByteArray &);
    void check7zOutputForPassword(KProcess *, QByteArray &);

protected:
    KIO::WorkerResult initDirDict(const QUrl &url, bool forced = false);
    Q_REQUIRED_RESULT virtual KIO::WorkerResult   initArcParameters();
    void checkIf7zIsEncrypted(bool &, QString) override;
    Q_REQUIRED_RESULT virtual KIO::WorkerResult setArcFile(const QUrl &url);
    /** Panero: before a protected file is read or packed: the password, from Panero's
     *  pop-up unless it is known. @p wrong: the one that was used was not right. */
    Q_REQUIRED_RESULT KIO::WorkerResult needPassword(bool wrong = false);
    /** the program said that the password was not right. */
    bool saysWrongPassword(KrLinecountingProcess &proc) const;
    QString getPath(const QUrl &url, QUrl::FormattingOptions options = nullptr);
    /** parses a text line from the listing of an archive. */
    virtual void parseLine(int lineNo, QString line);

    QString localeEncodedString(QString str);
    QByteArray encodeString(const QString&);
    QString decodeString(char *);

    // archive specific commands
    QString     cmd;     ///< the archiver name.
    QStringList listCmd; ///< list files.
    QStringList getCmd;  ///< unpack files command.
    QStringList delCmd;  ///< delete files command.
    QStringList putCmd;  ///< add file command.
    QStringList copyCmd; ///< copy to file command.
    QStringList renCmd;  ///< rename file command.

private:
    KIO::WorkerResult get(const QUrl &url, bool wrongPassword);
    /** Panero: the next access starts anew (the archive could not be opened). */
    void leaveArchive();
    /** checks if a returned status ("exit code") of an archiving-related process is OK. */
    bool checkStatus(int exitCode);
    /** Panero: runs an external program to its end. With @p withPassword the archive's
     *  password goes to its input when the program reads it there (programAsks). */
    bool runProgram(KrLinecountingProcess &proc, bool withPassword = true, bool encodedNames = false);
    /** Panero: true when a zip with a password goes through 7z (its password is not on a command line). */
    bool zipBy7z() const;
    /** Panero: the name of a member as unzip and zip understand it (they read patterns). */
    static QString zipPattern(const QString &name);
    /** service function for parseLine. */
    QString nextWord(QString &s, char d = ' ');
    /** translate permission string to mode_t. */
    mode_t parsePermString(QString perm);
    /** return the name of the directory inside the archive. */
    QString findArcDirectory(const QUrl &url);
    /** find the UDSEntry of a file in a directory. */
    KIO::UDSEntry* findFileEntry(const QUrl &url);
    /** add a new directory (file list container). */
    KIO::UDSEntryList* addNewDir(const QString& path);
    Q_REQUIRED_RESULT KIO::WorkerResult checkWriteSupport();

    QHash<QString, KIO::UDSEntryList *> dirDict; //< the directories data structure.
    bool encrypted;                   //< tells whether the archive is encrypted
    bool namesEncrypted;              //< Panero: the list of its files cannot be read without the password, too
    bool listedEncrypted;             //< Panero: the list shows encrypted files (the first one may not be)
    bool archiveChanged;              //< true if the archive was changed.
    bool archiveChanging;             //< true if the archive is currently changing.
    bool newArchiveURL;               //< true if new archive was entered for the protocol
    bool noencoding;                  //< 7z files use UTF-16, so encoding is unnecessary
    KIO::filesize_t decompressedLen;  //< the number of the decompressed bytes
    KFileItem* arcFile;               //< the archive file item.
    QString arcPath;                  //< the archive location
    QString arcTempDir;               //< the currently used temp directory.
    QString arcType;                  //< the archive type.
    bool extArcReady;                 //< Used for RPM & DEB files.
    QString tarInside;                //< Windows: the tar of a .tar.gz and the like, taken out for 7z; empty for others
    QString password;                 //< Password for the archives
    bool programAsks;                 //< Panero: the program reads the password from its input

    QString lastData;
    QString checked7z;                //< Panero: the 7z file (path, time, size) that was looked at last
    bool checked7zEncrypted;
    bool checked7zNames;

    QString currentCharset;
    QTextCodec * codec;
};

#ifdef Q_OS_WIN
#define DIR_SEPARATOR       "/"
#define DIR_SEPARATOR2      "\\"
#define DIR_SEPARATOR_CHAR  '/'
#define DIR_SEPARATOR_CHAR2 '\\'
#define REPLACE_DIR_SEP2(x) x = x.replace( DIR_SEPARATOR2, DIR_SEPARATOR );
#define ROOT_DIR            "C:\\"
#define EXEC_SUFFIX         ".exe"
#else
#define DIR_SEPARATOR       "/"
#define DIR_SEPARATOR2      "/"
#define DIR_SEPARATOR_CHAR  '/'
#define DIR_SEPARATOR_CHAR2 '/'
#define REPLACE_DIR_SEP2(x)
#define ROOT_DIR            "/"
#define EXEC_SUFFIX         ""
#endif

#endif
