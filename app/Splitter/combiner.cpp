/*
    SPDX-FileCopyrightText: 2003 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "combiner.h"
#include "../JobMan/paneroaskuser.h"
#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"
#include "../FileSystem/filesystem.h"

// QtCore
#include <QFile>
#include <QFileInfo>
#include <QUuid>

#include <KI18n/KLocalizedString>
#include <KIOCore/KFileItem>
#include <KIO/FileCopyJob>
#include <KIO/Job>
#include <KIO/JobUiDelegate>
#include <KWidgetsAddons/KMessageBox>
#include <kio_version.h>
#include <utility>

//TODO: cache more than one byte array of data

Combiner::Combiner(QWidget* parent,  QUrl baseURLIn, QUrl destinationURLIn, bool unixNamingIn) :
        QProgressDialog(parent, Qt::WindowFlags()), baseURL(std::move(baseURLIn)), destinationURL(std::move(destinationURLIn)),
        hasValidSplitFile(false), fileCounter(0), permissions(-1), receivedSize(0),
        statJob(nullptr), combineReadJob(nullptr), combineWriteJob(nullptr), unixNaming(unixNamingIn)
{
    crcContext = new CRC32();

    splitFile = "";

    setMaximum(100);
    setAutoClose(false);    /* don't close or reset the dialog automatically */
    setAutoReset(false);
    setLabelText(i18n("Combining the parts…"));
    setWindowModality(Qt::WindowModal);

    firstFileIs000 = true; //start with this assumption, will set it to false as soon as .000 isn't found
}

Combiner::~Combiner()
{
    combineAbortJobs();
    removeUnfinished();
    delete crcContext;
}

void Combiner::combine()
{
    setWindowTitle(i18n("Combining…"));
    setLabelText(i18n("Combining the file %1…", baseURL.toDisplayString(QUrl::PreferLocalFile)));

    /* check whether the .crc file exists */
    splURL = baseURL.adjusted(QUrl::RemoveFilename);
    splURL.setPath(splURL.path() + baseURL.fileName() + ".crc");
    KFileItem file(splURL);
    //FIXME: works only for local files - use KIO::stat() instead
    file.refresh();

    if (!file.isReadable()) {
        int ret = PaneroMessage::questionYesNo(parentWidget(), i18n("The check file “%1” is missing\n"
                                             "Without it Panero cannot tell whether the parts are complete. Combine them anyway?",
                                             splURL.fileName()), {},
                                             KStandardGuiItem::cont(), KStandardGuiItem::cancel());

        if (ret == KMessageBox::No) {
            reject();
            return;
        }

        statDest();
    } else {
        permissions = file.permissions() | QFile::WriteUser;

        combineReadJob = KIO::get(splURL, KIO::NoReload, KIO::HideProgressInfo);

        connect(combineReadJob, &KIO::TransferJob::data, this, &Combiner::combineSplitFileDataReceived);
        connect(combineReadJob, &KIO::TransferJob::result, this, &Combiner::combineSplitFileFinished);
    }

    exec();
}

void Combiner::combineSplitFileDataReceived(KIO::Job *, const QByteArray &byteArray)
{
    splitFile += QString(byteArray);
}

void Combiner::combineSplitFileFinished(KJob *job)
{
    combineReadJob = nullptr;
    QString error;

    if (job->error())
        error = i18n("The check file “%1” cannot be read", splURL.fileName());
    else {
        splitFile.remove('\r');   // Windows compatibility
        QStringList splitFileContent = splitFile.split('\n');

        bool hasFileName = false, hasSize = false, hasCrc = false;

        for (int i = 0; i != splitFileContent.count(); i++) {
            int ndx = splitFileContent[i].indexOf('=');
            if (ndx == -1)
                continue;
            QString token = splitFileContent[i].left(ndx).trimmed();
            QString value = splitFileContent[i].mid(ndx + 1);

            if (token == "filename") {
                expectedFileName = value;
                hasFileName = true;
            } else if (token == "size") {
                //FIXME - don't use c functions !!!
                sscanf(value.trimmed().toLocal8Bit(), "%llu", &expectedSize);
                hasSize = true;
            }
            if (token == "crc32") {
                expectedCrcSum   = value.trimmed().rightJustified(8, '0');
                hasCrc = true;
            }
        }

        if (!hasFileName || !hasSize || !hasCrc)
            error = i18n("“%1” is not a check file", splURL.fileName());
        else
            hasValidSplitFile = true;
    }

    if (!error.isEmpty()) {
        int ret = PaneroMessage::questionYesNo(parentWidget(),
                                             error + QLatin1Char('\n') + i18n("Without it Panero cannot tell whether the parts are complete. Combine them anyway?"), {},
                                             KStandardGuiItem::cont(), KStandardGuiItem::cancel());
        if (ret == KMessageBox::No) {
            reject();
            return;
        }
    }

    statDest();
}

QString Combiner::nameFromCheckFile(const QString &value)
{
    QString name = value.trimmed();
    name = name.mid(name.lastIndexOf(QLatin1Char('/')) + 1);
    name = name.mid(name.lastIndexOf(QLatin1Char('\\')) + 1); // made on Windows
    return name == QLatin1String(".") || name == QLatin1String("..") ? QString() : name;
}

void Combiner::statDest()
{
    if (writeURL.isEmpty()) {
        writeURL = FileSystem::ensureTrailingSlash(destinationURL);
        // the check file may come from anywhere: its name is a name in this folder, never a
        // path out of it (review 1-12)
        const QString expected = nameFromCheckFile(expectedFileName);
        if (hasValidSplitFile && !expected.isEmpty())
            writeURL.setPath(writeURL.path() + expected);
        else if (unixNaming)
            writeURL.setPath(writeURL.path() + baseURL.fileName() + ".out");
        else
            writeURL.setPath(writeURL.path() + baseURL.fileName());
    }

    statJob = KIO::statDetails(writeURL, KIO::StatJob::DestinationSide, KIO::StatNoDetails, KIO::HideProgressInfo);
    connect(statJob, &KIO::StatJob::result, this, &Combiner::statDestResult);
}

void Combiner::statDestResult(KJob* job)
{
    statJob = nullptr;

    if (job->error()) {
        if (job->error() == KIO::ERR_DOES_NOT_EXIST) {
            openNextFile();
        } else {
            dynamic_cast<KIO::Job*>(job)->uiDelegate()->showErrorMessage();
            reject();
        }
    } else { // destination already exists
        // Panero (D-059 P3): Panero's question (Keep Both makes "name (1)")
        KIO::RenameDialog_Options mode = dynamic_cast<KIO::StatJob*>(job)->statResult().isDir() ?
            KIO::RenameDialog_DestIsDirectory : KIO::RenameDialog_Overwrite;
        QUrl renamed;
        switch (PaneroAskUser::askExists(this, writeURL, mode, &renamed)) {
        case KIO::Result_Overwrite:
            replace = true;
            openNextFile();
            break;
        case KIO::Result_Rename: {
            writeURL = renamed;
            statDest();
            break;
        }
        default:
            reject();
        }
    }
}

void Combiner::openNextFile()
{
    if (unixNaming) {
        if (readURL.isEmpty())
            readURL = baseURL;
        else {
            QString name = readURL.fileName();
            int pos = name.length() - 1;
            QChar ch;

            do {
                ch = name.at(pos).toLatin1() + 1;
                if (ch == QChar('Z' + 1))
                    ch = 'A';
                if (ch == QChar('z' + 1))
                    ch = 'a';
                name[ pos ] = ch;
                pos--;
            } while (pos >= 0 && ch.toUpper() == QChar('A'));
            readURL = readURL.adjusted(QUrl::RemoveFilename);
            readURL.setPath(readURL.path() + name);
        }
    } else {
        QString index("%1");        /* determining the filename */
        index = index.arg(fileCounter++).rightJustified(3, '0');
        readURL = baseURL.adjusted(QUrl::RemoveFilename);
        readURL.setPath(readURL.path() + baseURL.fileName() + '.' + index);
    }

    /* creating a read job */
    combineReadJob = KIO::get(readURL, KIO::NoReload, KIO::HideProgressInfo);

    connect(combineReadJob, &KIO::TransferJob::data, this, &Combiner::combineDataReceived);
    connect(combineReadJob, &KIO::TransferJob::result, this, &Combiner::combineReceiveFinished);
    if (hasValidSplitFile)
        connect(combineReadJob, SIGNAL(percent(KJob*,ulong)),
                this, SLOT(combineWritePercent(KJob*,ulong)));

}

void Combiner::combineDataReceived(KIO::Job *, const QByteArray &byteArray)
{
    if (byteArray.size() == 0)
        return;

    crcContext->update(reinterpret_cast<unsigned char *>(const_cast<char *>(byteArray.data())), byteArray.size());
    transferArray = QByteArray(byteArray.data(), byteArray.length());

    receivedSize += byteArray.size();

    if (combineWriteJob == nullptr)
        startWriting();

     // continue writing and suspend read job until received data is handed over to the write job
    combineReadJob->suspend();
    combineWriteJob->resume();
}

void Combiner::startWriting()
{
    // Under its name comes only what is complete: a file that is there stays until then, and
    // a damaged part leaves nothing that looks right (review 1-22)
    unfinishedURL = writeURL.adjusted(QUrl::RemoveFilename);
    unfinishedURL.setPath(unfinishedURL.path() + QStringLiteral(".panero-combine-") + QUuid::createUuid().toString(QUuid::Id128).left(12));
    combineWriteJob = KIO::put(unfinishedURL, permissions, KIO::HideProgressInfo | KIO::Overwrite);

    connect(combineWriteJob, &KIO::TransferJob::dataReq, this, &Combiner::combineDataSend);
    connect(combineWriteJob, &KIO::TransferJob::result, this, &Combiner::combineSendFinished);
}

void Combiner::moveIntoPlace()
{
    KIO::FileCopyJob *job = KIO::file_move(unfinishedURL, writeURL, -1, replace ? KIO::HideProgressInfo | KIO::Overwrite : KIO::HideProgressInfo);
    statJob = job;
    connect(job, &KJob::result, this, &Combiner::moveFinished);
}

void Combiner::moveFinished(KJob *job)
{
    statJob = nullptr;
    if (job->error()) {
        PaneroMessage::error(parentWidget(), job->errorString());
        reject();
        return;
    }
    unfinishedURL.clear();
    accept();
}

void Combiner::removeUnfinished()
{
    if (unfinishedURL.isEmpty())
        return;
    if (unfinishedURL.isLocalFile()) { // KIO writes a local file as ".part" first
        QFile::remove(unfinishedURL.toLocalFile());
        QFile::remove(unfinishedURL.toLocalFile() + QStringLiteral(".part"));
    } else {
        KIO::file_delete(unfinishedURL, KIO::HideProgressInfo)->setUiDelegate(nullptr);
    }
    unfinishedURL.clear();
}

void Combiner::combineReceiveFinished(KJob *job)
{
    combineReadJob = nullptr;   /* KIO automatically deletes the object after Finished signal */
    if (job->error()) {
        if (job->error() == KIO::ERR_DOES_NOT_EXIST) {
            if (fileCounter == 1) { // .000 file doesn't exist but .001 is still a valid first file
                firstFileIs000 = false;
                openNextFile();
            }
            else if (!firstFileIs000 && fileCounter == 2) { // neither .000 nor .001 exist
                combineAbortJobs();
                PaneroMessage::error(nullptr, i18n("Cannot open the first split file of %1.",
                                           baseURL.toDisplayString(QUrl::PreferLocalFile)));
                reject();
            } else { // we've received the last file
                if (!combineWriteJob)
                    startWriting(); // every part was empty
                // write out the remaining part of the file
                combineWriteJob->resume();

                if (hasValidSplitFile) {
                    QString crcResult = QString("%1").arg(crcContext->result(), 0, 16).toUpper().trimmed()
                                        .rightJustified(8, '0');

                    if (receivedSize != expectedSize)
                        error = receivedSize < expectedSize ? i18n("It is smaller than the original: a part is missing or cut off.")
                                                            : i18n("It is larger than the original: a part is damaged or belongs to another file.");
                    else if (crcResult != expectedCrcSum.toUpper().trimmed())
                        error = i18n("Its checksum is not the one of the original: a part is damaged.");
                }
            }
        } else {
            combineAbortJobs();
            dynamic_cast<KIO::Job*>(job)->uiDelegate()->showErrorMessage();
            reject();
        }
    } else
        openNextFile();
}

void Combiner::combineDataSend(KIO::Job *, QByteArray &byteArray)
{
    byteArray = transferArray;
    transferArray = QByteArray();

    if (combineReadJob) {
        // continue reading and suspend write job until data is available
        combineReadJob->resume();
        combineWriteJob->suspend();
    }
}

void Combiner::combineSendFinished(KJob *job)
{
    combineWriteJob = nullptr;  /* KIO automatically deletes the object after Finished signal */

    if (job->error()) {   /* any error occurred? */
        combineAbortJobs();
        dynamic_cast<KIO::Job*>(job)->uiDelegate()->showErrorMessage();
        reject();
    } else if (!error.isEmpty()) { // the check file says that it is not right
        combineAbortJobs();
        PaneroPopup popup(parentWidget(), PaneroPopup::Warning, i18n("“%1” is damaged", writeURL.fileName()), error);
        popup.addButton(i18n("Don't Keep It"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("Keep Anyway"), QIcon(), 1, PaneroPopup::Primary);
        popup.setDefaultResult(2);
        if (popup.run() == 1)
            moveIntoPlace();
        else
            reject(); // removeUnfinished()
    } else
        moveIntoPlace();
}

void Combiner::combineAbortJobs()
{
    if (statJob)
        statJob->kill(KJob::Quietly);
    if (combineReadJob)
        combineReadJob->kill(KJob::Quietly);
    if (combineWriteJob)
        combineWriteJob->kill(KJob::Quietly);

    statJob = combineReadJob = combineWriteJob = nullptr;
}

void Combiner::combineWritePercent(KJob *, unsigned long)
{
    auto percent = static_cast<int>(((static_cast<long double>(receivedSize) / expectedSize) * 100.) + 0.5);
    setValue(percent);
}

