/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerochooserplaces.h"

#include "../FileSystem/paneroslowpaths.h"
#include "../FileSystem/panerospecialfolders.h"
#include "panerofoldertree.h"
#include "paneropinnedfolders.h"
#include "paneroplacessource.h"
#include "panerotoolchrome.h"

#include <KLocalizedString>

#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QSet>
#include <QSplitter>
#include <QVBoxLayout>

namespace
{
constexpr int PathRole = Qt::UserRole;
constexpr int IdRole = Qt::UserRole + 1;
constexpr int FileRole = Qt::UserRole + 2;
constexpr int LabelRole = Qt::UserRole + 3;
constexpr int RecentRows = 8; ///< as in the sidebar (PaneroRecent::Count)

QIcon folderIcon(const QString &path)
{
    const QString special = PaneroSpecialFolders::iconName(path);
    return QIcon::fromTheme(special.isEmpty() ? QStringLiteral("inode-directory") : special, QIcon::fromTheme(QStringLiteral("folder")));
}
}

PaneroChooserPlaces::PaneroChooserPlaces(const QStringList &folders, const std::function<bool(const QString &)> &fileShown, QWidget *parent)
    : QWidget(parent)
    , m_folders(folders)
    , m_fileShown(fileShown)
    , m_splitter(new QSplitter(Qt::Vertical, this))
{
    setObjectName(QStringLiteral("fileChooserPlaces"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 2, 4);
    layout->addWidget(m_splitter);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(6);

    m_pinned = addSection(i18n("Pinned"), QStringLiteral("chooserPinned"), PaneroFolderTree::IconSize);
    m_recent = addSection(i18n("Recent"), QStringLiteral("chooserRecent"), PaneroFolderTree::IconSize);
    m_cloud = addSection(i18n("Cloud"), QStringLiteral("chooserCloud"), 22);
    m_devices = addSection(i18n("Devices"), QStringLiteral("chooserDevices"), PaneroFolderTree::IconSize);

    auto *section = new QWidget(m_splitter);
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(2);
    auto *title = new QLabel(i18n("Folders"), section);
    title->setFont(m_pinned->parentWidget()->findChild<QLabel *>()->font());
    sectionLayout->addWidget(title);
    m_tree = new PaneroFolderTree(section);
    m_tree->setObjectName(QStringLiteral("chooserTree"));
    m_tree->setAccessibleName(i18n("Folder tree"));
    m_tree->setMinimumHeight(3 * PaneroFolderTree::RowHeight);
    sectionLayout->addWidget(m_tree, 1);
    connect(m_tree, &PaneroFolderTree::folderChosen, this, &PaneroChooserPlaces::folderChosen);
    m_splitter->setStretchFactor(m_splitter->count() - 1, 1);

    connect(m_splitter, &QSplitter::splitterMoved, this, [this]() {
        m_keptSizes = m_splitter->sizes();
    });

    fillPinned();
    refresh();
    if (PaneroPlacesSource *source = PaneroPlacesSource::instance()) {
        source->onChanged(this, [this]() {
            refresh();
        });
    }
}

QListWidget *PaneroChooserPlaces::addSection(const QString &title, const QString &name, int iconSize)
{
    auto *section = new QWidget(m_splitter);
    auto *layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    auto *label = new QLabel(title, section);
    QFont bold = label->font();
    bold.setBold(true);
    label->setFont(bold);
    layout->addWidget(label);
    auto *list = new QListWidget(section);
    list->setObjectName(name);
    list->setAccessibleName(title);
    list->setUniformItemSizes(true);
    list->setIconSize(QSize(iconSize, iconSize));
    list->setMinimumHeight(PaneroFolderTree::RowHeight + 2);
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideRight);
    paneroThinScrollBars(list);
    layout->addWidget(list, 1);
    m_splitter->setStretchFactor(m_splitter->count() - 1, 0);
    connect(list, &QListWidget::itemClicked, this, &PaneroChooserPlaces::clicked);
    connect(list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (item->data(PathRole).toString().isEmpty() || item->data(PathRole).toString() != m_current)
            clicked(item); // Enter (a click was handled already)
    });
    return list;
}

void PaneroChooserPlaces::fillPinned()
{
    QList<PaneroPlace> places;
    for (const auto &pin : PaneroPinnedFolders::pinned()) {
        if (!pin.first.isLocalFile())
            continue; // servers are not folders other programs can use
        PaneroPlace place;
        place.path = QDir::cleanPath(pin.first.toLocalFile());
        // a cloud or network folder is not looked at (each look is a request, D-018)
        if (!PaneroSlowPaths::isSlowPath(place.path) && !QFileInfo(place.path).isDir())
            continue;
        place.label = pin.second.isEmpty() ? QFileInfo(place.path).fileName() : pin.second;
        place.icon = folderIcon(place.path);
        place.toolTip = place.path;
        places << place;
    }
    fill(m_pinned, places);
    trace(QStringLiteral("places"), m_pinned);
}

void PaneroChooserPlaces::refreshRecent()
{
    PaneroPlacesSource *source = PaneroPlacesSource::instance();
    QList<PaneroPlace> places;
    QSet<QString> known{QDir::homePath()};
    for (int i = 0; i < m_pinned->count(); ++i)
        known << m_pinned->item(i)->data(PathRole).toString();
    const auto add = [&](const PaneroPlace &place) {
        if (places.size() < RecentRows && !known.contains(place.path)) {
            known << place.path;
            places << place;
        }
    };
    for (const QString &folder : qAsConst(m_folders)) {
        PaneroPlace place;
        place.path = QDir::cleanPath(folder);
        if (!PaneroSlowPaths::isSlowPath(place.path) && !QFileInfo(place.path).isDir())
            continue;
        place.label = QFileInfo(place.path).fileName();
        if (place.label.isEmpty())
            place.label = place.path;
        place.icon = folderIcon(place.path);
        place.toolTip = place.path;
        add(place);
    }
    if (source) {
        for (const PaneroPlace &place : source->recent()) {
            if (place.folder || (m_fileShown && m_fileShown(QFileInfo(place.path).fileName())))
                add(place);
        }
    }
    fill(m_recent, places);
    m_recent->parentWidget()->setVisible(!places.isEmpty() && (!source || source->showsRecent()));
    trace(QStringLiteral("recent"), m_recent);
    if (m_keptSizes.isEmpty())
        setSectionSizes({}); // as high as the rows it has now
}

void PaneroChooserPlaces::refresh()
{
    refreshRecent();
    PaneroPlacesSource *source = PaneroPlacesSource::instance();
    const QList<PaneroPlace> cloud = source && source->showsCloud() ? source->cloud() : QList<PaneroPlace>();
    const QList<PaneroPlace> devices = source ? source->devices() : QList<PaneroPlace>();
    fill(m_cloud, cloud);
    fill(m_devices, devices);
    m_cloud->parentWidget()->setVisible(!cloud.isEmpty());
    m_devices->parentWidget()->setVisible(!devices.isEmpty());
    trace(QStringLiteral("cloud"), m_cloud);
    trace(QStringLiteral("devices"), m_devices);
    if (m_keptSizes.isEmpty())
        setSectionSizes({}); // a disk plugged in: its section grows
    highlight();
}

void PaneroChooserPlaces::fill(QListWidget *list, const QList<PaneroPlace> &places)
{
    list->clear();
    for (const PaneroPlace &place : places) {
        const bool opening = !place.id.isEmpty() && place.id == m_opening;
        auto *item = new QListWidgetItem(place.icon, opening ? i18nc("a drive while connecting", "%1 (connecting…)", place.label) : place.label, list);
        item->setData(PathRole, place.path);
        item->setData(IdRole, place.id);
        item->setData(FileRole, !place.folder);
        item->setData(LabelRole, place.label);
        item->setToolTip(place.toolTip);
        item->setSizeHint(QSize(0, PaneroFolderTree::RowHeight));
    }
    // as high as its rows, the tree gets the rest; a list the user made smaller scrolls
    list->parentWidget()->setMaximumHeight(qMax(1, places.size()) * PaneroFolderTree::RowHeight + 28);
}

void PaneroChooserPlaces::clicked(QListWidgetItem *item)
{
    const QString path = item->data(PathRole).toString();
    const QString id = item->data(IdRole).toString();
    if (!id.isEmpty() && path.isEmpty())
        emit openRequested(id, item->data(LabelRole).toString());
    else if (item->data(FileRole).toBool())
        emit fileChosen(path);
    else
        emit folderChosen(path);
}

void PaneroChooserPlaces::setCurrentFolder(const QString &path)
{
    m_current = path;
    m_tree->setCurrentFolder(path);
    highlight();
}

void PaneroChooserPlaces::highlight()
{
    // one row at most, as in the sidebar: the pin, else the drive's top folder; Recent never
    for (QListWidget *list : {m_pinned, m_recent, m_cloud, m_devices}) {
        list->clearSelection();
        list->setCurrentItem(nullptr);
    }
    for (QListWidget *list : {m_pinned, m_cloud, m_devices}) {
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            if (!m_current.isEmpty() && item->data(PathRole).toString() == m_current) {
                list->setCurrentItem(item);
                return;
            }
        }
    }
}

void PaneroChooserPlaces::setShowHidden(bool show)
{
    m_tree->setShowHidden(show);
}

void PaneroChooserPlaces::setOpening(const QString &id)
{
    if (id == m_opening)
        return;
    m_opening = id;
    refresh();
}

QList<int> PaneroChooserPlaces::sectionSizes() const
{
    return m_keptSizes;
}

void PaneroChooserPlaces::setSectionSizes(const QList<int> &sizes)
{
    // without kept sizes: every pin, five recent rows, the drives, and the tree the rest
    const int row = PaneroFolderTree::RowHeight, title = 28;
    const auto rows = [row, title](const QListWidget *list, int most) {
        return qBound(1, list->count(), most) * row + title;
    };
    QList<int> used{rows(m_pinned, 7), rows(m_recent, 5), rows(m_cloud, 4), rows(m_devices, 4), 2000};
    if (sizes.size() == used.size()) {
        m_keptSizes = sizes;
        for (int i = 0; i < used.size(); ++i) {
            if (sizes.at(i) > 0) // 0: the section was not there
                used[i] = sizes.at(i);
        }
    }
    m_splitter->setSizes(used);
}

void PaneroChooserPlaces::trace(const QString &section, const QListWidget *list) const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    QStringList labels;
    for (int i = 0; i < list->count(); ++i)
        labels << list->item(i)->text();
    qInfo("ui: chooser %s %s", qPrintable(section), qPrintable(labels.join(QLatin1Char('|'))));
}

QString PaneroChooserPlaces::traceRows() const
{
    QString rows;
    for (const QListWidget *list : {m_pinned, m_recent, m_cloud, m_devices}) {
        for (int i = 0; i < list->count() && list->isVisible(); ++i) {
            const QPoint centre = list->viewport()->mapToGlobal(list->visualItemRect(list->item(i)).center());
            rows += QStringLiteral(" %1/%2=%3,%4").arg(list->objectName().mid(7).toLower(), list->item(i)->data(LabelRole).toString()).arg(centre.x()).arg(centre.y());
        }
    }
    for (QModelIndex index = m_tree->indexAt(QPoint(1, 1)); index.isValid(); index = m_tree->indexBelow(index)) {
        const QRect row = m_tree->visualRect(index);
        if (row.top() > m_tree->viewport()->height())
            break;
        const QPoint centre = m_tree->viewport()->mapToGlobal(QPoint(qMin(row.left() + 40, m_tree->viewport()->width() - 4), row.center().y()));
        rows += QStringLiteral(" tree/%1=%2,%3").arg(index.data().toString()).arg(centre.x()).arg(centre.y());
    }
    return rows;
}
