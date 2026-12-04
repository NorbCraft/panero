/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloudfiles.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QThreadPool>

#include <algorithm>
#include <string>
#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>
#include <sddl.h>
#endif

namespace PaneroCloudFiles
{
bool isPlaceholder(quint32 attributes)
{
    return attributes != InvalidAttributes && (attributes & (AttrRecallOnDataAccess | AttrOffline));
}

State stateFromAttributes(quint32 attributes, bool isDir)
{
    if (attributes == InvalidAttributes)
        return State::NotCloud;
    if (isDir) {
        // a folder: its pin state (Explorer shows the folder's own state)
        if (attributes & AttrPinned)
            return State::Pinned;
        if (attributes & (AttrUnpinned | AttrRecallOnOpen | AttrRecallOnDataAccess | AttrOffline))
            return State::OnlineOnly;
        return State::Available;
    }
    if (isPlaceholder(attributes))
        return State::OnlineOnly; // also while an "Always keep" download is pending
    if (attributes & AttrPinned)
        return State::Pinned;
    return State::Available; // downloaded (also UNPINNED until the provider frees it)
}

bool entryIsLocal(quint32 attributes, bool isDir)
{
    if (attributes == InvalidAttributes)
        return false;
    if (isDir) // a folder whose listing is still in the cloud, or freed up
        return !(attributes & (AttrRecallOnOpen | AttrRecallOnDataAccess | AttrOffline));
    return !isPlaceholder(attributes);
}

State folderStateFromScan(quint32 folderAttributes, bool allLocal, bool complete)
{
    if (folderAttributes == InvalidAttributes)
        return State::NotCloud;
    if (folderAttributes & (AttrUnpinned | AttrRecallOnOpen | AttrRecallOnDataAccess | AttrOffline))
        return State::OnlineOnly; // known without looking inside
    if (!complete)
        return State::NotCloud; // not known (yet): no badge rather than a wrong tick
    if (!allLocal)
        return State::OnlineOnly; // Explorer: a cloud while anything inside is online-only
    return (folderAttributes & AttrPinned) ? State::Pinned : State::Available;
}

quint32 withPinState(quint32 attributes, Pin pin)
{
    const quint32 cleared = attributes & ~(AttrPinned | AttrUnpinned);
    switch (pin) {
    case Pin::AlwaysKeep:
        return cleared | AttrPinned;
    case Pin::FreeUp:
        return cleared | AttrUnpinned;
    case Pin::Clear:
        break;
    }
    return cleared;
}

bool isProviderOfflineItem(const QString &text, const QString &verb)
{
    QString t = text;
    const int tab = t.indexOf(QLatin1Char('\t'));
    if (tab >= 0)
        t.truncate(tab);
    t.remove(QLatin1Char('&'));
    t = t.simplified().toLower();
    while (t.endsWith(QLatin1Char('.')) || t.endsWith(QChar(0x2026)))
        t.chop(1);
    static const QStringList texts{QStringLiteral("always keep on this device"), QStringLiteral("free up space"),
                                   QStringLiteral("make available offline"), QStringLiteral("make online-only"),
                                   QStringLiteral("make online only"), QStringLiteral("available offline"),
                                   QStringLiteral("online-only"), QStringLiteral("online only")};
    if (texts.contains(t))
        return true;
    // canonical verbs; never the "pin to Start / Quick access / taskbar" ones
    const QString v = verb.trimmed().toLower();
    static const QStringList verbs{QStringLiteral("pinned"), QStringLiteral("unpinned"), QStringLiteral("alwayskeep"),
                                   QStringLiteral("alwayskeeponthisdevice"), QStringLiteral("freeupspace"),
                                   QStringLiteral("freespace"), QStringLiteral("makeavailableoffline"),
                                   QStringLiteral("makeonlineonly"), QStringLiteral("cloudfilespin"),
                                   QStringLiteral("cloudfilesunpin")};
    return verbs.contains(v);
}

QString providerFromId(const QString &id)
{
    const int bang = id.indexOf(QLatin1Char('!'));
    return bang < 0 ? id : id.left(bang);
}

namespace
{
void collectMountPoints(const QJsonValue &value, QStringList *out)
{
    if (value.isObject()) {
        const QJsonObject o = value.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) {
            if (it.key() == QLatin1String("mount_point_path") && it.value().isString()) {
                const QString p = it.value().toString().trimmed();
                if (!p.isEmpty() && !out->contains(p))
                    out->append(p);
            } else {
                collectMountPoints(it.value(), out);
            }
        }
    } else if (value.isArray()) {
        for (const QJsonValue &v : value.toArray())
            collectMountPoints(v, out);
    }
}

QString folderName(const QString &path)
{
    const QString p = normalizePath(path);
    const QString name = p.mid(p.lastIndexOf(QLatin1Char('/')) + 1);
    return name.isEmpty() ? p : name;
}

SyncRoot makeRoot(const QString &path, const QString &name, const QString &provider)
{
    SyncRoot r;
    r.path = path;
    r.name = name;
    r.provider = provider;
    return r;
}
} // namespace

QStringList parseGoogleDrivePreferences(const QByteArray &json)
{
    QStringList out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (doc.isObject())
        collectMountPoints(doc.object(), &out);
    else if (doc.isArray())
        collectMountPoints(doc.array(), &out);
    return out;
}

QList<SyncRoot> parseDropboxInfo(const QByteArray &json)
{
    QList<SyncRoot> out;
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    for (const char *kind : {"personal", "business"}) {
        const QString path = o.value(QLatin1String(kind)).toObject().value(QLatin1String("path")).toString();
        if (path.isEmpty())
            continue;
        SyncRoot r;
        r.path = normalizePath(path);
        r.provider = QStringLiteral("Dropbox");
        const QString folder = folderName(r.path);
        r.name = qstrcmp(kind, "personal") == 0 ? QStringLiteral("Dropbox")
                                               : (folder.contains(QLatin1Char('(')) ? folder : QStringLiteral("Dropbox (Business)"));
        out.append(r);
    }
    return out;
}

QString normalizePath(const QString &path)
{
    QString p = path.trimmed();
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (p.length() == 1 && p.at(0).isLetter())
        return p.toUpper() + QStringLiteral(":/");
    if (p.length() == 2 && p.at(1) == QLatin1Char(':'))
        return p.left(1).toUpper() + QStringLiteral(":/");
    if (p.length() == 3 && p.at(1) == QLatin1Char(':') && p.at(2) == QLatin1Char('/'))
        return p.left(1).toUpper() + QStringLiteral(":/");
    while (p.length() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    if (p.length() >= 2 && p.at(1) == QLatin1Char(':'))
        p[0] = p.at(0).toUpper();
    return p;
}

bool isInside(const QString &path, const QString &root)
{
    if (root.isEmpty())
        return false;
    const QString p = normalizePath(path);
    const QString r = normalizePath(root);
    if (p.compare(r, Qt::CaseInsensitive) == 0)
        return true;
    const QString prefix = r.endsWith(QLatin1Char('/')) ? r : r + QLatin1Char('/');
    return p.startsWith(prefix, Qt::CaseInsensitive);
}

QList<SyncRoot> mergeRoots(const QList<RegistryRoot> &registry, const QString &userSid,
                           const QHash<QString, QString> &environment, const QStringList &googleDrive,
                           const QList<SyncRoot> &dropbox)
{
    QList<SyncRoot> roots;
    auto add = [&roots](SyncRoot r) {
        r.path = normalizePath(r.path);
        if (r.path.isEmpty())
            return;
        for (const SyncRoot &have : roots) {
            if (have.path.compare(r.path, Qt::CaseInsensitive) == 0)
                return;
        }
        if (r.name.isEmpty())
            r.name = folderName(r.path);
        roots.append(r);
    };

    for (const RegistryRoot &reg : registry) {
        QStringList paths;
        if (!userSid.isEmpty())
            paths << reg.userRoots.value(userSid);
        else
            paths = reg.userRoots.values();
        for (const QString &path : paths) {
            if (path.isEmpty())
                continue;
            SyncRoot r;
            r.path = path;
            r.provider = providerFromId(reg.id);
            r.name = reg.displayName;
            if (r.name.isEmpty() && r.provider == QLatin1String("OneDrive"))
                r.name = reg.id.contains(QLatin1String("!Personal")) ? QStringLiteral("OneDrive - Personal") : folderName(path);
            add(r);
        }
    }
    const QString consumer = environment.value(QStringLiteral("OneDriveConsumer"));
    const QString commercial = environment.value(QStringLiteral("OneDriveCommercial"));
    if (!consumer.isEmpty())
        add(makeRoot(consumer, QStringLiteral("OneDrive - Personal"), QStringLiteral("OneDrive")));
    if (!commercial.isEmpty())
        add(makeRoot(commercial, folderName(normalizePath(commercial)), QStringLiteral("OneDrive")));
    const QString oneDrive = environment.value(QStringLiteral("OneDrive"));
    if (!oneDrive.isEmpty())
        add(makeRoot(oneDrive, QStringLiteral("OneDrive"), QStringLiteral("OneDrive")));
    for (const QString &g : googleDrive) {
        SyncRoot r;
        r.path = normalizePath(g);
        r.name = QStringLiteral("Google Drive");
        r.provider = QStringLiteral("GoogleDrive");
        r.virtualDrive = r.path.length() == 3; // the streaming drive letter
        add(r);
    }
    for (const SyncRoot &d : dropbox)
        add(d);
    std::stable_sort(roots.begin(), roots.end(), [](const SyncRoot &a, const SyncRoot &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return roots;
}

// ---------------------------------------------------------------------------
// runtime

namespace
{
QMutex s_mutex;
QList<SyncRoot> s_roots;
bool s_loaded = false;
QElapsedTimer s_age;
QHash<QString, QPair<quint32, qint64>> s_attributes;
QElapsedTimer s_clock;
// folder badges (Windows): the result of the background scan of each folder's content
struct FolderScan {
    bool allLocal = false;
    bool complete = false;
    bool pending = false;
    bool stale = false; ///< invalidate(): scanned again when next painted
    qint64 at = -1; ///< s_clock time of the result; -1: none yet
};
QHash<QString, FolderScan> s_folders;

#ifdef Q_OS_WIN
QString regString(HKEY key, const wchar_t *sub, const wchar_t *name)
{
    DWORD size = 0;
    if (RegGetValueW(key, sub, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS || size < 2)
        return QString();
    std::wstring buffer(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(key, sub, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, &buffer[0], &size) != ERROR_SUCCESS)
        return QString();
    return QString::fromWCharArray(buffer.c_str());
}

QString resolveIndirect(const QString &text)
{
    if (!text.startsWith(QLatin1Char('@')))
        return text;
    // "@C:\...\x.dll,-123": a string resource (shlwapi, loaded at run time)
    using LoadIndirect = HRESULT(WINAPI *)(PCWSTR, PWSTR, UINT, void **);
    static const auto load = reinterpret_cast<LoadIndirect>(
        reinterpret_cast<void *>(GetProcAddress(LoadLibraryW(L"shlwapi.dll"), "SHLoadIndirectString")));
    wchar_t out[512] = {};
    const std::wstring in = text.toStdWString();
    if (load && load(in.c_str(), out, 512, nullptr) == S_OK)
        return QString::fromWCharArray(out);
    return QString();
}

QList<RegistryRoot> readSyncRootManager(HKEY hive)
{
    QList<RegistryRoot> list;
    HKEY base = nullptr;
    if (RegOpenKeyExW(hive, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\SyncRootManager", 0, KEY_READ, &base) != ERROR_SUCCESS)
        return list;
    for (DWORD i = 0;; ++i) {
        wchar_t name[512];
        DWORD len = 512;
        if (RegEnumKeyExW(base, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        RegistryRoot r;
        r.id = QString::fromWCharArray(name, int(len));
        HKEY sub = nullptr;
        if (RegOpenKeyExW(base, name, 0, KEY_READ, &sub) != ERROR_SUCCESS)
            continue;
        r.displayName = resolveIndirect(regString(sub, nullptr, L"DisplayNameResource"));
        HKEY users = nullptr;
        if (RegOpenKeyExW(sub, L"UserSyncRoots", 0, KEY_READ, &users) == ERROR_SUCCESS) {
            for (DWORD j = 0;; ++j) {
                wchar_t valueName[256];
                DWORD valueLen = 256;
                wchar_t data[1024];
                DWORD dataSize = sizeof(data) - sizeof(wchar_t);
                DWORD type = 0;
                const LONG rc = RegEnumValueW(users, j, valueName, &valueLen, nullptr, &type, reinterpret_cast<BYTE *>(data), &dataSize);
                if (rc == ERROR_NO_MORE_ITEMS)
                    break;
                if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ))
                    continue;
                data[dataSize / sizeof(wchar_t)] = L'\0';
                r.userRoots.insert(QString::fromWCharArray(valueName, int(valueLen)), QString::fromWCharArray(data));
            }
            RegCloseKey(users);
        }
        RegCloseKey(sub);
        list.append(r);
    }
    RegCloseKey(base);
    return list;
}

QString currentUserSid()
{
    static QString sid;
    if (!sid.isEmpty())
        return sid;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return QString();
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray buffer(int(size), '\0');
    if (size && GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
        LPWSTR text = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid, &text)) {
            sid = QString::fromWCharArray(text);
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return sid;
}

bool driveExists(const QString &root)
{
    if (root.length() != 3)
        return QFileInfo::exists(root);
    const int letter = root.at(0).toUpper().unicode() - 'A';
    return letter >= 0 && letter < 26 && (GetLogicalDrives() & (1u << letter));
}

QList<SyncRoot> detectRoots()
{
    QList<RegistryRoot> registry = readSyncRootManager(HKEY_LOCAL_MACHINE);
    registry += readSyncRootManager(HKEY_CURRENT_USER);
    QHash<QString, QString> env;
    for (const char *name : {"OneDrive", "OneDriveConsumer", "OneDriveCommercial"}) {
        const QString v = qEnvironmentVariable(name);
        if (!v.isEmpty())
            env.insert(QLatin1String(name), v);
    }
    QStringList google = parseGoogleDrivePreferences(
        regString(HKEY_CURRENT_USER, L"Software\\Google\\DriveFS", L"PerAccountPreferences").toUtf8());
    if (google.isEmpty()) {
        const QString def = regString(HKEY_CURRENT_USER, L"Software\\Google\\DriveFS", L"DefaultMountPoint");
        const QString machine = regString(HKEY_LOCAL_MACHINE, L"Software\\Google\\DriveFS", L"DefaultMountPoint");
        if (!def.isEmpty())
            google << def;
        else if (!machine.isEmpty())
            google << machine;
    }
    QList<SyncRoot> dropbox;
    for (const char *var : {"LOCALAPPDATA", "APPDATA"}) {
        QFile info(qEnvironmentVariable(var) + QStringLiteral("/Dropbox/info.json"));
        if (dropbox.isEmpty() && info.open(QIODevice::ReadOnly))
            dropbox = parseDropboxInfo(info.readAll());
    }
    QList<SyncRoot> roots;
    // only folders that exist (a signed-out account leaves its registry key behind)
    for (const SyncRoot &r : mergeRoots(registry, currentUserSid(), env, google, dropbox)) {
        if (r.virtualDrive ? driveExists(r.path) : QFileInfo(r.path).isDir())
            roots.append(r);
    }
    return roots;
}
#endif

QList<SyncRoot> roots()
{
    QMutexLocker lock(&s_mutex);
#ifdef Q_OS_WIN
    if (!s_loaded || s_age.elapsed() > 5000) {
        s_roots = detectRoots();
        s_loaded = true;
        s_age.start();
    }
#endif
    return s_roots;
}
} // namespace

QList<SyncRoot> syncRoots()
{
    return roots();
}

void invalidate()
{
    QMutexLocker lock(&s_mutex);
    s_loaded = false;
    s_attributes.clear();
    for (FolderScan &f : s_folders)
        f.stale = true; // the old badge stays until the new scan answers
}

bool rootFor(const QString &path, SyncRoot *root)
{
#ifdef Q_OS_WIN
    if (path.isEmpty())
        return false;
    for (const SyncRoot &r : roots()) {
        if (isInside(path, r.path)) {
            if (root)
                *root = r;
            return true;
        }
    }
#else
    Q_UNUSED(path)
    Q_UNUSED(root)
#endif
    return false;
}

bool isSyncRoot(const QString &path)
{
    SyncRoot r;
    return rootFor(path, &r) && normalizePath(path).compare(r.path, Qt::CaseInsensitive) == 0;
}

bool isInSyncRoot(const QString &path)
{
    SyncRoot r;
    return rootFor(path, &r) && normalizePath(path).compare(r.path, Qt::CaseInsensitive) != 0;
}

quint32 attributes(const QString &path)
{
#ifdef Q_OS_WIN
    if (!rootFor(path))
        return InvalidAttributes;
    const QString key = normalizePath(path).toLower();
    {
        QMutexLocker lock(&s_mutex);
        if (!s_clock.isValid())
            s_clock.start();
        auto it = s_attributes.constFind(key);
        if (it != s_attributes.constEnd() && s_clock.elapsed() - it->second < 2000)
            return it->first;
    }
    const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
    const DWORD attrs = GetFileAttributesW(native.c_str()); // metadata only: never downloads
    QMutexLocker lock(&s_mutex);
    if (s_attributes.size() > 20000)
        s_attributes.clear();
    s_attributes.insert(key, qMakePair(quint32(attrs), s_clock.elapsed()));
    return quint32(attrs);
#else
    Q_UNUSED(path)
    return InvalidAttributes;
#endif
}

bool avoidReading(const QString &path)
{
#ifdef Q_OS_WIN
    SyncRoot r;
    if (!rootFor(path, &r))
        return false;
    if (r.virtualDrive)
        return true; // a streaming drive downloads whatever is read
    const quint32 a = attributes(path);
    return a == InvalidAttributes || isPlaceholder(a);
#else
    Q_UNUSED(path)
    return false;
#endif
}

Notifier *notifier()
{
    static Notifier *n = new Notifier; // created by the GUI thread (state(), the views)
    return n;
}

#ifdef Q_OS_WIN
namespace
{
constexpr qint64 FolderScanMaxAge = 20000;
constexpr int FolderScanMaxEntries = 50000;
constexpr qint64 FolderScanMaxTime = 8000;

QThreadPool *scanPool()
{
    static QThreadPool *pool = []() {
        auto *p = new QThreadPool; // never destroyed: no waiting for a scan at exit
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}

/// Walks the content with FindFirstFileEx (metadata only). Never opens a folder
/// whose listing is still in the cloud (RECALL_ON_OPEN), so nothing is fetched.
void scanFolder(const std::wstring &dir, bool *allLocal, bool *complete)
{
    *allLocal = true;
    *complete = true;
    QElapsedTimer timer;
    timer.start();
    int entries = 0;
    std::vector<std::pair<std::wstring, int>> stack{{dir, 0}};
    while (!stack.empty()) {
        const std::wstring folder = stack.back().first;
        const int depth = stack.back().second;
        stack.pop_back();
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((folder + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                    FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND)
                *complete = false;
            continue;
        }
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L".."))
                continue;
            const bool isDir = fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
            if (!entryIsLocal(fd.dwFileAttributes, isDir)) {
                *allLocal = false; // one is enough
                FindClose(h);
                return;
            }
            if (++entries > FolderScanMaxEntries || timer.elapsed() > FolderScanMaxTime || depth > 64) {
                *complete = false; // too big to know quickly: no badge
                FindClose(h);
                return;
            }
            if (isDir)
                stack.push_back({folder + L"\\" + fd.cFileName, depth + 1});
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

void startScan(const QString &key, const QString &path)
{
    Notifier *n = notifier();
    const std::wstring native = QDir::toNativeSeparators(QDir::cleanPath(path)).toStdWString();
    scanPool()->start([key, native, n]() {
        bool allLocal = false, complete = false;
        scanFolder(native, &allLocal, &complete);
        bool changed = false;
        {
            QMutexLocker lock(&s_mutex);
            FolderScan &s = s_folders[key];
            changed = s.at < 0 || s.allLocal != allLocal || s.complete != complete;
            s.allLocal = allLocal;
            s.complete = complete;
            s.pending = false;
            s.stale = false;
            s.at = s_clock.elapsed();
        }
        if (changed)
            QMetaObject::invokeMethod(n, [n]() { Q_EMIT n->folderStatesChanged(); }, Qt::QueuedConnection);
    });
}

State folderState(const QString &path, quint32 attrs)
{
    const State own = folderStateFromScan(attrs, true, true);
    if (own == State::NotCloud || own == State::OnlineOnly)
        return own; // known without a scan
    const QString key = normalizePath(path).toLower();
    FolderScan s;
    bool start = false;
    {
        QMutexLocker lock(&s_mutex);
        if (!s_clock.isValid())
            s_clock.start();
        if (s_folders.size() > 5000)
            s_folders.clear();
        FolderScan &cached = s_folders[key];
        if (!cached.pending && (cached.at < 0 || cached.stale || s_clock.elapsed() - cached.at > FolderScanMaxAge)) {
            cached.pending = true;
            start = true;
        }
        s = cached;
    }
    if (start)
        startScan(key, path);
    if (s.at < 0)
        return State::NotCloud; // until the scan answers
    return folderStateFromScan(attrs, s.allLocal, s.complete);
}
} // namespace
#endif

State state(const QString &path, bool isDir)
{
    SyncRoot r;
    if (!rootFor(path, &r) || normalizePath(path).compare(r.path, Qt::CaseInsensitive) == 0)
        return State::NotCloud;
    if (r.virtualDrive)
        return State::NotCloud; // no Cloud Files attributes there
#ifdef Q_OS_WIN
    if (isDir)
        return folderState(path, attributes(path));
#endif
    return stateFromAttributes(attributes(path), isDir);
}

#ifdef Q_OS_WIN
namespace
{
// cfapi.h (cldapi.dll, Windows 10 1709+), loaded at run time
enum { CfPinUnspecified = 0, CfPinPinned = 1, CfPinUnpinned = 2 };
enum { CfSetPinRecurse = 1 };
using CfSetPinStateFn = HRESULT(WINAPI *)(HANDLE, int, int, LPOVERLAPPED);

CfSetPinStateFn cfSetPinState()
{
    static CfSetPinStateFn fn = []() -> CfSetPinStateFn {
        HMODULE lib = LoadLibraryExW(L"cldapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return lib ? reinterpret_cast<CfSetPinStateFn>(reinterpret_cast<void *>(GetProcAddress(lib, "CfSetPinState"))) : nullptr;
    }();
    return fn;
}

constexpr quint32 SettableAttributes = AttrReadOnly | AttrHidden | AttrSystem | 0x20 /*archive*/ | 0x100 /*temporary*/
    | AttrOffline | 0x2000 /*not content indexed*/ | AttrPinned | AttrUnpinned;

bool setAttributes(const QString &path, Pin pin)
{
    const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
    const DWORD a = GetFileAttributesW(native.c_str());
    if (a == INVALID_FILE_ATTRIBUTES)
        return false;
    return SetFileAttributesW(native.c_str(), withPinState(a, pin) & SettableAttributes) != 0;
}
} // namespace
#endif

int setPinState(const QStringList &paths, Pin pin, QString *error)
{
    int changed = 0;
#ifdef Q_OS_WIN
    for (const QString &path : paths) {
        const bool isDir = QFileInfo(path).isDir();
        bool ok = false;
        if (CfSetPinStateFn fn = cfSetPinState()) {
            const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
            // opening without data access never downloads
            HANDLE h = CreateFileW(native.c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                ok = SUCCEEDED(fn(h, pin == Pin::AlwaysKeep ? CfPinPinned : pin == Pin::FreeUp ? CfPinUnpinned : CfPinUnspecified, isDir ? CfSetPinRecurse : 0, nullptr));
                CloseHandle(h);
            }
        }
        if (!ok) {
            // not a placeholder (or no Cloud Files API): the attributes themselves
            ok = setAttributes(path, pin);
            if (ok && isDir) {
                QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                                QDirIterator::Subdirectories);
                while (it.hasNext())
                    setAttributes(it.next(), pin);
            }
        }
        if (ok)
            ++changed;
        else if (error && error->isEmpty())
            *error = QDir::toNativeSeparators(path);
    }
    invalidate();
#else
    Q_UNUSED(paths)
    Q_UNUSED(pin)
    Q_UNUSED(error)
#endif
    return changed;
}

void decorate(QPixmap &icon, State state)
{
    if (state == State::NotCloud || icon.isNull())
        return;
    // Panero (D-045): the states as Windows' File Explorer shows them, each on a small white
    // disc so it stays readable on photos (thumbnails) and in both themes: a blue cloud
    // (online only), a green check ring (available on this device), a solid green check
    // (always kept). Bottom left, about a third of an icon and a quarter of a thumbnail.
    const qreal dpr = icon.devicePixelRatio();
    const qreal w = icon.width() / dpr;
    const qreal h = icon.height() / dpr;
    const qreal side = qMin(w, h);
    const qreal d = side >= 48 ? qMax<qreal>(16.0, side * 0.26) : qMax<qreal>(9.0, side * 0.5);
    const QRectF r(0.5, h - d - 0.5, d, d);
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor green(0x1f, 0x8f, 0x45);
    const QColor blue(0x1d, 0x6f, 0xd8);
    const qreal stroke = qMax<qreal>(1.0, d / 9.0);

    // the disc, with a faint edge so it also shows on white
    p.setPen(QPen(QColor(0, 0, 0, 60), qMax<qreal>(0.8, d / 16.0)));
    p.setBrush(state == State::Pinned ? QBrush(green) : QBrush(Qt::white));
    p.drawEllipse(r.adjusted(0.5, 0.5, -0.5, -0.5));

    if (state == State::OnlineOnly) {
        // Lucide's cloud (24 px grid: x 2..22, y 5..19), scaled into the disc
        const qreal cw = d * 0.66;
        const qreal k = cw / 20.0;
        const qreal ox = r.center().x() - cw / 2.0 - 2.0 * k;
        const qreal oy = r.center().y() - 14.0 * k / 2.0 - 5.0 * k + k * 0.3;
        auto pt = [&](qreal x, qreal y) { return QPointF(ox + x * k, oy + y * k); };
        QPainterPath cloud;
        cloud.moveTo(pt(9, 19));
        cloud.arcTo(QRectF(pt(2, 5), pt(16, 19)), 270.0, -253.4);
        cloud.lineTo(pt(17.5, 10));
        cloud.arcTo(QRectF(pt(13, 10), pt(22, 19)), 90.0, -180.0);
        cloud.closeSubpath();
        p.setPen(QPen(blue, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(cloud);
        return;
    }
    if (state == State::Available) {
        p.setPen(QPen(green, stroke));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r.adjusted(d * 0.14, d * 0.14, -d * 0.14, -d * 0.14));
    }
    QPainterPath check;
    check.moveTo(r.left() + d * 0.31, r.top() + d * 0.52);
    check.lineTo(r.left() + d * 0.45, r.top() + d * 0.66);
    check.lineTo(r.left() + d * 0.70, r.top() + d * 0.38);
    p.setPen(QPen(state == State::Pinned ? Qt::white : green, qMax<qreal>(1.2, d / 8.0), Qt::SolidLine, Qt::RoundCap,
                  Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(check);
}
} // namespace PaneroCloudFiles
