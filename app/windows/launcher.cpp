/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

/**
 * "Panero Photos", "Panero PDF", "Panero Player" and "Panero Text" as programs of their own:
 * Windows names a program under "Open with", in its settings and on the taskbar after its
 * file, so one panero.exe could only be "Panero" with one icon there. Each starts
 * `panero.exe --tool …` beside it with the same arguments, and ends.
 */
#include <windows.h>

#include <string>

#ifndef PANERO_TOOL
#error the tool (photos, pdf, player or text) is given by CMake
#endif

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int)
{
    std::wstring folder(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, &folder[0], DWORD(folder.size()));
        if (length == 0)
            return 1;
        if (length < folder.size()) {
            folder.resize(length);
            break;
        }
        folder.resize(folder.size() * 2);
    }
    folder.resize(folder.find_last_of(L'\\') + 1);
    const std::wstring program = folder + L"panero.exe";
    std::wstring command = L"\"" + program + L"\" --tool " PANERO_TOOL;
    if (arguments && *arguments)
        command += L" " + std::wstring(arguments);

    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &start, &process)) {
        const std::wstring text = L"Panero was not found beside this program:\n" + program + L"\n\nInstall Panero again.";
        MessageBoxW(nullptr, text.c_str(), L"Panero", MB_OK | MB_ICONERROR);
        return 1;
    }
    // its window may come to the front, as this one could
    AllowSetForegroundWindow(process.dwProcessId);
    ResumeThread(process.hThread);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}
