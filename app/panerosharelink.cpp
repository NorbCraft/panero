/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosharelink.h"

#include "Cloud/panerocloud.h"
#include "Cloud/panerocloudutils.h"
#include "Cloud/panerooffline.h"
#include "Cloud/panerorclone.h"
#include "Dialogs/paneropopup.h"
#include "Dialogs/paneropopupparts.h"
#include "ToolKit/panerotoolchrome.h"
#include "krglobal.h"

#include <KLocalizedString>

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFileInfo>
#include <QMainWindow>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QUrl>

#include <cstdio>

namespace PaneroShareLink
{
namespace
{
void trace(const QString &text)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: share link %s\n", qPrintable(text));
}

/// The backend of the mounted drive that holds @p localPath ("onedrive", "drive" …).
QString backendOf(const QString &localPath, QString *remote, QString *relative)
{
    if (localPath.isEmpty() || !PaneroOffline::instance()->cloudPath(localPath, remote, relative))
        return QString();
    const QList<PaneroCloud::Entry> entries = PaneroCloud::instance()->entries();
    for (const PaneroCloud::Entry &entry : entries) {
        if (entry.isRclone() && entry.rcloneRemote == *remote)
            return entry.rcloneType;
    }
    return QString();
}

Kind kindOfBackend(const QString &backend)
{
    if (backend == QLatin1String("onedrive") || backend == QLatin1String("dropbox"))
        return Kind::WithExpiry;
    if (backend == QLatin1String("drive"))
        return Kind::Plain;
    // the window tests use a stand-in drive (an rclone alias of a local folder)
    if (!backend.isEmpty() && qEnvironmentVariable("PANERO_SHARE_LINK_TEST") == backend)
        return Kind::WithExpiry;
    return Kind::None;
}

/// One notice over the panels for the links (the busy line, then the result).
PaneroNotice *notice()
{
    static QPointer<PaneroNotice> shared;
    auto *main = qobject_cast<QMainWindow *>(krMainWindow);
    if (!shared && main && main->centralWidget()) {
        shared = new PaneroNotice(main->centralWidget(), main);
        shared->setObjectName(QStringLiteral("paneroShareLinkNotice"));
    }
    return shared;
}

QString expiryText(const QString &expire)
{
    if (expire == QLatin1String("1d"))
        return i18n("expires in 1 day");
    if (expire == QLatin1String("7d"))
        return i18n("expires in 7 days");
    if (expire == QLatin1String("30d"))
        return i18n("expires in 30 days");
    return QString();
}

void make(QWidget *window, const QString &localPath, const QString &remote, const QString &relative, const QString &expire);

/// The service did not make the link: says why; a refused expiry offers the link without one.
void failed(QWidget *window, const QString &localPath, const QString &remote, const QString &relative, const QString &expire,
            const QString &why)
{
    const QString name = QFileInfo(localPath).fileName();
    if (!expire.isEmpty()) {
        PaneroPopup popup(window, PaneroPopup::Question, i18n("No link with an expiry for “%1”", name),
                          i18n("The service did not make a link that expires. Some plans (OneDrive and Dropbox "
                               "without a subscription) make only links without an expiry."));
        popup.setDetails(why);
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("Copy a Link Without Expiry"), QIcon(), 1, PaneroPopup::Primary);
        if (popup.run() == 1)
            make(window, localPath, remote, relative, QString());
        return;
    }
    PaneroPopup popup(window, PaneroPopup::Error, i18n("No share link for “%1”", name),
                      i18n("The service did not make a link. Nothing was copied."));
    popup.setDetails(why);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.run();
}

void make(QWidget *window, const QString &localPath, const QString &remote, const QString &relative, const QString &expire)
{
    const QString name = QFileInfo(localPath).fileName();
    QStringList args{QStringLiteral("link"), remote + QLatin1Char(':') + relative};
    if (!expire.isEmpty())
        args << QStringLiteral("--expire") << expire;
    trace(QStringLiteral("make expire=%1").arg(expire.isEmpty() ? QStringLiteral("none") : expire));
    QPointer<PaneroNotice> busy = notice();
    if (busy)
        busy->showBusy(i18n("Making a share link for “%1”…", name));

    auto *process = new QProcess;
    PaneroRclone::prepare(*process, args);
    // a service that does not answer: stopped after a minute
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    QObject::connect(limit, &QTimer::timeout, process, [process]() { process->kill(); });
    QPointer<QWidget> owner(window);
    // after the process ended, or when it could not start (then finished() never comes)
    const auto ended = [process, limit, owner, busy, localPath, remote, relative, expire](int code, QProcess::ExitStatus status) {
                         const bool timedOut = status == QProcess::CrashExit && !limit->isActive();
                         limit->stop();
                         const QString out = QString::fromUtf8(process->readAllStandardOutput());
                         const QString err = QString::fromUtf8(process->readAllStandardError());
                         process->deleteLater();
                         if (busy)
                             busy->dismiss();
                         // the first line that is a web address; nothing else is taken
                         QString link;
                         const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                         for (const QString &line : lines) {
                             const QUrl url(line.trimmed(), QUrl::StrictMode);
                             if (url.isValid() && url.scheme() == QLatin1String("https") && !url.host().isEmpty()) {
                                 link = url.toString();
                                 break;
                             }
                         }
                         if (status != QProcess::NormalExit || code != 0 || link.isEmpty()) {
                             trace(QStringLiteral("failed code=%1 timeout=%2").arg(code).arg(timedOut ? 1 : 0));
                             const QString why = timedOut ? i18n("The service did not answer within a minute.")
                                                          : PaneroCloudUtils::rcloneErrorSummary(err);
                             failed(owner, localPath, remote, relative, expire, why);
                             return;
                         }
                         QApplication::clipboard()->setText(link);
                         trace(QStringLiteral("copied host=%1 chars=%2 expire=%3")
                                   .arg(QUrl(link).host())
                                   .arg(link.size())
                                   .arg(expire.isEmpty() ? QStringLiteral("none") : expire));
                         QString text = i18n("Link copied · anyone with the link can view");
                         if (!expire.isEmpty())
                             text += QStringLiteral(" · ") + expiryText(expire);
                         if (PaneroNotice *done = notice())
                             done->showMessage(text);
                     };
    QObject::connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), process, ended);
    QObject::connect(process, &QProcess::errorOccurred, process, [ended](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            ended(-1, QProcess::CrashExit);
    });
    limit->start(60000);
    process->start();
    process->closeWriteChannel();
}
}

Kind kind(const QString &localPath)
{
    QString remote, relative;
    return kindOfBackend(backendOf(localPath, &remote, &relative));
}

void copy(QWidget *window, const QString &localPath)
{
    QString remote, relative;
    const Kind what = kindOfBackend(backendOf(localPath, &remote, &relative));
    if (what == Kind::None)
        return;
    QString expire;
    if (what == Kind::WithExpiry) {
        const QFileInfo info(localPath);
        PaneroPopup popup(window, PaneroPopup::Question, i18n("Share “%1”", info.fileName()),
                          info.isDir() ? i18n("Panero copies a link to the clipboard. Anyone with the link can view the folder and its files.")
                                       : i18n("Panero copies a link to the clipboard. Anyone with the link can view the file."));
        auto *expiry = new QComboBox(&popup);
        expiry->setObjectName(QStringLiteral("shareLinkExpiry"));
        expiry->addItem(i18n("Never"), QString());
        expiry->addItem(i18n("In 1 day"), QStringLiteral("1d"));
        expiry->addItem(i18n("In 7 days"), QStringLiteral("7d"));
        expiry->addItem(i18n("In 30 days"), QStringLiteral("30d"));
        popup.addContent(PaneroPopupParts::form(&popup, {{i18n("Link expires"), expiry}}));
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("Copy Link"), QIcon(), 1, PaneroPopup::Primary);
        // the arrow keys choose the expiry at once; Enter still copies
        popup.setInitialFocus(expiry);
        trace(QStringLiteral("ask %1").arg(info.fileName()));
        if (popup.run() != 1) {
            trace(QStringLiteral("canceled"));
            return;
        }
        expire = expiry->currentData().toString();
    }
    make(window, localPath, remote, relative, expire);
}
}
