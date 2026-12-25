/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophonewpd.h"

#include <QFileInfo>
#include <QSet>

#include <atomic>
#include <memory>
#include <vector>

#include <qt_windows.h>

#include <initguid.h> // the names below are made here: MinGW has no library with them
#include <propsys.h> // (PROPERTYKEY, for the next)
#include <propkeydef.h>

#include <portabledevice.h>
#include <portabledeviceapi.h>
#include <portabledevicetypes.h>
#include <propvarutil.h>

using Result = PaneroPhone::Result;

namespace
{
/// Holds one COM object.
template<class T>
class Com
{
public:
    Com() = default;
    explicit Com(T *object)
        : m_object(object)
    {
    }
    ~Com() { reset(); }
    Com(const Com &) = delete;
    Com &operator=(const Com &) = delete;
    T *operator->() const { return m_object; }
    T *get() const { return m_object; }
    explicit operator bool() const { return m_object; }
    T **out()
    {
        reset();
        return &m_object;
    }
    void **outVoid() { return reinterpret_cast<void **>(out()); }
    void reset()
    {
        if (m_object)
            m_object->Release();
        m_object = nullptr;
    }

private:
    T *m_object = nullptr;
};

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

/// A text that COM allocated.
QString taken(wchar_t *text)
{
    const QString copy = text ? QString::fromWCharArray(text) : QString();
    CoTaskMemFree(text);
    return copy;
}

/// What an answer of Windows means. Phones and drivers use many numbers for one thing.
Result resultOf(HRESULT answer)
{
    if (SUCCEEDED(answer))
        return Result::Done;
    switch (HRESULT_CODE(answer)) {
    case ERROR_CANCELLED:
    case ERROR_OPERATION_ABORTED:
        return Result::Cancelled;
    case ERROR_DEVICE_NOT_CONNECTED:
    case ERROR_NOT_READY:
    case ERROR_GEN_FAILURE:
    case ERROR_NO_SUCH_DEVICE:
    case ERROR_DEVICE_REMOVED:
    case ERROR_SEM_TIMEOUT:
    case ERROR_TIMEOUT:
    case ERROR_BAD_COMMAND:
        return Result::Gone;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_NOT_FOUND:
        return Result::NotFound;
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS:
        return Result::Exists;
    case ERROR_ACCESS_DENIED:
    case ERROR_WRITE_PROTECT:
    case ERROR_DIR_NOT_EMPTY:
        return Result::Denied;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
        return Result::Full;
    case ERROR_NOT_SUPPORTED:
    case ERROR_INVALID_FUNCTION:
        return Result::Unsupported;
    default:
        break;
    }
    if (answer == E_WPD_DEVICE_NOT_OPEN || answer == E_WPD_DEVICE_IS_HUNG)
        return Result::Gone;
    if (answer == E_NOTIMPL)
        return Result::Unsupported;
    if (answer == HRESULT(STG_E_MEDIUMFULL))
        return Result::Full;
    return Result::Failed;
}

const PROPERTYKEY *const entryKeys[] = {&WPD_OBJECT_ID,           &WPD_OBJECT_PARENT_ID,    &WPD_OBJECT_NAME,
                                        &WPD_OBJECT_ORIGINAL_FILE_NAME, &WPD_OBJECT_CONTENT_TYPE, &WPD_OBJECT_SIZE,
                                        &WPD_OBJECT_DATE_MODIFIED, &WPD_OBJECT_DATE_CREATED,  &WPD_FUNCTIONAL_OBJECT_CATEGORY,
                                        &WPD_STORAGE_CAPACITY,     &WPD_STORAGE_FREE_SPACE_IN_BYTES};

QString textOf(IPortableDeviceValues *values, const PROPERTYKEY &key)
{
    wchar_t *text = nullptr;
    return SUCCEEDED(values->GetStringValue(key, &text)) ? taken(text) : QString();
}

QDateTime dateOf(IPortableDeviceValues *values, const PROPERTYKEY &key)
{
    PROPVARIANT value;
    PropVariantInit(&value);
    QDateTime date;
    if (SUCCEEDED(values->GetValue(key, &value))) {
        SYSTEMTIME time;
        if (value.vt == VT_DATE && VariantTimeToSystemTime(value.date, &time))
            date = QDateTime(QDate(time.wYear, time.wMonth, time.wDay), QTime(time.wHour, time.wMinute, time.wSecond));
    }
    PropVariantClear(&value);
    return date;
}

/// A file, a folder or a storage; false for what is none (contacts, calendars).
bool entryOf(IPortableDeviceValues *values, PaneroPhoneEntry *entry)
{
    entry->id = textOf(values, WPD_OBJECT_ID);
    GUID type = {};
    values->GetGuidValue(WPD_OBJECT_CONTENT_TYPE, &type);
    if (entry->id.isEmpty())
        return false;
    if (IsEqualGUID(type, WPD_CONTENT_TYPE_FUNCTIONAL_OBJECT)) {
        GUID category = {};
        values->GetGuidValue(WPD_FUNCTIONAL_OBJECT_CATEGORY, &category);
        if (!IsEqualGUID(category, WPD_FUNCTIONAL_CATEGORY_STORAGE))
            return false;
        entry->folder = true;
        entry->name = textOf(values, WPD_OBJECT_NAME);
        ULONGLONG bytes = 0;
        if (SUCCEEDED(values->GetUnsignedLargeIntegerValue(WPD_STORAGE_CAPACITY, &bytes)))
            entry->capacity = qint64(bytes);
        if (SUCCEEDED(values->GetUnsignedLargeIntegerValue(WPD_STORAGE_FREE_SPACE_IN_BYTES, &bytes)))
            entry->free = qint64(bytes);
        return true;
    }
    entry->folder = IsEqualGUID(type, WPD_CONTENT_TYPE_FOLDER);
    entry->name = textOf(values, WPD_OBJECT_ORIGINAL_FILE_NAME);
    if (entry->name.isEmpty())
        entry->name = textOf(values, WPD_OBJECT_NAME);
    ULONGLONG size = 0;
    if (!entry->folder && SUCCEEDED(values->GetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE, &size)))
        entry->size = qint64(size);
    entry->modified = dateOf(values, WPD_OBJECT_DATE_MODIFIED);
    if (!entry->modified.isValid())
        entry->modified = dateOf(values, WPD_OBJECT_DATE_CREATED);
    return !entry->name.isEmpty();
}

/// Gets the entries of a folder in larger pieces, on a thread of Windows.
class Bulk : public IPortableDevicePropertiesBulkCallback
{
public:
    Bulk()
        : m_more(CreateEventW(nullptr, FALSE, FALSE, nullptr))
    {
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **object) override
    {
        if (!object)
            return E_POINTER;
        if (!IsEqualIID(id, __uuidof(IUnknown)) && !IsEqualIID(id, __uuidof(IPortableDevicePropertiesBulkCallback))) {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        *object = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_count; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --m_count;
        if (left == 0)
            delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE OnStart(REFGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnProgress(REFGUID, IPortableDeviceValuesCollection *results) override
    {
        QVector<PaneroPhoneEntry> found;
        DWORD count = 0;
        if (results)
            results->GetCount(&count);
        for (DWORD i = 0; i < count; ++i) {
            Com<IPortableDeviceValues> values;
            PaneroPhoneEntry entry;
            if (SUCCEEDED(results->GetAt(i, values.out())) && entryOf(values.get(), &entry))
                found.append(entry);
        }
        EnterCriticalSection(&m_lock.section);
        m_found += found;
        const bool stopped = m_stopped;
        LeaveCriticalSection(&m_lock.section);
        SetEvent(m_more);
        return stopped ? E_ABORT : S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnEnd(REFGUID, HRESULT status) override
    {
        EnterCriticalSection(&m_lock.section);
        m_ended = true;
        m_status = status;
        LeaveCriticalSection(&m_lock.section);
        SetEvent(m_more);
        return S_OK;
    }

    /// Waits for a few entries, or the end; false when there is nothing for @p ms.
    bool wait(DWORD ms) { return WaitForSingleObject(m_more, ms) == WAIT_OBJECT_0; }
    QVector<PaneroPhoneEntry> take(bool *ended, HRESULT *status)
    {
        EnterCriticalSection(&m_lock.section);
        QVector<PaneroPhoneEntry> found;
        found.swap(m_found);
        *ended = m_ended;
        *status = m_status;
        LeaveCriticalSection(&m_lock.section);
        return found;
    }
    void stop()
    {
        EnterCriticalSection(&m_lock.section);
        m_stopped = true;
        LeaveCriticalSection(&m_lock.section);
    }

private:
    virtual ~Bulk() { CloseHandle(m_more); }
    struct Lock {
        Lock() { InitializeCriticalSection(&section); }
        ~Lock() { DeleteCriticalSection(&section); }
        CRITICAL_SECTION section;
    } m_lock;
    std::atomic<ULONG> m_count{1};
    HANDLE m_more;
    QVector<PaneroPhoneEntry> m_found;
    bool m_ended = false;
    bool m_stopped = false;
    HRESULT m_status = S_OK;
};

class Device : public PaneroPhone
{
public:
    ~Device() override
    {
        if (m_device)
            m_device->Close();
    }

    Result open(const QString &id)
    {
        Com<IPortableDeviceValues> client;
        HRESULT answer = CoCreateInstance(__uuidof(PortableDeviceValues), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPortableDeviceValues), client.outVoid());
        if (FAILED(answer))
            return Result::Unsupported; // (Windows without its media features, "N")
        client->SetStringValue(WPD_CLIENT_NAME, L"Panero");
        client->SetUnsignedIntegerValue(WPD_CLIENT_MAJOR_VERSION, 1);
        client->SetUnsignedIntegerValue(WPD_CLIENT_MINOR_VERSION, 0);
        client->SetUnsignedIntegerValue(WPD_CLIENT_REVISION, 0);
        client->SetUnsignedIntegerValue(WPD_CLIENT_SECURITY_QUALITY_OF_SERVICE, SECURITY_IMPERSONATION);
        for (const DWORD access : {DWORD(GENERIC_READ | GENERIC_WRITE), DWORD(GENERIC_READ)}) {
            client->SetUnsignedIntegerValue(WPD_CLIENT_DESIRED_ACCESS, access);
            answer = CoCreateInstance(__uuidof(PortableDeviceFTM), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPortableDevice), m_device.outVoid());
            if (FAILED(answer))
                return Result::Unsupported;
            answer = m_device->Open(wide(id), client.get());
            if (answer != E_ACCESSDENIED)
                break;
        }
        if (SUCCEEDED(answer))
            answer = m_device->Content(m_content.out());
        if (SUCCEEDED(answer))
            answer = m_content->Properties(m_properties.out());
        if (SUCCEEDED(answer))
            answer = m_content->Transfer(m_resources.out());
        if (SUCCEEDED(answer))
            answer = CoCreateInstance(__uuidof(PortableDeviceKeyCollection), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPortableDeviceKeyCollection),
                                      m_keys.outVoid());
        if (FAILED(answer)) {
            const Result result = resultOf(answer);
            return result == Result::Failed ? Result::Locked : result;
        }
        for (const PROPERTYKEY *key : entryKeys)
            m_keys->Add(*key);
        m_properties->QueryInterface(__uuidof(IPortableDevicePropertiesBulk), m_bulk.outVoid()); // (not every driver has it)
        return Result::Done;
    }

    Result list(const QString &folder, const Found &found) override
    {
        const bool top = folder.isEmpty();
        const QString id = top ? QString::fromWCharArray(WPD_DEVICE_OBJECT_ID) : folder;
        int storages = 0;
        const Found counted = [&storages, &found, top](const QVector<PaneroPhoneEntry> &entries) {
            QVector<PaneroPhoneEntry> shown;
            for (const PaneroPhoneEntry &entry : entries) {
                // (an iPhone's and a phone's top holds other things, too)
                if (!top || entry.capacity >= 0 || entry.folder)
                    shown.append(entry);
            }
            storages += shown.size();
            return shown.isEmpty() || found(shown);
        };
        bool known = false;
        Result result = top ? Result::Unsupported : listAtOnce(id, counted, &known);
        if (!known)
            result = listOneByOne(id, counted);
        return top && result == Result::Done && storages == 0 ? Result::Locked : result;
    }

    Result facts(const QString &id, PaneroPhoneEntry *entry) override
    {
        Com<IPortableDeviceValues> values;
        const HRESULT answer = m_properties->GetValues(wide(id), m_keys.get(), values.out());
        if (FAILED(answer))
            return resultOf(answer);
        return entryOf(values.get(), entry) ? Result::Done : Result::NotFound;
    }

    Result read(const QString &id, const Take &take) override
    {
        Com<IStream> stream;
        DWORD best = 0;
        HRESULT answer = m_resources->GetStream(wide(id), WPD_RESOURCE_DEFAULT, STGM_READ, &best, stream.out());
        if (FAILED(answer))
            return resultOf(answer);
        QByteArray buffer(int(qBound<DWORD>(64 * 1024, best, 4 * 1024 * 1024)), Qt::Uninitialized);
        for (;;) {
            ULONG got = 0;
            answer = stream->Read(buffer.data(), ULONG(buffer.size()), &got);
            if (FAILED(answer))
                return resultOf(answer);
            if (got == 0)
                return Result::Done;
            if (!take(QByteArray::fromRawData(buffer.constData(), int(got)))) {
                m_resources->Cancel();
                return Result::Cancelled;
            }
        }
    }

    Result write(const QString &folder, const QString &name, qint64 size, const QDateTime &modified, const Next &next, QString *id) override
    {
        Com<IPortableDeviceValues> values;
        HRESULT answer = described(folder, name, contentTypeOf(name), values);
        if (FAILED(answer))
            return resultOf(answer);
        values->SetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE, ULONGLONG(size));
        if (modified.isValid()) {
            const QDate date = modified.date();
            const QTime time = modified.time();
            SYSTEMTIME then = {};
            then.wYear = WORD(date.year());
            then.wMonth = WORD(date.month());
            then.wDay = WORD(date.day());
            then.wHour = WORD(time.hour());
            then.wMinute = WORD(time.minute());
            then.wSecond = WORD(time.second());
            PROPVARIANT value;
            PropVariantInit(&value);
            value.vt = VT_DATE;
            if (SystemTimeToVariantTime(&then, &value.date))
                values->SetValue(WPD_OBJECT_DATE_MODIFIED, &value);
        }
        Com<IStream> stream;
        DWORD best = 0;
        answer = m_content->CreateObjectWithPropertiesAndData(values.get(), stream.out(), &best, nullptr);
        if (FAILED(answer))
            return resultOf(answer);
        const int most = int(qBound<DWORD>(64 * 1024, best, 4 * 1024 * 1024));
        Com<IPortableDeviceDataStream> file;
        stream->QueryInterface(__uuidof(IPortableDeviceDataStream), file.outVoid());
        QByteArray piece;
        qint64 sent = 0;
        for (;;) {
            piece.clear();
            if (!next(&piece)) {
                if (file)
                    file->Cancel();
                return Result::Cancelled;
            }
            if (piece.isEmpty())
                break;
            for (int at = 0; at < piece.size();) {
                ULONG written = 0;
                answer = stream->Write(piece.constData() + at, ULONG(qMin(most, piece.size() - at)), &written);
                if (FAILED(answer) || written == 0) {
                    if (file)
                        file->Cancel();
                    return FAILED(answer) ? resultOf(answer) : Result::Failed;
                }
                at += int(written);
                sent += written;
            }
        }
        if (sent != size) { // the file changed while it was read
            if (file)
                file->Cancel();
            return Result::Failed;
        }
        answer = stream->Commit(STGC_DEFAULT);
        wchar_t *made = nullptr;
        if (file && SUCCEEDED(file->GetObjectID(&made)))
            *id = taken(made);
        if (FAILED(answer))
            return resultOf(answer);
        return id->isEmpty() ? Result::Failed : Result::Done;
    }

    Result makeFolder(const QString &folder, const QString &name, QString *id) override
    {
        Com<IPortableDeviceValues> values;
        HRESULT answer = described(folder, name, WPD_CONTENT_TYPE_FOLDER, values);
        wchar_t *made = nullptr;
        if (SUCCEEDED(answer))
            answer = m_content->CreateObjectWithPropertiesOnly(values.get(), &made);
        *id = taken(made);
        return resultOf(answer);
    }

    Result remove(const QString &id) override
    {
        Com<IPortableDevicePropVariantCollection> ids;
        HRESULT answer = CoCreateInstance(__uuidof(PortableDevicePropVariantCollection), nullptr, CLSCTX_INPROC_SERVER,
                                          __uuidof(IPortableDevicePropVariantCollection), ids.outVoid());
        if (FAILED(answer))
            return resultOf(answer);
        PROPVARIANT value;
        PropVariantInit(&value);
        value.vt = VT_LPWSTR;
        value.pwszVal = const_cast<wchar_t *>(wide(id)); // (Add() copies it)
        answer = ids->Add(&value);
        // One after the other: S_FALSE is "not all of them"
        Com<IPortableDevicePropVariantCollection> answers;
        if (SUCCEEDED(answer))
            answer = m_content->Delete(PORTABLE_DEVICE_DELETE_NO_RECURSION, ids.get(), answers.out());
        if (answer == S_FALSE) {
            PROPVARIANT why;
            PropVariantInit(&why);
            Result result = Result::Failed;
            if (answers && SUCCEEDED(answers->GetAt(0, &why)) && why.vt == VT_ERROR)
                result = resultOf(why.scode);
            PropVariantClear(&why);
            return result == Result::Done ? Result::Failed : result;
        }
        return resultOf(answer);
    }

    Result rename(const QString &id, const QString &name) override
    {
        Com<IPortableDeviceValues> values;
        HRESULT answer = CoCreateInstance(__uuidof(PortableDeviceValues), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPortableDeviceValues), values.outVoid());
        if (FAILED(answer))
            return resultOf(answer);
        values->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, wide(name));
        Com<IPortableDeviceValues> answers;
        answer = m_properties->SetValues(wide(id), values.get(), answers.out());
        if (FAILED(answer))
            return resultOf(answer);
        if (answer == S_FALSE || answers) {
            HRESULT why = S_OK;
            if (answers && SUCCEEDED(answers->GetErrorValue(WPD_OBJECT_ORIGINAL_FILE_NAME, &why)) && FAILED(why))
                return resultOf(why) == Result::Failed ? Result::Unsupported : resultOf(why);
        }
        PaneroPhoneEntry entry; // (some phones say yes and do nothing)
        const Result now = facts(id, &entry);
        return now == Result::Done && entry.name != name ? Result::Unsupported : now;
    }

private:
    static const GUID &contentTypeOf(const QString &name)
    {
        // Cameras' programs on the phone look for photos by it
        const QString suffix = QFileInfo(name).suffix().toLower();
        static const QSet<QString> images = {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"), QStringLiteral("bmp"),
                                             QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("webp"), QStringLiteral("heic")};
        static const QSet<QString> videos = {QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("avi"), QStringLiteral("mkv"), QStringLiteral("3gp"),
                                             QStringLiteral("webm")};
        static const QSet<QString> audio = {QStringLiteral("mp3"), QStringLiteral("m4a"), QStringLiteral("wav"), QStringLiteral("ogg"), QStringLiteral("flac"),
                                            QStringLiteral("opus")};
        return images.contains(suffix) ? WPD_CONTENT_TYPE_IMAGE
            : videos.contains(suffix)  ? WPD_CONTENT_TYPE_VIDEO
            : audio.contains(suffix)   ? WPD_CONTENT_TYPE_AUDIO
                                       : WPD_CONTENT_TYPE_GENERIC_FILE;
    }

    static HRESULT described(const QString &folder, const QString &name, const GUID &type, Com<IPortableDeviceValues> &values)
    {
        const HRESULT answer =
            CoCreateInstance(__uuidof(PortableDeviceValues), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPortableDeviceValues), values.outVoid());
        if (FAILED(answer))
            return answer;
        values->SetStringValue(WPD_OBJECT_PARENT_ID, wide(folder));
        values->SetStringValue(WPD_OBJECT_NAME, wide(name));
        values->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, wide(name));
        values->SetGuidValue(WPD_OBJECT_CONTENT_TYPE, type);
        return S_OK;
    }

    /// Everything in the folder with one question; a Camera folder of 2,000 photos takes
    /// seconds then, and a minute one by one. @p known: the phone can do it.
    Result listAtOnce(const QString &folder, const Found &found, bool *known)
    {
        if (!m_bulk)
            return Result::Unsupported;
        Bulk *waiting = new Bulk;
        const Com<IPortableDevicePropertiesBulkCallback> owner(waiting);
        GUID context = {};
        HRESULT answer = m_bulk->QueueGetValuesByObjectFormat(WPD_OBJECT_FORMAT_ALL, wide(folder), 1, m_keys.get(), waiting, &context);
        if (SUCCEEDED(answer))
            answer = m_bulk->Start(context);
        if (FAILED(answer))
            return Result::Unsupported;
        bool any = false;
        for (;;) {
            if (!waiting->wait(30000)) { // nothing for half a minute: the phone hangs
                waiting->stop();
                m_bulk->Cancel(context);
                *known = true;
                return Result::Gone;
            }
            bool ended = false;
            HRESULT status = S_OK;
            QVector<PaneroPhoneEntry> entries = waiting->take(&ended, &status);
            // (the folder itself comes along)
            for (int i = entries.size() - 1; i >= 0; --i) {
                if (entries.at(i).id == folder)
                    entries.remove(i);
            }
            any = any || !entries.isEmpty();
            if (!entries.isEmpty() && !found(entries)) {
                waiting->stop();
                m_bulk->Cancel(context);
                *known = true;
                return Result::Cancelled;
            }
            if (ended) {
                // a driver that refuses this only now is asked one by one; so is one that finds nothing
                *known = any || resultOf(status) == Result::Gone;
                return resultOf(status);
            }
        }
    }

    Result listOneByOne(const QString &folder, const Found &found)
    {
        Com<IEnumPortableDeviceObjectIDs> ids;
        HRESULT answer = m_content->EnumObjects(0, wide(folder), nullptr, ids.out());
        if (FAILED(answer))
            return resultOf(answer);
        for (;;) {
            constexpr ULONG Pieces = 32;
            wchar_t *names[Pieces] = {};
            ULONG got = 0;
            answer = ids->Next(Pieces, names, &got);
            if (FAILED(answer))
                return resultOf(answer);
            QVector<PaneroPhoneEntry> entries;
            Result result = Result::Done;
            for (ULONG i = 0; i < got; ++i) {
                PaneroPhoneEntry entry;
                const QString id = taken(names[i]);
                if (result == Result::Gone)
                    continue;
                const Result one = facts(id, &entry);
                if (one == Result::Done)
                    entries.append(entry);
                else if (one == Result::Gone)
                    result = one; // (one that went meanwhile is left out)
            }
            if (result != Result::Done)
                return result;
            if (!entries.isEmpty() && !found(entries))
                return Result::Cancelled;
            if (answer != S_OK || got == 0)
                return Result::Done;
        }
    }

    Com<IPortableDevice> m_device;
    Com<IPortableDeviceContent> m_content;
    Com<IPortableDeviceProperties> m_properties;
    Com<IPortableDevicePropertiesBulk> m_bulk;
    Com<IPortableDeviceResources> m_resources;
    Com<IPortableDeviceKeyCollection> m_keys;
};

using NameOf = HRESULT (STDMETHODCALLTYPE IPortableDeviceManager::*)(LPCWSTR, WCHAR *, DWORD *);

QString nameOf(IPortableDeviceManager *manager, const wchar_t *id, NameOf ask)
{
    DWORD length = 0;
    (manager->*ask)(id, nullptr, &length);
    if (length == 0 || length > 4096)
        return QString();
    std::vector<wchar_t> text(size_t(length) + 1);
    if (FAILED((manager->*ask)(id, text.data(), &length)))
        return QString();
    return QString::fromWCharArray(text.data()).trimmed();
}
}

namespace PaneroPhoneWpd
{
ComReady::ComReady()
    : m_ours(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
{
}

ComReady::~ComReady()
{
    if (m_ours)
        CoUninitialize();
}

QVector<Phone> phones()
{
    const ComReady com;
    QVector<Phone> found;
    Com<IPortableDeviceManager> manager;
    if (FAILED(CoCreateInstance(__uuidof(PortableDeviceManager), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IPortableDeviceManager), manager.outVoid())))
        return found;
    manager->RefreshDeviceList();
    DWORD count = 0;
    if (FAILED(manager->GetDevices(nullptr, &count)) || count == 0)
        return found;
    std::vector<wchar_t *> ids(count);
    if (FAILED(manager->GetDevices(ids.data(), &count)))
        return found;
    QSet<QString> names;
    for (DWORD i = 0; i < count; ++i) {
        const QString id = taken(ids[i]);
        // USB sticks and card readers are in this list, too: they have a letter
        if (id.contains(QLatin1String("wpdbusenum"), Qt::CaseInsensitive))
            continue;
        QString name = nameOf(manager.get(), wide(id), &IPortableDeviceManager::GetDeviceFriendlyName);
        if (name.isEmpty())
            name = nameOf(manager.get(), wide(id), &IPortableDeviceManager::GetDeviceDescription);
        if (name.isEmpty())
            name = QStringLiteral("Phone");
        name.replace(QLatin1Char('/'), QChar(0x2044));
        const QString own = name;
        for (int n = 2; names.contains(name); ++n)
            name = QStringLiteral("%1 (%2)").arg(own).arg(n);
        names.insert(name);
        found.append(Phone{id, name});
    }
    return found;
}

std::unique_ptr<PaneroPhone> open(const QString &id, PaneroPhone::Result *result)
{
    std::unique_ptr<Device> device(new Device);
    *result = device->open(id);
    if (*result != Result::Done)
        return nullptr;
    return std::unique_ptr<PaneroPhone>(device.release());
}
}
