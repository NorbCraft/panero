/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowinopen.h"

#ifdef Q_OS_WIN
#include "../Dialogs/paneropopup.h"

#include <KIO/FileCopyJob>
#include <KJobWidgets>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QTemporaryDir>
#include <QThread>
#include <QWidget>

#include <functional>
#include <memory>
#include <vector>

#include <windows.h>
// (after windows.h)
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

namespace
{
std::wstring native(const QString &path)
{
    return QDir::toNativeSeparators(path).toStdWString();
}

HWND handleOf(QWidget *window)
{
    return window ? reinterpret_cast<HWND>(window->window()->winId()) : nullptr;
}

/// A program may take its time to answer, and a question of Windows' waits for the user: not
/// in the GUI thread.
void inThread(const std::function<void()> &work)
{
    QThread *thread = QThread::create([work]() {
        const HRESULT began = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        work();
        if (SUCCEEDED(began))
            CoUninitialize();
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void start(const QString &path, HWND window)
{
    AllowSetForegroundWindow(ASFW_ANY); // a program that runs already comes to the front
    inThread([path, window]() {
        const std::wstring file = native(path);
        const std::wstring folder = native(QFileInfo(path).isDir() ? path : QFileInfo(path).absolutePath());
        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof info;
        info.fMask = SEE_MASK_NOASYNC; // this thread ends right after it
        info.hwnd = window;
        info.lpFile = file.c_str();
        info.lpDirectory = folder.c_str();
        info.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&info) && GetLastError() != ERROR_CANCELLED)
            qWarning("Panero: Windows could not open %s (error %lu)", qPrintable(QFileInfo(path).fileName()), GetLastError());
    });
}

void askProgram(const QString &path, HWND window, int flags)
{
    inThread([path, window, flags]() {
        const std::wstring file = native(path);
        OPENASINFO info{};
        info.pcszFile = file.c_str();
        info.oaifInFlags = OPEN_AS_INFO_FLAGS(flags);
        SHOpenWithDialog(window, &info);
    });
}

/// The archive that a file at @p url is in; empty: it is in none.
QString archiveOf(const QUrl &url)
{
    if (url.scheme() == QLatin1String("mtp") || !url.host().isEmpty())
        return QString();
    for (QString path = url.path(); path.size() > 1; path.truncate(path.lastIndexOf(QLatin1Char('/')))) {
        const QString file = path.startsWith(QLatin1Char('/')) && path.size() > 2 && path.at(2) == QLatin1Char(':') ? path.mid(1) : path;
        if (QFileInfo(file).isFile())
            return file;
    }
    return QString();
}

/// "This came from the internet", as a browser marks its downloads: Windows asks before it
/// starts such a program, and Office opens such a document protected.
void markOrigin(const QUrl &url, const QString &path)
{
    const QString mark = QStringLiteral(":Zone.Identifier");
    QByteArray zone;
    const QString archive = archiveOf(url);
    if (!archive.isEmpty()) {
        QFile source(archive + mark);
        if (source.open(QIODevice::ReadOnly))
            zone = source.read(4096);
    } else if (url.scheme() != QLatin1String("mtp")) {
        zone = "[ZoneTransfer]\r\nZoneId=3\r\n";
    }
    if (zone.isEmpty())
        return;
    QFile target(path + mark);
    if (target.open(QIODevice::WriteOnly))
        target.write(zone);
}

/// Fetches @p url and gives the copy's path to @p then. The copies go when Panero ends.
void fetch(const QUrl &url, QWidget *window, const std::function<void(const QString &)> &then)
{
    static std::vector<std::unique_ptr<QTemporaryDir>> folders;
    folders.emplace_back(new QTemporaryDir(QDir::tempPath() + QStringLiteral("/panero-open-XXXXXX")));
    const QString path = folders.back()->filePath(url.fileName());
    KIO::FileCopyJob *job = KIO::file_copy(url, QUrl::fromLocalFile(path), -1, KIO::Overwrite); // (it shows its progress)
    KJobWidgets::setWindow(job, window);
    job->setUiDelegate(nullptr);
    QPointer<QWidget> guard(window);
    QObject::connect(job, &KJob::result, qApp, [url, path, guard, then](KJob *done) {
        if (done->error() == KJob::KilledJobError)
            return;
        if (done->error()) {
            PaneroPopup popup(guard, PaneroPopup::Error, i18n("“%1” could not be opened", url.fileName()), done->errorString());
            popup.addButton(i18n("Close"), QIcon(), 1, PaneroPopup::Cancel);
            popup.run();
            return;
        }
        markOrigin(url, path);
        // a change would be lost with the copy
        SetFileAttributesW(native(path).c_str(), FILE_ATTRIBUTE_READONLY);
        then(path);
    });
}
}

bool PaneroWinOpen::open(const QUrl &url, QWidget *window)
{
    const HWND owner = handleOf(window);
    if (url.isLocalFile())
        start(url.toLocalFile(), owner);
    else
        fetch(url, window, [owner](const QString &path) { start(path, owner); });
    return true;
}

bool PaneroWinOpen::openWith(const QList<QUrl> &urls, QWidget *window)
{
    const HWND owner = handleOf(window);
    const auto ask = [owner](const QString &path) {
        askProgram(path, owner, OAIF_ALLOW_REGISTRATION | OAIF_EXEC);
    };
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            ask(url.toLocalFile());
        else
            fetch(url, window, ask);
    }
    return true;
}

bool PaneroWinOpen::chooseProgram(const QString &path, QWidget *window)
{
    askProgram(path, handleOf(window), OAIF_REGISTER_EXT | OAIF_FORCE_REGISTRATION);
    return true;
}

bool PaneroWinOpen::showProperties(const QString &path, QWidget *window)
{
    // (the window lives in this thread, beside Panero's own)
    return SHObjectProperties(handleOf(window), SHOP_FILEPATH, native(path).c_str(), nullptr);
}

QString PaneroWinOpen::programFor(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix();
    if (suffix.isEmpty())
        return QString();
    const std::wstring ending = (QLatin1Char('.') + suffix).toStdWString();
    wchar_t name[256];
    DWORD size = 256;
    // (without the flag Windows names its "Open with" window where it knows no program)
    if (FAILED(AssocQueryStringW(ASSOCF_INIT_IGNOREUNKNOWN, ASSOCSTR_FRIENDLYAPPNAME, ending.c_str(), nullptr, name, &size)))
        return QString();
    return QString::fromWCharArray(name);
}
#else
bool PaneroWinOpen::open(const QUrl &, QWidget *)
{
    return false;
}
bool PaneroWinOpen::openWith(const QList<QUrl> &, QWidget *)
{
    return false;
}
bool PaneroWinOpen::chooseProgram(const QString &, QWidget *)
{
    return false;
}
bool PaneroWinOpen::showProperties(const QString &, QWidget *)
{
    return false;
}
QString PaneroWinOpen::programFor(const QString &)
{
    return QString();
}
#endif
