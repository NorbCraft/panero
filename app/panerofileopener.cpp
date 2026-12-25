/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofileopener.h"

#include "Dialogs/paneromessage.h"
#include "FileSystem/paneroslowpaths.h"
#include "ImageViewer/paneroimageviewer.h"
#include "ToolKit/panerotypeactions.h"
#include "ToolKit/panerowinopen.h"
#include "Tools/panerotools.h"
#include "defaults.h"
#include "krglobal.h"
#include "paneroviewercontroller.h"

#include <KConfigGroup>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>
#include <KProcess>
#include <KSharedConfig>
#include <KShell>

#include <QDesktopServices>
#include <QFileInfo>

namespace
{
using Type = PaneroTypeActions::Type;

bool openTool(const QString &tool, const QUrl &url, const QString &position = QString())
{
    if (!PaneroTools::self()->available().contains(tool))
        return false;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: open %s %s at=%s", qPrintable(tool), qPrintable(url.fileName()), qPrintable(position.isEmpty() ? QStringLiteral("-") : position));
    if (!PaneroTools::self()->open(tool, {url.toString()}, position, QString()))
        PaneroMessage::error(krMainWindow, PaneroTools::self()->lastError());
    return true;
}

/// Photos, PDF or the Player, when the file is theirs.
bool openOwnTool(const QUrl &url, bool edit)
{
    const QString name = url.fileName();
    if (!url.isLocalFile()) {
        // the tools read local files; the program that Enter uses can fetch it
        const Type type = PaneroTypeActions::typeOfName(name, false);
        if (type != Type::Pdf && type != Type::Video && type != Type::Audio && !PaneroImageViewer::supportsPath(name))
            return false;
        if (!PaneroWinOpen::open(url, krMainWindow))
            (new KIO::OpenUrlJob(url))->start();
        return true;
    }
    const QString path = url.toLocalFile();
    if (PaneroImageViewer::supportsPath(path)) {
        PaneroViewerController *viewer = PaneroViewerController::open({path}, 0);
        QObject::connect(viewer, &PaneroViewerController::showInManager, viewer, [](const QString &photo, const QSet<QString> &marks) {
            PaneroViewerController::reveal(photo, marks, PaneroViewerController::Where::NewTab);
        });
        if (edit)
            viewer->window()->beginEditWhenReady();
        return true;
    }
    switch (PaneroTypeActions::typeOfName(name, false)) {
    case Type::Pdf:
        return openTool(QStringLiteral("pdf"), url);
    case Type::Video:
    case Type::Audio:
        return openTool(QStringLiteral("player"), url);
    default:
        return false;
    }
}

/// A folder, or a file the user may not read: said here, before a window opens.
bool cannotOpen(const QUrl &url, bool edit)
{
    if (!url.isValid() || url.isEmpty())
        return true;
    if (!url.isLocalFile() || PaneroSlowPaths::isSlowPath(url.toLocalFile()))
        return false; // Panero Text says it when the file arrives
    const QFileInfo info(url.toLocalFile());
    if (info.isDir()) {
        PaneroMessage::error(krMainWindow, edit ? i18n("You cannot edit a folder") : i18n("“%1” is a folder.", url.fileName()));
        return true;
    }
    if (info.exists() && !info.isFile()) {
        // reading a pipe waits until another program writes into it
        PaneroMessage::error(krMainWindow, i18n("“%1” is a pipe or a device, not a file that can be shown.", url.fileName()));
        return true;
    }
    if (info.exists() && !info.isReadable()) {
        PaneroMessage::error(krMainWindow, edit ? i18n("No permissions to edit this file.") : i18n("No permissions to view this file."));
        return true;
    }
    return false;
}

void openText(const QUrl &url, const QString &position)
{
    // Panero Text is a plugin; a build without it leaves the file to the desktop's program
    if (!openTool(QStringLiteral("text"), url, position))
        QDesktopServices::openUrl(url);
}
}

bool PaneroFileOpener::builtInEditor()
{
    const QString editor = KConfigGroup(krConfig, "General").readEntry("Editor", _Editor);
    return editor.isEmpty() || editor == QLatin1String("internal editor");
}

void PaneroFileOpener::view(const QUrl &url, As as)
{
    if (cannotOpen(url, false))
        return;
    if (as == As::Suitable && openOwnTool(url, false))
        return;
    openText(url, as == As::Bytes ? QStringLiteral("bytes") : as == As::Text ? QStringLiteral("text") : QString());
}

void PaneroFileOpener::edit(const QUrl &url)
{
    if (cannotOpen(url, true))
        return;
    if (!builtInEditor()) {
        const QString editor = KConfigGroup(krConfig, "General").readEntry("Editor", _Editor);
        const QStringList arguments = KShell::splitArgs(editor, KShell::TildeExpand);
        if (arguments.isEmpty()) {
            PaneroMessage::error(krMainWindow, i18nc("Arg is a string containing the bad quoting.", "Bad quoting in editor command:\n%1", editor));
            return;
        }
        KProcess process;
        // a local file as a path: not every editor knows addresses
        process << arguments << url.toDisplayString(QUrl::PreferLocalFile);
        if (!process.startDetached())
            PaneroMessage::error(krMainWindow, i18n("Can not open \"%1\"", editor));
        return;
    }
    if (!openOwnTool(url, true))
        openText(url, QString());
}
