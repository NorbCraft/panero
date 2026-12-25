/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorecent.h"

#include "Dialogs/panerosettings.h"
#include "FileSystem/paneroslowpaths.h"
#include "krglobal.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <cstdio>

namespace
{
const char RecentGroup[] = "Panero Recent";
const int OwnCount = 40; ///< Panero's own history kept

QString desktopListPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/recently-used.xbel");
}

QString keyOf(const QUrl &url)
{
    return url.adjusted(QUrl::StripTrailingSlash).toString();
}
}

PaneroRecent *PaneroRecent::self()
{
    static PaneroRecent *recent = new PaneroRecent;
    return recent;
}

PaneroRecent::PaneroRecent()
    : QObject(qApp)
{
    const KConfigGroup g(krConfig, RecentGroup);
    const QStringList urls = g.readEntry("Urls", QStringList());
    const QStringList times = g.readEntry("Times", QStringList());
    const QStringList kinds = g.readEntry("Kinds", QStringList());
    for (int i = 0; i < urls.size(); ++i) {
        PaneroRecentList::Item item;
        item.url = QUrl(urls.at(i));
        item.when = QDateTime::fromString(times.value(i), Qt::ISODateWithMs).toUTC();
        item.folder = kinds.value(i) != QLatin1String("file");
        if (item.url.isValid() && item.when.isValid())
            m_own << item;
    }
    for (const QString &hidden : g.readEntry("Hidden", QStringList()))
        m_hidden << (hidden.contains(QLatin1Char(':')) ? PaneroRecentList::mark(hidden) : hidden); // up to 0.12.0~dev.2: the address
    m_clearedAt = QDateTime::fromString(g.readEntry("Cleared At", QString()), Qt::ISODateWithMs).toUTC();

    if (!shown() && !m_own.isEmpty())
        forget(); // hidden before it stopped recording then

    m_soon.setSingleShot(true);
    m_soon.setInterval(250);
    connect(&m_soon, &QTimer::timeout, this, &PaneroRecent::start);
    connect(&m_worker, &QFutureWatcher<Result>::finished, this, [this]() {
        const Result result = m_worker.result();
        m_desktop = result.desktop;
        m_desktopTime = result.desktopTime;
        m_items = result.items;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
            QStringList names;
            for (const PaneroRecentList::Item &item : qAsConst(m_items))
                names << item.url.fileName() + (item.folder ? QStringLiteral("/") : QString());
            fprintf(stderr, "ui: recent %d: %s\n", int(m_items.size()), qPrintable(names.join(QLatin1Char('|'))));
        }
        emit changed();
        if (m_again) {
            m_again = false;
            start();
        }
    });
    // the window comes back: another program may have opened files meanwhile
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            refresh();
    });
    watchDesktopList();
}

void PaneroRecent::watchDesktopList()
{
    // GLib and KDE replace the file (a rename): watched again after each change
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() {
            watchDesktopList();
            refresh();
        });
    }
    const QString path = desktopListPath();
    if (QFileInfo::exists(path) && !m_watcher->files().contains(path))
        m_watcher->addPath(path);
}

void PaneroRecent::note(const QUrl &url, bool folder)
{
    if (!url.isValid() || !url.isLocalFile())
        return; // archives, the Trash, search results and servers are not places to come back to
    if (!shown())
        return; // hidden: nothing is written down
    const QString key = keyOf(url);
    for (int i = 0; i < m_own.size(); ++i) {
        if (keyOf(m_own.at(i).url) == key) {
            m_own.removeAt(i);
            break;
        }
    }
    PaneroRecentList::Item item;
    item.url = url.adjusted(QUrl::StripTrailingSlash);
    item.folder = folder;
    item.when = QDateTime::currentDateTimeUtc();
    m_own.prepend(item);
    while (m_own.size() > OwnCount)
        m_own.removeLast();
    m_hidden.remove(PaneroRecentList::mark(key)); // shown again once used again
    save();
    refresh();
}

void PaneroRecent::noteFolder(const QUrl &url)
{
    note(url, true);
}

void PaneroRecent::noteFile(const QUrl &url)
{
    note(url, false);
}

void PaneroRecent::setExcluded(const QSet<QString> &urls)
{
    QSet<QString> keys;
    for (const QString &url : urls)
        keys << keyOf(QUrl(url));
    if (keys == m_excluded)
        return;
    m_excluded = keys;
    refresh();
}

void PaneroRecent::refresh()
{
    m_soon.start();
}

void PaneroRecent::remove(const QUrl &url)
{
    const QString key = keyOf(url);
    m_hidden << PaneroRecentList::mark(key);
    for (int i = m_own.size() - 1; i >= 0; --i) {
        if (keyOf(m_own.at(i).url) == key)
            m_own.removeAt(i);
    }
    save();
    start();
}

void PaneroRecent::clear()
{
    m_own.clear();
    m_hidden.clear();
    m_clearedAt = QDateTime::currentDateTimeUtc();
    save();
    start();
}

void PaneroRecent::forget()
{
    m_own.clear();
    save();
}

void PaneroRecent::save() const
{
    KConfigGroup g(krConfig, RecentGroup);
    QStringList urls, times, kinds;
    for (const PaneroRecentList::Item &item : m_own) {
        urls << item.url.toString();
        times << item.when.toString(Qt::ISODateWithMs);
        kinds << (item.folder ? QStringLiteral("folder") : QStringLiteral("file"));
    }
    g.writeEntry("Urls", urls);
    g.writeEntry("Times", times);
    g.writeEntry("Kinds", kinds);
    g.writeEntry("Hidden", QStringList(m_hidden.begin(), m_hidden.end()));
    g.writeEntry("Cleared At", m_clearedAt.isValid() ? m_clearedAt.toString(Qt::ISODateWithMs) : QString());
}

void PaneroRecent::start()
{
    m_soon.stop();
    if (m_worker.isRunning()) {
        m_again = true;
        return;
    }
    const QList<PaneroRecentList::Item> own = m_own;
    const QList<PaneroRecentList::Item> cached = m_desktop;
    const QDateTime cachedTime = m_desktopTime;
    const QSet<QString> hidden = m_hidden + m_excluded;
    const QDateTime clearedAt = m_clearedAt;
    const QString listPath = desktopListPath();
    m_worker.setFuture(QtConcurrent::run([own, cached, cachedTime, hidden, clearedAt, listPath]() {
        Result result;
        // the desktop's list: parsed again only when the file changed
        const QFileInfo info(listPath);
        result.desktopTime = info.exists() ? info.lastModified() : QDateTime();
        if (result.desktopTime.isValid() && result.desktopTime == cachedTime) {
            result.desktop = cached;
        } else if (result.desktopTime.isValid()) {
            QFile file(listPath);
            if (file.size() <= 32 * 1024 * 1024 && file.open(QIODevice::ReadOnly))
                result.desktop = PaneroRecentList::readXbel(file.readAll());
        }
        const QList<PaneroRecentList::Item> candidates = PaneroRecentList::merge(own, result.desktop, hidden, clearedAt, OwnCount);
        for (PaneroRecentList::Item item : candidates) {
            const QString path = item.url.toLocalFile();
            // a cloud or network path is listed as it is: looking would be a network request
            if (!PaneroSlowPaths::isSlowPath(path)) {
                const QFileInfo target(path);
                if (!target.exists())
                    continue;
                item.folder = target.isDir();
            }
            result.items << item;
            if (result.items.size() == Count)
                break;
        }
        return result;
    }));
}

bool PaneroRecent::shown()
{
    return PaneroSettings::showRecent();
}

void PaneroRecent::setShown(bool on)
{
    PaneroSettings::setShowRecent(on);
    if (!on)
        self()->forget();
}
