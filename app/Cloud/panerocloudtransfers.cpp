/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "panerocloudtransfers.h"

#include "panerocloud.h"
#include "panerocloudutils.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QMenu>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <algorithm>

#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>

namespace PaneroCloudTransfers
{
bool Row::operator==(const Row &other) const
{
    return name == other.name && state == other.state && bytes == other.bytes
        && total == other.total && details == other.details;
}

namespace
{
constexpr int RecentLimit = 10;

QString stateText(State state)
{
    switch (state) {
    case Scanning: return i18n("Looking for files…");
    case WaitingUpload: return i18n("Waiting to upload");
    case Uploading: return i18n("Uploading");
    case Retrying: return i18n("Waiting to retry");
    case Uploaded: return i18n("Uploaded");
    case WaitingDownload: return i18n("Waiting to download");
    case Downloading: return i18n("Downloading");
    case AvailableOffline: return i18n("Available offline");
    case Failed: return i18n("Failed");
    case Canceled: return i18n("Canceled");
    }
    return {};
}

class Transfers : public QObject
{
public:
    explicit Transfers(QObject *parent);
    void attach(QMenu *menu);
    quint64 begin(const QString &remote, std::function<void()> cancel);
    void setOffline(quint64 id, const QList<Row> &rows);
    void finish(quint64 id, const Row &result);

private:
    struct Drive {
        QList<Row> queue;
        QSet<QString> observed;
        bool statusAvailable = false;
    };

    void poll();
    void updateDrive(const QString &id, const QJsonObject &data);
    void addRecent(const QString &id, const Row &row);
    void render();
    void addRow(QTreeWidgetItem *group, const Row &row);

    QTimer m_timer;
    QPointer<QWidget> m_panel;
    QComboBox *m_filter = nullptr;
    QTreeWidget *m_tree = nullptr;
    QHash<QString, Drive> m_drives;
    QSet<QString> m_polling;
    QHash<QString, QString> m_labels;
    QList<QPair<QString, Row>> m_recent;
    QHash<quint64, QPair<QString, QList<Row>>> m_offline;
    QHash<quint64, std::function<void()>> m_cancelOffline;
    quint64 m_nextOffline = 0;
};

Transfers::Transfers(QObject *parent) : QObject(parent)
{
    auto *cloud = PaneroCloud::instance();
    connect(cloud, &PaneroCloud::entriesChanged, this, [this]() { poll(); render(); });
    connect(cloud, &PaneroCloud::mounted, this, [this]() { poll(); });
    connect(cloud, &PaneroCloud::unmounted, this, [this](const QString &id) {
        m_drives.remove(id);
        render();
    });
    m_timer.setInterval(5000);
    connect(&m_timer, &QTimer::timeout, this, [this]() { poll(); });
    m_timer.start();
}

void Transfers::attach(QMenu *menu)
{
    m_panel = new QWidget(menu);
    m_panel->setMinimumSize(500, 280);
    auto *layout = new QVBoxLayout(m_panel);
    m_filter = new QComboBox(m_panel);
    m_filter->setAccessibleName(i18n("Cloud drive"));
    layout->addWidget(m_filter);
    m_tree = new QTreeWidget(m_panel);
    m_tree->setHeaderLabels({i18n("File"), i18n("Status"), i18n("Progress"), QString()});
    m_tree->setUniformRowHeights(true);
    m_tree->setColumnWidth(0, 225);
    m_tree->setColumnWidth(1, 120);
    m_tree->setColumnWidth(2, 65);
    layout->addWidget(m_tree);
    auto *action = new QWidgetAction(menu);
    action->setDefaultWidget(m_panel);
    menu->addAction(action);
    connect(menu, &QMenu::aboutToShow, this, [this]() {
        m_timer.setInterval(1000);
        poll();
        QTimer::singleShot(0, this, [this]() { render(); });
    });
    connect(menu, &QMenu::aboutToHide, this, [this]() { m_timer.setInterval(5000); });
    connect(m_filter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { render(); });
}

quint64 Transfers::begin(const QString &remote, std::function<void()> cancel)
{
    const quint64 id = ++m_nextOffline;
    m_offline.insert(id, qMakePair(QStringLiteral("rclone:") + remote, QList<Row>{{i18n("Make Available Offline"), Scanning, 0, -1, {}}}));
    m_cancelOffline.insert(id, std::move(cancel));
    render();
    return id;
}

void Transfers::setOffline(quint64 id, const QList<Row> &rows)
{
    auto it = m_offline.find(id);
    if (it == m_offline.end() || it->second == rows)
        return;
    it->second = rows;
    render();
}

void Transfers::finish(quint64 id, const Row &result)
{
    m_cancelOffline.remove(id);
    const auto job = m_offline.take(id);
    if (!job.first.isEmpty())
        addRecent(job.first, result);
    if (qEnvironmentVariableIsSet("PANERO_CLOUD_TRANSFER_TRACE"))
        qInfo() << "Panero offline download completion:" << (result.state == AvailableOffline ? "available" : "unfinished");
    render();
}

void Transfers::poll()
{
    const auto *cloud = PaneroCloud::instance();
    for (const auto &entry : cloud->entries()) {
        m_labels.insert(entry.id, entry.label);
        if (!entry.isRclone() || !cloud->isMounted(entry.id) || m_polling.contains(entry.id))
            continue;
        m_polling.insert(entry.id);
        const QString id = entry.id;
        cloud->readTransferStatus(id, this, [this, id](const QJsonObject &data) {
            m_polling.remove(id);
            if (PaneroCloud::instance()->isMounted(id))
                updateDrive(id, data);
        });
    }
}

void Transfers::addRecent(const QString &id, const Row &row)
{
    m_recent.prepend(qMakePair(id, row));
    while (m_recent.size() > RecentLimit)
        m_recent.removeLast();
}

void Transfers::updateDrive(const QString &id, const QJsonObject &data)
{
    auto &drive = m_drives[id];
    const bool available = !data.isEmpty();
    if (!available) {
        drive.statusAvailable = false;
        drive.queue.clear();
        render();
        return;
    }

    QHash<QString, qint64> progress;
    const auto moving = data.value(QStringLiteral("core/stats")).toObject().value(QStringLiteral("transferring")).toArray();
    for (const auto &value : moving) {
        const auto transfer = value.toObject();
        progress.insert(transfer.value(QStringLiteral("name")).toString(), qint64(transfer.value(QStringLiteral("bytes")).toDouble()));
    }

    QSet<QString> queuedNames;
    QList<Row> queue;
    const auto pending = data.value(QStringLiteral("vfs/queue")).toObject().value(QStringLiteral("queue")).toArray();
    for (const auto &value : pending) {
        const auto item = value.toObject();
        const QString name = item.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        const bool uploading = item.value(QStringLiteral("uploading")).toBool();
        const State state = uploading ? Uploading : item.value(QStringLiteral("tries")).toInt() > 0 ? Retrying : WaitingUpload;
        const qint64 bytes = uploading ? progress.value(name, -1) : 0;
        queue.append(Row{name, state, bytes, qint64(item.value(QStringLiteral("size")).toDouble(-1)), {}});
        queuedNames.insert(name);
    }

    bool changed = drive.queue != queue || !drive.statusAvailable;
    drive.queue = queue;
    drive.statusAvailable = true;
    QSet<QString> observed;
    const QString cache = data.value(QStringLiteral("cache")).toString();
    const auto completed = data.value(QStringLiteral("core/transferred")).toObject().value(QStringLiteral("transferred")).toArray();
    for (const auto &value : completed) {
        const auto transfer = value.toObject();
        const QString name = transfer.value(QStringLiteral("name")).toString();
        QString source = transfer.value(QStringLiteral("srcFs")).toString();
        if (source.startsWith(QLatin1String(":local:")) || source.startsWith(QLatin1String(":local{"))) {
            const int endOfBackend = source.indexOf(QLatin1Char(':'), 1);
            if (endOfBackend > 0)
                source.remove(0, endOfBackend + 1);
        }
        const QString start = transfer.value(QStringLiteral("started_at")).toString();
        const QString end = transfer.value(QStringLiteral("completed_at")).toString();
        if (cache.isEmpty() || !source.startsWith(cache) || name.isEmpty() || end.isEmpty()
            || transfer.value(QStringLiteral("checked")).toBool()) {
            continue;
        }
        const QString key = start + QLatin1Char('\n') + end + QLatin1Char('\n') + name;
        if (queuedNames.contains(name) && !drive.observed.contains(key))
            continue; // a retry or a queue snapshot from just before completion
        observed.insert(key);
        if (drive.observed.contains(key))
            continue;
        const QString error = transfer.value(QStringLiteral("error")).toString();
        addRecent(id, Row{name, error.isEmpty() ? Uploaded : Failed,
                          qint64(transfer.value(QStringLiteral("bytes")).toDouble()),
                          qint64(transfer.value(QStringLiteral("size")).toDouble(-1)),
                          PaneroCloudUtils::rcloneErrorSummary(error, 1)});
        changed = true;
        if (qEnvironmentVariableIsSet("PANERO_CLOUD_TRANSFER_TRACE"))
            qInfo() << "Panero cloud writeback completion:" << (error.isEmpty() ? "uploaded" : "failed");
    }
    drive.observed = observed;
    if (changed) {
        if (qEnvironmentVariableIsSet("PANERO_CLOUD_TRANSFER_TRACE"))
            qInfo() << "Panero cloud writeback queue:" << queue.size();
        render();
    }
}

void Transfers::addRow(QTreeWidgetItem *group, const Row &row)
{
    QString progress;
    if (row.total > 0 && row.bytes >= 0) {
        const int percent = qBound(0, int(100.0 * row.bytes / row.total), 100);
        progress = i18nc("transfer percentage", "%1%", percent);
    }
    auto *item = new QTreeWidgetItem(group, {row.name, stateText(row.state), progress});
    item->setToolTip(0, row.name);
    item->setToolTip(1, row.details);
}

void Transfers::render()
{
    if (!m_panel || !m_panel->isVisible())
        return;
    const auto cloud = PaneroCloud::instance();
    QStringList ids;
    for (const auto &entry : cloud->entries())
        ids.append(entry.id);
    for (const auto &record : m_recent) {
        if (!ids.contains(record.first))
            ids.append(record.first);
    }
    for (const auto &job : m_offline) {
        if (!ids.contains(job.first))
            ids.append(job.first);
    }
    std::sort(ids.begin(), ids.end(), [this](const QString &a, const QString &b) {
        return m_labels.value(a, a).localeAwareCompare(m_labels.value(b, b)) < 0;
    });
    const QString filter = m_filter->currentData().toString();
    bool filterChanged = m_filter->count() != ids.size() + 1;
    for (int i = 0; !filterChanged && i < ids.size(); ++i) {
        filterChanged = m_filter->itemData(i + 1).toString() != ids.at(i)
            || m_filter->itemText(i + 1) != m_labels.value(ids.at(i), ids.at(i));
    }
    if (filterChanged) {
        const QSignalBlocker blocker(m_filter);
        m_filter->clear();
        m_filter->addItem(i18n("All clouds"), QString());
        for (const QString &id : ids)
            m_filter->addItem(m_labels.value(id, id), id);
        m_filter->setCurrentIndex(qMax(0, m_filter->findData(filter)));
    }
    QSet<QString> expandedRecent;
    QSet<QString> foldedDrives;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        const auto *group = m_tree->topLevelItem(i);
        const QString id = group->data(0, Qt::UserRole).toString();
        if (!group->isExpanded())
            foldedDrives.insert(id);
        for (int j = 0; j < group->childCount(); ++j) {
            const auto *child = group->child(j);
            if (child->data(0, Qt::UserRole).toBool() && child->isExpanded())
                expandedRecent.insert(id);
        }
    }
    const int scroll = m_tree->verticalScrollBar()->value();
    m_tree->setUpdatesEnabled(false);
    m_tree->clear();
    if (ids.isEmpty())
        new QTreeWidgetItem(m_tree, {i18n("No cloud drives configured")});
    for (const QString &id : ids) {
        if (!filter.isEmpty() && ids.contains(filter) && id != filter)
            continue;
        auto *group = new QTreeWidgetItem(m_tree, {m_labels.value(id, id)});
        group->setData(0, Qt::UserRole, id);
        const auto entry = cloud->entry(id);
        const auto drive = m_drives.value(id);
        if (entry.isServer()) {
            group->setText(1, i18n("File operations in Jobs"));
        } else if (cloud->isMounting(id)) {
            group->setText(1, i18n("Connecting"));
        } else if (!cloud->isMounted(id)) {
            group->setText(1, i18n("Disconnected"));
        } else if (!drive.statusAvailable) {
            group->setText(1, i18n("Upload status unavailable"));
        }
        for (const Row &row : drive.queue)
            addRow(group, row);
        for (auto job = m_offline.cbegin(); job != m_offline.cend(); ++job) {
            if (job.value().first != id || job.value().second.isEmpty())
                continue;
            for (const Row &row : job.value().second)
                addRow(group, row);
            const quint64 transfer = job.key();
            if (m_cancelOffline.contains(transfer)) {
                auto *cancel = new QPushButton(i18n("Cancel"), m_tree);
                m_tree->setItemWidget(group->child(group->childCount() - job.value().second.size()), 3, cancel);
                connect(cancel, &QPushButton::clicked, this, [this, transfer, cancel]() {
                    cancel->setEnabled(false);
                    const auto stop = m_cancelOffline.take(transfer);
                    if (stop)
                        stop();
                });
            }
        }
        QTreeWidgetItem *recent = nullptr;
        for (const auto &record : m_recent) {
            if (record.first != id)
                continue;
            if (!recent) {
                recent = new QTreeWidgetItem(group, {i18n("Recent")});
                recent->setData(0, Qt::UserRole, true);
            }
            addRow(recent, record.second);
        }
        if (recent)
            recent->setExpanded(expandedRecent.contains(id));
        group->setExpanded(!foldedDrives.contains(id));
    }
    m_tree->verticalScrollBar()->setValue(scroll);
    m_tree->setUpdatesEnabled(true);
}

Transfers *transfers()
{
    static auto *instance = new Transfers(qApp);
    return instance;
}
} // namespace

void addToJobsMenu(QMenu *jobsMenu)
{
    transfers()->attach(jobsMenu->addMenu(i18n("Cloud Transfers")));
}

quint64 beginOffline(const QString &remote, std::function<void()> cancel)
{
    return transfers()->begin(remote, std::move(cancel));
}

void updateOffline(quint64 id, const QList<Row> &rows)
{
    transfers()->setOffline(id, rows);
}

void endOffline(quint64 id, const Row &result)
{
    transfers()->finish(id, result);
}
} // namespace PaneroCloudTransfers
