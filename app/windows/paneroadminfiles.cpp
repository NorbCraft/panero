/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroadminfiles.h"

#include "paneroaccess.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>

#include <KLocalizedString>

#include <windows.h>
// (after windows.h)
#include <shellapi.h>
#include <shlobj.h>

#include <thread>

using PaneroAdminFiles::Step;

namespace
{
constexpr int LookMs = 300; ///< needed() is asked in the GUI thread
constexpr HRESULT UserCancelled = HRESULT(0x80270000L); ///< COPYENGINE_E_USER_CANCELLED

QString native(const QString &path)
{
    return QDir::toNativeSeparators(QDir::cleanPath(path));
}

QString folderOf(const QString &path)
{
    return QFileInfo(path).absolutePath();
}

/// Windows' objects, released at the end of the block.
template<class T>
class Held
{
public:
    Held() = default;
    ~Held()
    {
        if (m_object)
            m_object->Release();
    }
    T **put() { return &m_object; }
    T *get() const { return m_object; }
    T *operator->() const { return m_object; }

private:
    Q_DISABLE_COPY(Held)
    T *m_object = nullptr;
};

QString pathOf(IShellItem *item)
{
    LPWSTR text = nullptr;
    if (!item || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &text)))
        return QString();
    const QString path = QDir::fromNativeSeparators(QString::fromWCharArray(text));
    CoTaskMemFree(text);
    return path;
}

QString key(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

bool isCancelled(HRESULT result)
{
    return result == UserCancelled || result == HRESULT_FROM_WIN32(ERROR_CANCELLED) || result == E_ABORT;
}

/// Hears from Windows what became of each item.
class Listener : public IFileOperationProgressSink
{
public:
    Listener(const QVector<Step> &steps, PaneroAdminFiles::Progress *progress)
        : m_progress(progress)
    {
        for (const Step &step : steps) {
            if (step.kind != Step::NewFolder)
                m_steps.insert(key(step.path), step);
        }
    }
    virtual ~Listener() = default;

    HRESULT failed = S_OK; ///< the first item that was not done
    bool stopped = false; ///< the user stopped it, and Windows was told
    QVector<Step> back;

    // it lives on run()'s stack
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **object) override
    {
        if (!object)
            return E_POINTER;
        if (IsEqualIID(id, __uuidof(IUnknown)) || IsEqualIID(id, __uuidof(IFileOperationProgressSink))) {
            *object = static_cast<IFileOperationProgressSink *>(this);
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT total, UINT done) override
    {
        if (m_progress && total)
            m_progress->percent = int(quint64(done) * 100 / total);
        return next();
    }

    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem *, IShellItem *, LPCWSTR) override { return next(); }
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem *, IShellItem *, LPCWSTR) override { return next(); }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem *, LPCWSTR) override { return next(); }
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem *, LPCWSTR) override { return next(); }
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags, IShellItem *item) override
    {
        const auto step = m_steps.constFind(key(pathOf(item)));
        // what the Recycle Bin cannot take stays where it is
        if (step != m_steps.constEnd() && step->kind == Step::Trash && !(flags & TSF_DELETE_RECYCLE_IF_POSSIBLE))
            return E_FAIL;
        return next();
    }

    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem *item, IShellItem *, LPCWSTR, HRESULT result, IShellItem *made) override
    {
        return note(item, result, made);
    }
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem *item, IShellItem *, LPCWSTR, HRESULT result, IShellItem *made) override
    {
        return note(item, result, made);
    }
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem *item, LPCWSTR, HRESULT result, IShellItem *made) override
    {
        return note(item, result, made);
    }
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem *item, HRESULT result, IShellItem *made) override
    {
        return note(item, result, made);
    }
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem *, LPCWSTR, LPCWSTR, DWORD, HRESULT result, IShellItem *made) override
    {
        if (FAILED(result))
            fail(result);
        else if (!pathOf(made).isEmpty())
            back.prepend(Step{Step::Trash, pathOf(made), QString(), QString()});
        return S_OK;
    }

private:
    HRESULT next()
    {
        if (!m_progress || !m_progress->stop)
            return S_OK;
        stopped = true; // (Windows does not always say so at the end)
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    }
    void fail(HRESULT result)
    {
        if (SUCCEEDED(failed))
            failed = result;
    }
    /// One item is done; those inside a folder are named, too, and are no steps.
    HRESULT note(IShellItem *item, HRESULT result, IShellItem *made)
    {
        if (FAILED(result)) {
            fail(result);
            return S_OK;
        }
        const auto step = m_steps.constFind(key(pathOf(item)));
        const QString now = pathOf(made);
        // (Windows does not always say where in the Recycle Bin an item went: Undo looks there)
        if (step == m_steps.constEnd() || (now.isEmpty() && step->kind != Step::Trash))
            return S_OK;
        const QString name = QFileInfo(step->path).fileName();
        switch (step->kind) {
        case Step::Copy:
            back.prepend(Step{Step::Trash, now, QString(), QString()});
            break;
        case Step::Move:
        case Step::Trash:
            back.prepend(Step{Step::Move, now, folderOf(step->path), name});
            break;
        case Step::Rename:
            back.prepend(Step{Step::Rename, now, QString(), name});
            break;
        case Step::NewFolder:
        case Step::Delete:
            break;
        }
        return S_OK;
    }

    QHash<QString, Step> m_steps; ///< by their item
    PaneroAdminFiles::Progress *m_progress;
};

HRESULT itemFor(const QString &path, Held<IShellItem> *item)
{
    return SHCreateItemFromParsingName(native(path).toStdWString().c_str(), nullptr, IID_PPV_ARGS(item->put()));
}

HRESULT add(IFileOperation *operation, const Step &step)
{
    Held<IShellItem> item;
    HRESULT result = itemFor(step.path, &item);
    if (FAILED(result))
        return result;
    const std::wstring text = step.name.toStdWString();
    const LPCWSTR name = text.empty() ? nullptr : text.c_str();
    switch (step.kind) {
    case Step::Copy:
    case Step::Move: {
        Held<IShellItem> folder;
        result = itemFor(step.folder, &folder);
        if (FAILED(result))
            return result;
        return step.kind == Step::Copy ? operation->CopyItem(item.get(), folder.get(), name, nullptr)
                                       : operation->MoveItem(item.get(), folder.get(), name, nullptr);
    }
    case Step::Rename:
        return operation->RenameItem(item.get(), name, nullptr);
    case Step::NewFolder:
        return operation->NewItem(item.get(), FILE_ATTRIBUTE_DIRECTORY, name, nullptr, nullptr);
    case Step::Trash:
    case Step::Delete:
        return operation->DeleteItem(item.get(), nullptr);
    }
    return E_INVALIDARG;
}

/// Each step can be undone by naming its item: nothing was there before that got replaced or
/// got the new files added.
bool canGoBack(const QVector<Step> &steps)
{
    for (const Step &step : steps) {
        if (step.kind == Step::Delete)
            return false;
        if (step.kind != Step::Copy && step.kind != Step::Move)
            continue;
        const QString name = step.name.isEmpty() ? QFileInfo(step.path).fileName() : step.name;
        if (QFileInfo::exists(QDir(step.folder).filePath(name)))
            return false;
    }
    return true;
}
}

bool PaneroAdminFiles::isHere(const QString &path)
{
    const QString place = native(path);
    if (place.size() < 2 || place.at(1) != QLatin1Char(':'))
        return false;
    const std::wstring root = (place.left(2) + QLatin1Char('\\')).toStdWString();
    const UINT type = GetDriveTypeW(root.c_str());
    return type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK;
}

bool PaneroAdminFiles::needed(const QVector<Step> &steps)
{
    QElapsedTimer clock;
    clock.start();
    QHash<QString, bool> folders; // many steps go to one folder
    const auto closed = [&folders](const QString &folder, bool forFolder) {
        const QString place = key(folder) + (forFolder ? QLatin1String("|folder") : QLatin1String("|file"));
        const auto known = folders.constFind(place);
        if (known != folders.constEnd())
            return *known;
        const bool no = isHere(folder) && QFileInfo(folder).isDir() && !PaneroAccess::mayAdd(folder, forFolder);
        folders.insert(place, no);
        return no;
    };
    const auto fixed = [](const QString &path) {
        return isHere(path) && !PaneroAccess::mayRemove(path);
    };
    for (const Step &step : steps) {
        if (clock.elapsed() > LookMs)
            break;
        // (what comes from a share is not looked at, it may be dead: a file or a folder)
        const bool here = isHere(step.path);
        const bool isFolder = here && QFileInfo(step.path).isDir();
        bool no = false;
        switch (step.kind) {
        case Step::Copy:
        case Step::Move:
            no = closed(step.folder, isFolder) && (here || closed(step.folder, true));
            no = no || (step.kind == Step::Move && fixed(step.path));
            break;
        case Step::Rename:
            no = fixed(step.path) || closed(folderOf(step.path), isFolder);
            break;
        case Step::NewFolder:
            no = closed(step.path, true);
            break;
        case Step::Trash:
        case Step::Delete:
            no = fixed(step.path);
            break;
        }
        if (no)
            return true;
    }
    return false;
}

PaneroAdminFiles::Result PaneroAdminFiles::run(const QVector<Step> &steps, bool replace, quintptr window, Progress *progress)
{
    Result result;
    if (steps.isEmpty())
        return result;
    const HRESULT began = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (began == RPC_E_CHANGED_MODE) { // this thread was set up in another way for something else
        std::thread([&]() { result = run(steps, replace, window, progress); }).join();
        return result;
    }
    HRESULT done = began;
    bool stopped = false;
    if (SUCCEEDED(began)) {
        Listener listener(steps, progress);
        const bool canBack = canGoBack(steps);
        // Panero shows the progress; Windows asks (replace, in use) and names its errors
        DWORD flags = FOF_SILENT | FOF_NOCONFIRMMKDIR | FOFX_SHOWELEVATIONPROMPT;
        if (needed(steps))
            flags |= FOFX_REQUIREELEVATION; // at once "Do you want to allow…", no other question before it
        for (const Step &step : steps) {
            if (step.kind == Step::Trash)
                flags |= FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION;
            else if (step.kind == Step::Delete || replace)
                flags |= FOF_NOCONFIRMATION; // Panero asked
        }
        Held<IFileOperation> operation;
        done = CoCreateInstance(__uuidof(FileOperation), nullptr, CLSCTX_ALL, IID_PPV_ARGS(operation.put()));
        DWORD cookie = 0;
        if (SUCCEEDED(done))
            done = operation->SetOperationFlags(flags);
        if (SUCCEEDED(done) && window)
            done = operation->SetOwnerWindow(reinterpret_cast<HWND>(window));
        if (SUCCEEDED(done))
            done = operation->Advise(&listener, &cookie);
        for (int i = 0; SUCCEEDED(done) && i < steps.size(); ++i)
            done = add(operation.get(), steps.at(i));
        if (SUCCEEDED(done)) {
            done = operation->PerformOperations();
            BOOL aborted = FALSE;
            stopped = listener.stopped || (SUCCEEDED(operation->GetAnyOperationsAborted(&aborted)) && aborted);
        }
        if (cookie)
            operation->Unadvise(cookie);
        if (SUCCEEDED(done) && !stopped)
            done = listener.failed;
        if (canBack && listener.back.size() == steps.size())
            result.back = listener.back;
    }
    if (SUCCEEDED(began))
        CoUninitialize();
    result.stopped = stopped || isCancelled(done);
    if (FAILED(done) && !result.stopped) {
        qWarning("Panero: Windows' file operation ended with 0x%08lx", static_cast<unsigned long>(done));
        result.error = HRESULT_FACILITY(done) == FACILITY_WIN32 ? qt_error_string(HRESULT_CODE(done))
                                                                 : i18n("Windows did not do it (error %1).", QStringLiteral("0x%1").arg(quint32(done), 8, 16, QLatin1Char('0')));
    }
    return result;
}
