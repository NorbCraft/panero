/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "panerocloudtransfers.h"

#include "panerocloud.h"
#include "panerocloudutils.h"
#include "../JobMan/paneroactivityrow.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QWidgetAction>
#include <algorithm>

#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>

namespace PaneroCloudTransfers
{
bool Row::operator==(const Row &other) const
{
    return name == other.name && state == other.state && bytes == other.bytes
        && total == other.total && bytesPerSecond == other.bytesPerSecond && details == other.details;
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
    void attach(QMenu *menu, QComboBox *filter, QAction *anchor, QMenu *recent,
                std::function<void(int)> countChanged);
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
    void render(bool preparingToShow = false);
    void updateDriveChoices();
    void updateCard(const QString &key, const QString &drive, const Row &row, quint64 offline = 0);
    void updateQueueMenu(QMenu *menu, quint64 offline);

    struct Download {
        QString drive;
        QList<Row> rows;
        QElapsedTimer sample;
        qint64 previousBytes = 0;
        qint64 bytesPerSecond = 0;
        std::function<void()> cancel;
    };

    struct Card {
        QWidgetAction *action;
        PaneroActivityRow *row;
        QMenu *queueMenu;
        QPushButton *cancel;
    };

    QTimer m_timer;
    QPointer<QMenu> m_menu;
    QMenu *m_recentMenu = nullptr;
    QComboBox *m_filter = nullptr;
    QAction *m_anchor = nullptr;
    std::function<void(int)> m_countChanged;
    QHash<QString, Drive> m_drives;
    QSet<QString> m_polling;
    QHash<QString, QString> m_labels;
    QList<QAction *> m_recent;
    QHash<quint64, Download> m_offline;
    QHash<QString, Card> m_cards;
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

void Transfers::attach(QMenu *menu, QComboBox *filter, QAction *anchor, QMenu *recent,
                       std::function<void(int)> countChanged)
{
    m_menu = menu;
    m_filter = filter;
    m_anchor = anchor;
    m_recentMenu = recent;
    m_countChanged = std::move(countChanged);
    connect(menu, &QMenu::aboutToShow, this, [this]() {
        m_timer.setInterval(1000);
        poll();
        render(true);
    });
    connect(menu, &QMenu::aboutToHide, this, [this]() { m_timer.setInterval(5000); });
    connect(m_filter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { render(); });
    poll();
    render();
}

quint64 Transfers::begin(const QString &remote, std::function<void()> cancel)
{
    const quint64 id = ++m_nextOffline;
    Download download;
    download.drive = QStringLiteral("rclone:") + remote;
    download.rows = {{i18n("Make Available Offline"), Scanning, 0, -1, {}}};
    download.sample.start();
    download.cancel = std::move(cancel);
    m_offline.insert(id, download);
    render();
    return id;
}

void Transfers::setOffline(quint64 id, const QList<Row> &rows)
{
    auto it = m_offline.find(id);
    if (it == m_offline.end() || rows.isEmpty())
        return;
    QList<Row> measured = rows;
    const qint64 age = it->sample.elapsed();
    if (age >= 650) {
        const qint64 bytes = measured.first().bytes;
        it->bytesPerSecond = qMax<qint64>(0, qint64(1000.0 * (bytes - it->previousBytes) / age));
        it->previousBytes = bytes;
        it->sample.restart();
    }
    measured.first().bytesPerSecond = it->bytesPerSecond;
    if (it->rows == measured)
        return;
    it->rows = measured;
    render();
}

void Transfers::finish(quint64 id, const Row &result)
{
    const auto job = m_offline.take(id);
    if (!job.drive.isEmpty())
        addRecent(job.drive, result);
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
    if (!m_menu)
        return;
    auto *action = new QAction(i18nc("cloud transfer history", "%1 — %2 · %3", row.name, stateText(row.state), m_labels.value(id, id)),
                               m_recentMenu);
    action->setEnabled(false);
    action->setProperty("cloudActivityDrive", id);
    action->setToolTip(row.details);
    m_recentMenu->insertAction(m_recentMenu->actions().value(0), action);
    m_recent.prepend(action);
    while (m_recent.size() > RecentLimit)
        delete m_recent.takeLast();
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

    QHash<QString, QPair<qint64, qint64>> progress;
    const auto moving = data.value(QStringLiteral("core/stats")).toObject().value(QStringLiteral("transferring")).toArray();
    for (const auto &value : moving) {
        const auto transfer = value.toObject();
        const double rate = transfer.value(QStringLiteral("speedAvg")).toDouble(transfer.value(QStringLiteral("speed")).toDouble());
        progress.insert(transfer.value(QStringLiteral("name")).toString(),
                        qMakePair(qint64(transfer.value(QStringLiteral("bytes")).toDouble()), qint64(qMax(0.0, rate))));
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
        const auto sample = progress.value(name, qMakePair(qint64(-1), qint64(0)));
        Row row{name, state, uploading ? sample.first : 0, qint64(item.value(QStringLiteral("size")).toDouble(-1)), {}};
        row.bytesPerSecond = uploading ? sample.second : 0;
        queue.append(row);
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

void Transfers::updateDriveChoices()
{
    QStringList ids;
    for (const auto &entry : PaneroCloud::instance()->entries()) {
        if (entry.isRclone())
            ids.append(entry.id);
    }
    for (const auto *record : m_recent) {
        const QString id = record->property("cloudActivityDrive").toString();
        if (!ids.contains(id))
            ids.append(id);
    }
    for (const auto &job : m_offline) {
        if (!ids.contains(job.drive))
            ids.append(job.drive);
    }
    std::sort(ids.begin(), ids.end(), [this](const QString &a, const QString &b) {
        return m_labels.value(a, a).localeAwareCompare(m_labels.value(b, b)) < 0;
    });
    bool changed = m_filter->count() != ids.size() + 2;
    for (int i = 0; !changed && i < ids.size(); ++i) {
        changed = m_filter->itemData(i + 2).toString() != ids.at(i)
            || m_filter->itemText(i + 2) != m_labels.value(ids.at(i), ids.at(i));
    }
    if (!changed)
        return;
    const QString previous = m_filter->currentData().toString();
    const QSignalBlocker blocker(m_filter);
    while (m_filter->count() > 2)
        m_filter->removeItem(m_filter->count() - 1);
    for (const QString &id : ids)
        m_filter->addItem(m_labels.value(id, id), id);
    m_filter->setCurrentIndex(qMax(0, m_filter->findData(previous)));
}

void Transfers::updateQueueMenu(QMenu *menu, quint64 offline)
{
    const auto job = m_offline.constFind(offline);
    const QList<Row> rows = job == m_offline.cend() ? QList<Row>{} : job->rows.mid(1);
    auto actions = menu->actions();
    while (actions.size() > rows.size())
        delete actions.takeLast();
    for (int i = 0; i < rows.size(); ++i) {
        const Row &row = rows.at(i);
        QAction *action = actions.value(i);
        if (!action) {
            action = menu->addAction(QString());
            action->setEnabled(false);
        }
        action->setText(i18nc("offline queue entry", "%1 — %2", row.name, stateText(row.state)));
    }
}

void Transfers::updateCard(const QString &key, const QString &drive, const Row &row, quint64 offline)
{
    auto found = m_cards.find(key);
    if (found == m_cards.end()) {
        auto *action = new QWidgetAction(m_menu);
        auto *widget = new PaneroActivityRow;
        auto *queueMenu = offline ? new QMenu(widget) : nullptr;
        QPushButton *cancel = nullptr;
        if (queueMenu) {
            queueMenu->setStyleSheet(QStringLiteral("QMenu { menu-scrollable: 1; }"));
            auto *queueButton = new QToolButton(widget);
            queueButton->setText(i18n("Files"));
            queueButton->setMenu(queueMenu);
            queueButton->setPopupMode(QToolButton::InstantPopup);
            widget->controls->addWidget(queueButton);
            connect(queueMenu, &QMenu::aboutToShow, this, [this, queueMenu, offline]() { updateQueueMenu(queueMenu, offline); });
            cancel = new QPushButton(i18n("Cancel"), widget);
            widget->controls->addWidget(cancel);
            connect(cancel, &QPushButton::clicked, this, [this, offline, cancel]() {
                auto job = m_offline.find(offline);
                if (job == m_offline.end())
                    return;
                auto stop = std::move(job->cancel);
                cancel->setEnabled(false);
                if (stop)
                    stop();
            });
        }
        action->setDefaultWidget(widget);
        m_menu->insertAction(m_anchor, action);
        found = m_cards.insert(key, Card{action, widget, queueMenu, cancel});
    }
    auto *widget = found->row;
    widget->name->setText(row.name);
    widget->name->setToolTip(row.name);
    QStringList detail{stateText(row.state), m_labels.value(drive, drive)};
    KFormat format;
    if (row.total > 0 && row.bytes >= 0) {
        detail.append(i18nc("bytes transferred out of a total", "%1 of %2", format.formatByteSize(row.bytes), format.formatByteSize(row.total)));
    }
    widget->detail->setText(detail.join(QStringLiteral(" · ")));
    widget->detail->setToolTip(row.details);
    widget->rate->setText(row.bytesPerSecond > 0 ? i18nc("cloud transfer speed", "%1/s", format.formatByteSize(row.bytesPerSecond)) : QString());
    if (row.bytesPerSecond > 0 && qEnvironmentVariableIsSet("PANERO_CLOUD_TRANSFER_TRACE"))
        qInfo() << "Panero activity cloud rate:" << (offline ? "download" : "upload") << row.bytesPerSecond;
    widget->setProgress(row.total > 0 && row.bytes >= 0 ? qBound(0, int(100.0 * row.bytes / row.total), 100) : -1);
    if (found->cancel)
        found->cancel->setEnabled(bool(m_offline.constFind(offline)->cancel));
    if (found->queueMenu && found->queueMenu->isVisible())
        updateQueueMenu(found->queueMenu, offline);
}

void Transfers::render(bool preparingToShow)
{
    if (!m_menu || (!preparingToShow && !m_menu->isVisible()))
        return;
    updateDriveChoices();
    const QString filter = m_filter->currentData().toString();
    const auto matches = [&filter](const QString &id) { return filter.isEmpty() || filter == id; };
    QSet<QString> active;
    for (auto drive = m_drives.cbegin(); drive != m_drives.cend(); ++drive) {
        if (!matches(drive.key()))
            continue;
        for (const Row &row : drive->queue) {
            const QString key = QStringLiteral("upload:") + drive.key() + QLatin1Char('\n') + row.name;
            active.insert(key);
            updateCard(key, drive.key(), row);
        }
    }
    for (auto job = m_offline.cbegin(); job != m_offline.cend(); ++job) {
        if (job->rows.isEmpty() || !matches(job->drive))
            continue;
        const QString key = QStringLiteral("offline:") + QString::number(job.key());
        active.insert(key);
        updateCard(key, job->drive, job->rows.first(), job.key());
    }
    for (auto card = m_cards.begin(); card != m_cards.end();) {
        if (active.contains(card.key())) {
            ++card;
        } else {
            m_menu->removeAction(card->action);
            card->action->deleteLater();
            card = m_cards.erase(card);
        }
    }
    m_anchor->setText(i18n("No active transfers"));
    auto *cloud = PaneroCloud::instance();
    if (m_filter->currentIndex() >= 2 && active.isEmpty()) {
        if (cloud->isMounting(filter)) {
            m_anchor->setText(i18n("Connecting…"));
        } else if (!cloud->isMounted(filter)) {
            m_anchor->setText(i18n("Drive disconnected"));
        } else if (!m_drives.value(filter).statusAvailable) {
            m_anchor->setText(i18n("Upload status unavailable"));
        }
    }
    m_countChanged(active.size());
    if (m_menu->isVisible() && qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo() << "Panero activity cloud cards:" << m_filter->currentIndex() << active.size();
}

Transfers *transfers()
{
    static auto *instance = new Transfers(qApp);
    return instance;
}
} // namespace

void addToJobsMenu(QMenu *jobsMenu, QComboBox *filter, QAction *anchor, QMenu *recent,
                   std::function<void(int)> countChanged)
{
    transfers()->attach(jobsMenu, filter, anchor, recent, std::move(countChanged));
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
