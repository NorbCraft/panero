/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroshowfolders.h"

#include "krglobal.h"
#include "krusader.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "paneroviewercontroller.h"
#include "FileSystem/paneropaths.h"
#include "GUI/panerodrivefilter.h"
#include "Panel/krpanel.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "Panel/PanelView/krview.h"
#include "Panel/PanelView/krviewitem.h"
#include "Tools/panerowindowfront.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QWindow>

#ifndef Q_OS_WIN
#include <KWindowSystem/KStartupInfo>
#include <KWindowSystem/KUserTimestamp>
#include <KWindowSystem/KWindowSystem>
#include <KWindowSystem/KX11Extras>

#include <unistd.h>
#endif

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// Puts the cursor on the first of @p items as soon as @p panel lists it (tried for a few
/// seconds) and marks them when they are several.
void selectWhenListed(QPointer<ListPanel> panel, const QList<QUrl> &items, int attempts)
{
    if (!panel)
        return;
    KrViewItem *first = panel->view->findItemByUrl(items.first());
    // (one that is gone meanwhile: the others are shown all the same)
    for (int i = 1; !first && attempts <= 0 && i < items.size(); ++i)
        first = panel->view->findItemByUrl(items.at(i));
    if (first) {
        panel->view->setCurrentKrViewItem(first);
        if (items.size() > 1)
            panel->view->setSelectionUrls(items);
        panel->view->widget()->setFocus();
        if (tracing()) {
            fprintf(stderr, "ui: filemanager1 current=%s\n", qPrintable(first->name()));
            fprintf(stderr, "ui: filemanager1 marked %u\n", panel->view->numSelected());
        }
        return;
    }
    if (attempts > 0)
        QTimer::singleShot(100, panel, [panel, items, attempts]() { selectWhenListed(panel, items, attempts - 1); });
}
}

QUrl PaneroShowFolders::toUrl(const QString &text)
{
#ifdef Q_OS_WIN
    // Explorer writes the drive C: as "C:\", with quotation marks: the program gets C:"
    QString path = text;
    path.remove(QLatin1Char('"'));
    return PaneroPaths::fromText(path, PaneroPaths::startFolder()).adjusted(QUrl::StripTrailingSlash);
#else
    return PaneroDriveFilter::urlFromDesktop(text, QDir::currentPath(), QStringLiteral("/run/user/%1/gvfs").arg(getuid()));
#endif
}

void PaneroShowFolders::raise(const QString &startupId)
{
    QWidget *window = krMainWindow;
    if (!window)
        return;
    bool x11 = false;
#ifndef Q_OS_WIN
    x11 = QGuiApplication::platformName() == QLatin1String("xcb");
    // the token lets the window through focus-stealing prevention: the answer to a click
    if (x11 && !startupId.isEmpty() && window->windowHandle())
        KStartupInfo::setNewStartupId(window->windowHandle(), startupId.toUtf8()); // ends the launch feedback
    if (x11) {
        // dev.4 (owner): GNOME refuses to raise or activate a window whose last input is
        // older than the active window's and shows "Panero is ready" instead; callers
        // often send no startup id. Another application asked to show the folder (the
        // user's click there), so Panero takes the current X time as its user time first
        // (GNOME then lets the raise through) and asks to be activated as a task bar does.
        KUserTimestamp::updateUserTimestamp();
        KWindowSystem::setUserTime(window->winId(), long(KUserTimestamp::userTimestamp()));
    }
    if (x11) {
        window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
        window->show();
        window->raise();
        KX11Extras::forceActiveWindow(window->winId(), long(KUserTimestamp::userTimestamp()));
    }
#endif
    if (!x11)
        PaneroWindowFront::bring(window, startupId);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: filemanager1 raise %s\n", x11 ? "x11-force" : "activate");
}

void PaneroShowFolders::folder(const QUrl &folder, const QStringList &names)
{
    if (!MAIN_VIEW)
        return;
    PanelManager *manager = ACTIVE_MNG;
    int tab = manager->findTab(folder);
    if (tab < 0 && (tab = OTHER_MNG->findTab(folder)) >= 0)
        manager = OTHER_MNG;
    if (tab >= 0)
        manager->setActiveTab(tab);
    else
        manager->slotNewTab(folder);
    ListPanel *panel = manager->currentPanel()->gui;
    panel->slotFocusOnMe();
    if (tracing())
        fprintf(stderr, "ui: filemanager1 folder=%s tab=%s current=%s\n", qPrintable(folder.toDisplayString(QUrl::PreferLocalFile)),
                tab >= 0 ? "open" : "new", qPrintable(names.value(0)));
    if (names.isEmpty())
        return;
    // the cursor on the item once the folder is listed (a new tab reads it after this
    // call; an open tab may not list a file that came later: it is read again)
    QList<QUrl> items;
    bool missing = false;
    for (const QString &name : names) {
        QUrl item = folder;
        item.setPath(QDir::cleanPath(folder.path() + QLatin1Char('/') + name));
        missing = missing || !panel->view->findItemByUrl(item);
        items << item;
    }
    if (tab >= 0 && missing)
        panel->func->refresh();
    selectWhenListed(panel, items, 50);
}

void PaneroShowFolders::items(const QList<QUrl> &items)
{
    QList<QUrl> folders;
    QHash<QUrl, QStringList> names;
    for (const QUrl &item : items) {
        const QUrl url = item.adjusted(QUrl::StripTrailingSlash);
        const QUrl folder = url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
        if (!names.contains(folder))
            folders << folder;
        names[folder] << url.fileName();
    }
    for (const QUrl &one : qAsConst(folders))
        folder(one, names.value(one));
}

void PaneroShowFolders::show(const PaneroInstance::Launch &launch)
{
    if (launch.background || !MAIN_VIEW)
        return;
    if (!launch.left.isEmpty())
        LEFT_MNG->newTabs(launch.left);
    if (!launch.right.isEmpty())
        RIGHT_MNG->newTabs(launch.right);
    if (launch.fromTool && !launch.items.isEmpty()) {
        PaneroViewerController::reveal(launch.items.first(), QSet<QString>(launch.marks.constBegin(), launch.marks.constEnd()),
                                       PaneroViewerController::Where::NewTab);
    } else {
        QList<QUrl> files;
        for (const QString &item : launch.items) {
            const QUrl url = toUrl(item);
            // (a file on a server cannot be told from a folder without asking it)
            if (!url.isLocalFile() || !QFileInfo(url.toLocalFile()).isFile())
                folder(url);
            else
                files << url;
        }
        PaneroShowFolders::items(files);
    }
    raise(launch.token);
}
