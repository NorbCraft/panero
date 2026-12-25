/*
    SPDX-FileCopyrightText: 2001 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2001 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#ifndef KRARCHANDLER_H
#define KRARCHANDLER_H

// QtCore
#include <QStringList>
#include <QObject>
#include <QSet>
#include <QUrl>

#include <KCoreAddons/KProcess>

#include "../../plugins/krarc/krarcbasemanager.h"

class KrArcObserver : public QObject
{
    Q_OBJECT
public:
    ~KrArcObserver() override = default;

    virtual void processEvents() = 0;
    virtual void subJobStarted(const QString & jobTitle, qulonglong count) = 0;
    virtual void subJobStopped() = 0;
    virtual bool wasCancelled() = 0;
    virtual void error(const QString & error) = 0;
    virtual void detailedError(const QString & error, const QString & details) = 0;
    /// Panero: the archive is there, but the packer could not read everything
    virtual void warning(const QString &what, const QString &details)
    {
        Q_UNUSED(what) Q_UNUSED(details)
    }
    /// Panero: everything was extracted into the folder @p work; it belongs into @p dest.
    /// Here: only what is not there yet; a job asks as Copy does. False: it did not
    /// happen (cancelled, or an error the observer has shown).
    virtual bool moveIntoPlace(const QString &work, const QString &dest);
    /// Panero: what the packer has read so far (bytes of all the files), the file it
    /// reads now (relative to the packed folder) and how many files it has finished.
    virtual void bytesProgress(qulonglong done, qulonglong total, const QString &current, qulonglong filesDone)
    {
        Q_UNUSED(done) Q_UNUSED(total) Q_UNUSED(current) Q_UNUSED(filesDone)
    }

public slots:
    virtual void incrementProgress(int) = 0;
};

class KrArcHandler: public QObject, public KrArcBaseManager
{
    Q_OBJECT
public:
    explicit KrArcHandler(QObject *parent = nullptr);

    // return the number of files in the archive
    qulonglong arcFileCount(const QString& archive, const QString& type, const QString& password, KrArcObserver *observer);
    // unpack an archive to destination directory
    // Panero: into a hidden folder first (KrArcObserver::moveIntoPlace brings it to its place)
    bool unpack(QString archive, const QString& type, const QString& password, const QString& dest, KrArcObserver *observer );
    // pack an archive to destination directory
    // Panero: the names are in the folder @p source. extraProps["Existing"]: "add" or
    // "replace" for an archive that is there; without it the new one gets a free name.
    bool pack(QStringList fileNames, QString type, const QString& dest, qulonglong count, QMap<QString, QString> extraProps, KrArcObserver *observer,
              const QString &source, qulonglong bytes = 0);
    // test an archive
    bool test(const QString& archive, const QString& type, const QString& password, KrArcObserver *observer, qulonglong count = 0L);
    // returns `true` if the right unpacker exist in the system
    static bool arcSupported(QString type);
    // return the list of supported packers
    static QStringList supportedPackers();
    /// Panero: the configured packer list; detected and stored if not configured yet
    /// (e.g. when the first-run configuration was skipped or settings were imported)
    static QStringList configuredPackers();
    /// Panero: only characters every program understands in a zip's password
    static bool plainPassword(const QString &password);
    // returns `true` if the url is an archive (ie: tar:/home/test/file.tar.bz2)
    static bool isArchive(const QUrl &url);
    // used to determine the type of the archive
    QString getType(bool &encrypted, QString fileName, const QString& mime, bool check7zEncrypted = true);
    /// The ending of an archive's name without the dot: "tar.gz", "zip"; empty without one
    static QString nameEnding(const QString &name);
    // queries the password from the user
    static QString getPassword(const QString& path);
    // detects the archive type
    void checkIf7zIsEncrypted(bool &, QString) override;
    // returns the registered protocol associated with the mimetype
    QString registeredProtocol(const QString& mimetype);
    // clear the cache of handled protocols
    static void clearProtocolCache();

private:
    //! checks if a returned status ("exit code") of an archiving-related process is OK
    static bool checkStatus(const QString& type, int exitCode);

    //! the list of archive mimetypes that are openable by the krarc protocol
    QSet<QString> krarcArchiveMimetypes;

    //! the cache of handled protocols
    static QMap<QString, QString>* slaveMap;
};

#endif
