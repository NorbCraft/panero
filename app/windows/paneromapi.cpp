/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromapi.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QThread>

#include <memory>
#include <string>
#include <vector>

#include <windows.h>

namespace
{
// Simple MAPI's structures for names in any language (not in every mapi.h)
struct FileDesc {
    ULONG reserved;
    ULONG flags;
    ULONG position;
    PWSTR path;
    PWSTR name;
    PVOID type;
};

struct Message {
    ULONG reserved;
    PWSTR subject;
    PWSTR text;
    PWSTR type;
    PWSTR received;
    PWSTR conversation;
    ULONG flags;
    PVOID originator;
    ULONG recipientCount;
    PVOID recipients;
    ULONG fileCount;
    FileDesc *files;
};

const ULONG LogonUi = 0x1; // MAPI_LOGON_UI
const ULONG Dialog = 0x8; // MAPI_DIALOG: the user writes and sends it
const ULONG Success = 0;
const ULONG UserAbort = 1;
const ULONG Failure = 2;

using SendMail = ULONG(WINAPI *)(ULONG_PTR session, ULONG_PTR window, Message *message, ULONG flags, ULONG reserved);

ULONG call(const QString &subject, const QStringList &files)
{
    const HMODULE library = LoadLibraryExW(L"mapi32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    // (through void *: the compiler warns of a cast between function types)
    const auto sendMail = library ? reinterpret_cast<SendMail>(reinterpret_cast<void *>(GetProcAddress(library, "MAPISendMailW"))) : nullptr;
    if (!sendMail)
        return Failure;
    std::wstring title = subject.toStdWString();
    std::vector<std::wstring> texts;
    for (const QString &file : files) {
        texts.push_back(QDir::toNativeSeparators(file).toStdWString());
        texts.push_back(QFileInfo(file).fileName().toStdWString());
    }
    std::vector<FileDesc> attachments;
    for (size_t i = 0; i < texts.size(); i += 2) {
        FileDesc one{};
        one.position = ULONG(-1); // attached, not inside the text
        one.path = &texts[i][0];
        one.name = &texts[i + 1][0];
        attachments.push_back(one);
    }
    Message message{};
    message.subject = &title[0];
    message.fileCount = ULONG(attachments.size());
    message.files = attachments.data();
    // (the library stays: a mail program may have threads of its own in it)
    return sendMail(0, 0, &message, LogonUi | Dialog, 0);
}
}

QString PaneroMapi::program()
{
    // the user's choice, else the computer's
    for (const char *root : {"HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE"}) {
        const QSettings clients(QLatin1String(root) + QStringLiteral("\\Software\\Clients\\Mail"), QSettings::NativeFormat);
        const QString name = clients.value(QStringLiteral(".")).toString();
        if (!name.isEmpty())
            return name;
    }
    return QString();
}

void PaneroMapi::send(const QString &subject, const QStringList &files, const std::function<void(int)> &failed)
{
    const auto result = std::make_shared<ULONG>(Success);
    QThread *thread = QThread::create([subject, files, result]() { *result = call(subject, files); });
    QObject::connect(thread, &QThread::finished, qApp, [thread, result, failed]() {
        thread->deleteLater();
        if (*result != Success && *result != UserAbort)
            failed(int(*result));
    });
    thread->start();
}
