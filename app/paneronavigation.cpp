/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneronavigation.h"
#include "ToolKit/panerocolours.h"
#include "ToolKit/panerolabel.h"
#include "ToolKit/paneropinnedfolders.h"
#include "Dialogs/paneromessage.h"
#include "FileSystem/paneropaths.h"
#include "FileSystem/panerospecialfolders.h"
#include "GUI/panerodriveactions.h"
#ifndef Q_OS_WIN // cloud drives are Linux-only (rclone, FUSE); Windows: preview 12
#include "Cloud/panerocloud.h"
#include "Cloud/paneroaddclouddialog.h"
#include "Cloud/panerooffline.h"
#include "Cloud/paneroofflinedialog.h"
#include "Cloud/panerouploads.h"
#include "Cloud/paneroconnectserverdialog.h"
#endif
#include "Panel/paneroappearance.h"
#include "panerorecent.h"
#include "paneroviewercontroller.h"

#include <QSignalBlocker>

#include "icon.h"
#include "krglobal.h"
#include "krusader.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "paneromainnotice.h"
#include "ToolKit/panerotoolchrome.h"
#include "Panel/krfiletreeview.h"
#include "Panel/krcolorcache.h"
#include "Panel/krpanel.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "Panel/panerodrivebar.h"
#ifdef Q_OS_WIN
#include "FileSystem/panerocloudfiles.h"
#include "Panel/panerowinshell.h"
#include "Panel/panerowinshellmenu.h"
#endif
#include "FileSystem/paneroslowpaths.h"
#include "GUI/panerovolumes.h"
#include "MountMan/kmountman.h"

#include <cstdio>
#include <memory>

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QLocale>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QActionGroup>
#include <QDropEvent>
#include <QMimeData>
#include <QMimeDatabase>
#include <QSplitter>
#include <QTimer>

#include <KCoreAddons/KUrlMimeData>
#include <QLabel>
#include <QListWidget>
#include <QInputDialog>
#include "Dialogs/paneropopupparts.h"
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include <KConfigCore/KConfigGroup>
#include <KXmlGui/KActionCollection>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KMessageBox>
#include <Solid/Device>
#include <Solid/StorageAccess>
#include <KIOCore/KMountPoint>
#include <Solid/StorageVolume>

namespace
{
const char *NAV_GROUP = "Panero Navigation";
const char *PIN_GROUP = "Panero Pins";
const int UrlRole = Qt::UserRole + 1;
const int UdiRole = Qt::UserRole + 2;
const int DriveLabelRole = Qt::UserRole + 3;
const QSize CloudIconSize(22, 22);

// for the window tests (PANERO_UI_TRACE): the folder tree's top-left corner
// on the screen and the height of its first row (0 while it has none)
QString treeTrace(const QTreeView *tree)
{
    const QPoint top = tree->viewport()->mapToGlobal(QPoint(0, 0));
    const QModelIndex first = tree->indexAt(QPoint(1, 1));
    return QStringLiteral(" tree=%1,%2,%3").arg(top.x()).arg(top.y()).arg(first.isValid() ? tree->visualRect(first).height() : 0);
}

QString iconForUrl(const QUrl &url)
{
    if (!url.isLocalFile())
        return url.scheme() == QLatin1String("trash") ? QStringLiteral("user-trash") : QStringLiteral("folder-network");
    const QString path = url.toLocalFile();
    const QString special = PaneroSpecialFolders::iconName(path);
    if (!special.isEmpty())
        return special; // Home, Documents, Downloads, ...
    if (path == QLatin1String("/"))
        return QStringLiteral("drive-harddisk-root");
    return QStringLiteral("inode-directory");
}

/// The icon of a pinned or recent place; on Windows the one that Explorer, the panels and
/// the folder tree show. A place that may keep us waiting (a server) gets that of its kind.
QIcon placeIcon(const QUrl &url, bool folder)
{
#ifdef Q_OS_WIN
    const QString path = url.toLocalFile();
    if (url.isLocalFile() && folder && QDir(path).isRoot())
        return PaneroWinShell::driveIcon(path);
    if (url.isLocalFile() && PaneroWinShell::useShellIcons(folder)) {
        const bool itself = folder && !PaneroSlowPaths::mayWait(path) && QFileInfo(path).isDir();
        return QIcon((itself ? PaneroWinShell::fileIcon(path, true) : PaneroWinShell::kindIcon(path, folder)).pixmap(KrFileTreeView::IconSize));
    }
#endif
    return Icon(folder ? iconForUrl(url) : QMimeDatabase().mimeTypeForFile(url.toLocalFile(), QMimeDatabase::MatchExtension).iconName());
}

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont f = label->font();
    f.setBold(true);
    label->setFont(f);
    return label;
}

/// "Nothing opened yet": quieter than an entry, but written to be read (review 10-6).
void inkHints(QListWidget *list)
{
    for (int row = 0; list && row < list->count(); ++row) {
        if (list->item(row)->flags() == Qt::NoItemFlags)
            list->item(row)->setForeground(PaneroColours::quiet(QApplication::palette()));
    }
}
} // namespace

namespace
{
QPointer<PaneroNavigationDock> s_navigationDock;
}

PaneroNavigationDock *PaneroNavigationDock::instance()
{
    return s_navigationDock.data();
}

PaneroNavigationDock::PaneroNavigationDock(QWidget *parent)
    : QDockWidget(i18n("Sidebar"), parent)
{
    setObjectName(QStringLiteral("panero_navigation_dock"));
    s_navigationDock = this;
    connect(&KrColorCache::getColorCache(), &KrColorCache::colorsRefreshed, this, [this]() {
        inkHints(m_recent);
        inkHints(m_cloud);
    });
    setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(4, 2, 2, 2);
    layout->setSpacing(3);

    // pinned folders and folder tree share a vertical splitter (drag the handle to resize)
    m_splitter = new QSplitter(Qt::Vertical, content);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(6);
    auto *pinSection = new QWidget(m_splitter);
    auto *pinLayout = new QVBoxLayout(pinSection);
    pinLayout->setContentsMargins(0, 0, 0, 0);
    pinLayout->setSpacing(2);
    auto *pinHeader = new QHBoxLayout;
    pinHeader->setSpacing(2);
    pinHeader->addWidget(sectionLabel(i18n("Pinned"), pinSection));
    pinHeader->addStretch();
    m_pinButton = new QToolButton(pinSection);
    m_pinButton->setIcon(Icon(QStringLiteral("list-add")));
    m_pinButton->setAutoRaise(true);
    m_pinButton->setToolTip(i18n("Pin the active panel's folder (or drop folders on the list)"));
    m_pinButton->setAccessibleName(i18n("Pin current folder"));
    connect(m_pinButton, &QToolButton::clicked, this, &PaneroNavigationDock::pinCurrentFolder);
    pinHeader->addWidget(m_pinButton);
    pinLayout->addLayout(pinHeader);

    m_pins = new QListWidget(pinSection);
    m_pins->setAccessibleName(i18n("Pinned folders"));
    m_pins->setContextMenuPolicy(Qt::CustomContextMenu);
    m_pins->setUniformItemSizes(true);
    m_pins->setIconSize(QSize(KrFileTreeView::IconSize, KrFileTreeView::IconSize));
    m_pins->setMinimumHeight(40);
    m_pins->setFrameShape(QFrame::NoFrame);
    // Panero: long names are shortened, never scrolled sideways (IC-5)
    m_pins->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pins->setTextElideMode(Qt::ElideRight);
    // folders dragged from the panels (or another file manager) are pinned
    m_pins->setAcceptDrops(true);
    m_pins->viewport()->setAcceptDrops(true);
    m_pins->setDropIndicatorShown(true);
    m_pins->viewport()->installEventFilter(this);
    connect(m_pins, &QListWidget::itemActivated, this, &PaneroNavigationDock::openPin);
    connect(m_pins, &QListWidget::itemClicked, this, &PaneroNavigationDock::openPin);
    connect(m_pins, &QListWidget::customContextMenuRequested, this, &PaneroNavigationDock::pinContextMenu);
    pinLayout->addWidget(m_pins, 1);

    // Recent (FM-4): folders and files used lately, Panero's and the desktop's
    m_recentSection = new QWidget(m_splitter);
    auto *recentLayout = new QVBoxLayout(m_recentSection);
    recentLayout->setContentsMargins(0, 0, 0, 0);
    recentLayout->setSpacing(2);
    auto *recentHeader = new QHBoxLayout;
    recentHeader->setSpacing(2);
    recentHeader->addWidget(sectionLabel(i18n("Recent"), m_recentSection));
    recentHeader->addStretch();
    auto *recentOptions = new QToolButton(m_recentSection);
    recentOptions->setObjectName(QStringLiteral("recentOptions"));
    recentOptions->setIcon(Icon(QStringLiteral("configure")));
    recentOptions->setAutoRaise(true);
    recentOptions->setPopupMode(QToolButton::InstantPopup);
    recentOptions->setToolTip(i18n("Recent options"));
    recentOptions->setAccessibleName(i18n("Recent options"));
    auto *recentMenu = new QMenu(recentOptions);
    recentMenu->addAction(Icon(QStringLiteral("edit-clear-history")), i18n("Clear Recent"), this, []() { PaneroRecent::self()->clear(); });
    recentMenu->addAction(Icon(QStringLiteral("view-hidden")), i18n("Hide Recent"), this, [this]() {
        PaneroRecent::setShown(false);
        loadRecent();
    });
    recentOptions->setMenu(recentMenu);
    recentHeader->addWidget(recentOptions);
    recentLayout->addLayout(recentHeader);
    m_recent = new QListWidget(m_recentSection);
    m_recent->setObjectName(QStringLiteral("recentList"));
    m_recent->setAccessibleName(i18n("Recent folders and files"));
    m_recent->setContextMenuPolicy(Qt::CustomContextMenu);
    m_recent->setUniformItemSizes(true);
    m_recent->setIconSize(QSize(KrFileTreeView::IconSize, KrFileTreeView::IconSize));
    m_recent->setMinimumHeight(30);
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // Panero: IC-5
    m_recent->setTextElideMode(Qt::ElideMiddle);
    const auto open = [this](const QListWidgetItem *item) { openRecent(item->data(UrlRole).toUrl(), item->data(UdiRole).toBool()); };
    connect(m_recent, &QListWidget::itemClicked, this, open);
    connect(m_recent, &QListWidget::itemActivated, this, open);
    connect(m_recent, &QListWidget::customContextMenuRequested, this, &PaneroNavigationDock::recentContextMenu);
    recentLayout->addWidget(m_recent, 1);
    connect(PaneroRecent::self(), &PaneroRecent::changed, this, &PaneroNavigationDock::loadRecent);

#ifndef Q_OS_WIN
    // cloud drives and servers (D-014: rclone remotes, Connect to Server), switchable
    m_cloudSection = new QWidget(m_splitter);
    auto *cloudLayout = new QVBoxLayout(m_cloudSection);
    cloudLayout->setContentsMargins(0, 0, 0, 0);
    cloudLayout->setSpacing(2);
    auto *cloudHeader = new QHBoxLayout;
    cloudHeader->setSpacing(2);
    cloudHeader->addWidget(sectionLabel(i18n("Cloud"), m_cloudSection));
    cloudHeader->addStretch();
    auto *cloudAdd = new QToolButton(m_cloudSection);
    cloudAdd->setIcon(Icon(QStringLiteral("list-add")));
    cloudAdd->setAutoRaise(true);
    cloudAdd->setPopupMode(QToolButton::InstantPopup);
    cloudAdd->setToolTip(i18n("Add a cloud drive or a server"));
    cloudAdd->setAccessibleName(i18n("Add cloud or server"));
    auto *cloudMenu = new QMenu(cloudAdd);
    cloudMenu->addAction(Icon(QStringLiteral("panero-cloud")), i18n("Add Cloud…"), this, &PaneroNavigationDock::addCloud);
    cloudMenu->addAction(Icon(QStringLiteral("network-server")), i18n("Connect to Server…"), this, [this]() {
        PaneroConnectServerDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted)
            openCloudEntry(dialog.createdEntry());
    });
    cloudAdd->setMenu(cloudMenu);
    cloudHeader->addWidget(cloudAdd);
    cloudLayout->addLayout(cloudHeader);
    m_cloud = new QListWidget(m_cloudSection);
    m_cloud->setAccessibleName(i18n("Cloud drives and servers"));
    m_cloud->setContextMenuPolicy(Qt::CustomContextMenu);
    m_cloud->setUniformItemSizes(true);
    m_cloud->setMinimumHeight(30);
    m_cloud->setFrameShape(QFrame::NoFrame);
    m_cloud->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // Panero: IC-5
    m_cloud->setTextElideMode(Qt::ElideRight);
    m_cloud->setIconSize(CloudIconSize);
    connect(m_cloud, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        openCloudEntry(PaneroCloud::instance()->entry(item->data(UrlRole).toString()));
    });
    connect(m_cloud, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        openCloudEntry(PaneroCloud::instance()->entry(item->data(UrlRole).toString()));
    });
    connect(m_cloud, &QListWidget::customContextMenuRequested, this, &PaneroNavigationDock::cloudContextMenu);
    cloudLayout->addWidget(m_cloud, 1);
    auto *cloud = PaneroCloud::instance();
    connect(cloud, &PaneroCloud::entriesChanged, this, &PaneroNavigationDock::loadCloud);
    connect(cloud, &PaneroCloud::mountTakingLonger, this, [this, cloud](const QString &id) {
        if (m_connecting && id == m_pendingCloud)
            m_connecting->setLabelText(i18n("Still connecting to %1…", cloud->entry(id).label));
    });
    connect(cloud, &PaneroCloud::mounted, this, [this](const QString &id, const QUrl &url) {
        if (m_connecting && id == m_pendingCloud) {
            m_connecting->disconnect(this);
            m_connecting->deleteLater();
        }
        loadCloud();
        if (id == m_pendingCloud) {
            m_pendingCloud.clear();
            openUrlInActivePanel(url);
        }
    });
    connect(cloud, &PaneroCloud::mountFailed, this, [this](const QString &id, const QString &message) {
        if (m_connecting && id == m_pendingCloud) {
            m_connecting->disconnect(this);
            m_connecting->deleteLater();
        }
        loadCloud();
        const bool wasPending = id == m_pendingCloud;
        if (wasPending) {
            m_pendingCloud.clear();
            updateCloudHighlight();
        }
        if (message == i18n("Cancelled.") || PaneroCloud::instance()->isQuiet(id))
            return;
        const QString left = PaneroCloud::filesLeftBehind(PaneroCloud::instance()->entry(id));
        if (!left.isEmpty()) {
            const auto answer = PaneroMessage::warningTwoActions(this, message, i18n("Cloud Drive"),
                                                                 KGuiItem(i18n("Open the Folder"), QStringLiteral("document-open-folder")),
                                                                 KStandardGuiItem::close());
            if (answer == KMessageBox::PrimaryAction)
                openUrlInActivePanel(QUrl::fromLocalFile(left));
            return;
        }
        const QString remote = id.startsWith(QLatin1String("rclone:")) ? id.mid(7) : QString();
        if (wasPending && !remote.isEmpty() && !PaneroOffline::instance()->pins(remote).isEmpty()
            && QFileInfo(PaneroOffline::mirrorRoot(remote)).isDir()) {
            const auto answer = PaneroMessage::questionTwoActions(
                this, message + QLatin1String("\n\n") + i18n("Open the folders kept on this device instead?"), i18n("Cloud Drive"),
                KGuiItem(i18n("Open Offline Files"), QStringLiteral("document-open-folder")), KStandardGuiItem::close());
            if (answer == KMessageBox::PrimaryAction)
                openUrlInActivePanel(QUrl::fromLocalFile(PaneroOffline::mirrorRoot(remote)));
            return;
        }
        PaneroMessage::error(this, message, i18n("Cloud Drive"));
    });
    connect(PaneroOffline::instance(), &PaneroOffline::changed, this, &PaneroNavigationDock::loadCloud);
    connect(cloud, &PaneroCloud::unmounted, this, &PaneroNavigationDock::loadCloud);
    connect(cloud, &PaneroCloud::folderGone, this, &PaneroNavigationDock::leaveDrive);

#else
    // Windows (D-020): the sync folders of OneDrive, Google Drive, Dropbox, ...
    // found by Panero itself (registered Cloud Files sync roots and the apps' settings)
    m_cloudSection = new QWidget(m_splitter);
    auto *cloudLayout = new QVBoxLayout(m_cloudSection);
    cloudLayout->setContentsMargins(0, 0, 0, 0);
    cloudLayout->setSpacing(2);
    cloudLayout->addWidget(sectionLabel(i18n("Cloud"), m_cloudSection));
    m_cloud = new QListWidget(m_cloudSection);
    m_cloud->setAccessibleName(i18n("Cloud folders"));
    m_cloud->setContextMenuPolicy(Qt::CustomContextMenu);
    m_cloud->setUniformItemSizes(true);
    m_cloud->setMinimumHeight(30);
    m_cloud->setFrameShape(QFrame::NoFrame);
    m_cloud->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // Panero: IC-5
    m_cloud->setTextElideMode(Qt::ElideRight);
    m_cloud->setIconSize(CloudIconSize);
    connect(m_cloud, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        openUrlInActivePanel(item->data(UrlRole).toUrl());
    });
    connect(m_cloud, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        openUrlInActivePanel(item->data(UrlRole).toUrl());
    });
    connect(m_cloud, &QListWidget::customContextMenuRequested, this, &PaneroNavigationDock::cloudContextMenu);
    cloudLayout->addWidget(m_cloud, 1);
    // an app signed in or out: look again now and then (registry and settings only)
    auto *cloudTimer = new QTimer(this);
    cloudTimer->setInterval(15000);
    connect(cloudTimer, &QTimer::timeout, this, &PaneroNavigationDock::loadCloud);
    cloudTimer->start();
#endif

    // Panero (D-045): connected phones, as the drive list shows them
    m_devicesSection = new QWidget(m_splitter);
    auto *devicesLayout = new QVBoxLayout(m_devicesSection);
    devicesLayout->setContentsMargins(0, 0, 0, 0);
    devicesLayout->setSpacing(2);
    devicesLayout->addWidget(sectionLabel(i18n("Devices"), m_devicesSection));
    m_devices = new QListWidget(m_devicesSection);
    m_devices->setAccessibleName(i18n("Phones and other devices"));
    m_devices->setUniformItemSizes(true);
    m_devices->setMinimumHeight(30);
    m_devices->setFrameShape(QFrame::NoFrame);
    m_devices->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_devices->setTextElideMode(Qt::ElideRight);
    m_devices->setIconSize(QSize(KrFileTreeView::IconSize, KrFileTreeView::IconSize));
    connect(m_devices, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        const QString id = item->data(Qt::UserRole).toString();
        for (const PaneroDrive &drive : PaneroDrives::instance()->drives()) {
            if (drive.kind == PaneroDrive::Phone && drive.id == id) {
                QPointer<PaneroNavigationDock> self(this);
                PaneroDrives::resolvePhone(drive, this, [self](const QUrl &url) {
                    if (self && url.isValid())
                        self->openUrlInActivePanel(url);
                });
            }
        }
    });
    devicesLayout->addWidget(m_devices, 1);
    m_devicesSection->hide();
    connect(PaneroDrives::instance(), &PaneroDrives::changed, this, &PaneroNavigationDock::loadDevices);

    // folder tree
    auto *treeSection = new QWidget(m_splitter);
    auto *treeLayout = new QVBoxLayout(treeSection);
    treeLayout->setContentsMargins(0, 0, 0, 0);
    treeLayout->setSpacing(2);
    auto *treeHeader = new QHBoxLayout;
    treeHeader->setSpacing(2);
    treeHeader->addWidget(sectionLabel(i18n("Folders"), treeSection));
    treeHeader->addStretch();
    auto *treeOptions = new QToolButton(treeSection);
    treeOptions->setIcon(Icon(QStringLiteral("configure")));
    treeOptions->setAutoRaise(true);
    treeOptions->setPopupMode(QToolButton::InstantPopup);
    treeOptions->setToolTip(i18n("Folder tree options"));
    treeOptions->setAccessibleName(i18n("Folder tree options"));
    treeOptions->setMenu(createTreeOptionsMenu(treeOptions));
    treeHeader->addWidget(treeOptions);
    treeLayout->addLayout(treeHeader);
    m_tree = new KrFileTreeView(treeSection);
    m_tree->setAccessibleName(i18n("Folder tree"));
    connect(m_tree, &KrFileTreeView::urlActivated, this, &PaneroNavigationDock::treeUrlActivated);
    treeLayout->addWidget(m_tree, 1);

    m_splitter->addWidget(pinSection);
    m_splitter->addWidget(m_recentSection);
    m_splitter->addWidget(m_cloudSection);
    m_splitter->addWidget(m_devicesSection);
    m_splitter->addWidget(treeSection);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 0);
    m_splitter->setStretchFactor(2, 0);
    m_splitter->setStretchFactor(3, 0);
    m_splitter->setStretchFactor(4, 1);
    m_splitter->setSizes({196, 140, 80, 60, 400}); // seven pins (FM-4), five recent rows before it scrolls

    // a right-click on a section's title: which sections the sidebar shows
    for (QLabel *title : content->findChildren<QLabel *>()) {
        if (!title->font().bold())
            continue;
        title->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(title, &QWidget::customContextMenuRequested, this, [this, title](const QPoint &pos) {
            sectionsMenu(title->mapToGlobal(pos));
        });
    }
    layout->addWidget(m_splitter, 1);

    setWidget(content);
    setMinimumWidth(170);
    // compact: no separate title bar; the toolbar's sidebar button shows/hides it
    setTitleBarWidget(new QWidget(this));
    loadPins();
    loadCloud();
    loadDevices();
    loadRecent();
    PaneroRecent::self()->refresh();
    connect(PaneroAppearance::instance(), &PaneroAppearance::settingsChanged, this, &PaneroNavigationDock::loadCloud);
    connect(PaneroAppearance::instance(), &PaneroAppearance::settingsChanged, this, &PaneroNavigationDock::loadRecent);
}

void PaneroNavigationDock::loadRecent()
{
    const bool show = PaneroRecent::shown();
    m_recentSection->setVisible(show);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // where things are once laid out, for the window tests (screen coordinates)
        QTimer::singleShot(250, this, [this]() {
            const auto centre = [](const QWidget *widget) {
                const QPoint c = widget->mapToGlobal(widget->rect().center());
                return QStringLiteral("%1,%2").arg(c.x()).arg(c.y());
            };
            QString rows;
            for (int i = 0; i < m_recent->count() && m_recentSection->isVisible(); ++i) {
                const QRect r = m_recent->visualItemRect(m_recent->item(i));
                const QPoint c = m_recent->viewport()->mapToGlobal(r.center());
                rows += QStringLiteral(" %1=%2,%3").arg(m_recent->item(i)->text()).arg(c.x()).arg(c.y());
            }
            QLabel *pinned = nullptr;
            for (QLabel *label : widget()->findChildren<QLabel *>()) {
                if (label->text() == i18n("Pinned"))
                    pinned = label;
            }
            auto *options = m_recentSection->findChild<QToolButton *>(QStringLiteral("recentOptions"));
            fprintf(stderr, "ui: recent section shown=%d options=%s pinned=%s rows:%s%s\n", m_recentSection->isVisible() ? 1 : 0,
                    qPrintable(options && options->isVisible() ? centre(options) : QStringLiteral("-")),
                    qPrintable(pinned ? centre(pinned) : QStringLiteral("-")), qPrintable(rows), qPrintable(treeTrace(m_tree)));
        });
    }
    if (!show)
        return;
    m_recent->clear();
    const QLocale locale;
    const QDate today = QDate::currentDate();
    for (const PaneroRecentList::Item &recent : PaneroRecent::self()->items()) {
        const QString path = PaneroPaths::pathOf(recent.url);
        QString name = recent.url.fileName().isEmpty() ? path : recent.url.fileName();
#ifdef Q_OS_WIN
        if (QDir(path).isRoot())
            name = PaneroWinShell::driveName(path);
#endif
        auto *item = new QListWidgetItem(placeIcon(recent.url, recent.folder), name, m_recent);
        item->setData(UrlRole, recent.url);
        item->setData(UdiRole, recent.folder); // here: a folder
        item->setSizeHint(QSize(0, KrFileTreeView::RowHeight));
        const QDateTime when = recent.when.toLocalTime();
        const QString time = when.date() == today ? locale.toString(when.time(), QLocale::ShortFormat)
                                                  : locale.toString(when, QLocale::ShortFormat);
        item->setToolTip(QStringLiteral("%1\n%2").arg(path, time));
    }
    if (m_recent->count() == 0) {
        auto *hint = new QListWidgetItem(i18n("Nothing opened yet"), m_recent);
        hint->setFlags(Qt::NoItemFlags);
        inkHints(m_recent);
    }
}

void PaneroNavigationDock::openRecent(const QUrl &url, bool folder)
{
    if (!url.isValid())
        return;
    if (folder)
        openUrlInActivePanel(url);
    else // a file: shown in its folder, the cursor on it (Enter opens it)
        PaneroViewerController::reveal(url.toLocalFile(), QSet<QString>());
    m_recent->clearSelection();
}

void PaneroNavigationDock::recentContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_recent->itemAt(pos);
    const QUrl url = item ? item->data(UrlRole).toUrl() : QUrl();
    QMenu menu(this);
    if (url.isValid()) {
        const bool folder = item->data(UdiRole).toBool();
        menu.addAction(Icon(QStringLiteral("document-open")), folder ? i18n("Open") : i18n("Show in Folder"), this, [this, url, folder]() {
            openRecent(url, folder);
        });
        if (!folder) {
            menu.addAction(Icon(QStringLiteral("system-run")), i18n("Open"), this, [url]() {
                QDesktopServices::openUrl(url);
            });
        }
        menu.addAction(Icon(QStringLiteral("list-remove")), i18n("Remove from Recent"), this, [url]() { PaneroRecent::self()->remove(url); });
        menu.addSeparator();
    }
    menu.addAction(Icon(QStringLiteral("edit-clear-history")), i18n("Clear Recent"), this, []() { PaneroRecent::self()->clear(); });
    menu.addAction(Icon(QStringLiteral("view-hidden")), i18n("Hide Recent"), this, [this]() {
        PaneroRecent::setShown(false);
        loadRecent();
    });
    menu.exec(m_recent->viewport()->mapToGlobal(pos));
}

void PaneroNavigationDock::tracePins() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    QStringList names;
    for (int i = 0; i < m_pins->count(); ++i)
        names << m_pins->item(i)->text();
    fprintf(stderr, "ui: pins %s\n", qPrintable(names.join(QLatin1Char('|'))));
}

void PaneroNavigationDock::updateRecentExcluded()
{
    QSet<QString> urls{QUrl::fromLocalFile(QDir::homePath()).toString()};
    for (int i = 0; i < m_pins->count(); ++i)
        urls << m_pins->item(i)->data(UrlRole).toUrl().toString();
    PaneroRecent::self()->setExcluded(urls);
}

void PaneroNavigationDock::sectionsMenu(const QPoint &globalPos)
{
    QMenu menu(this);
    QAction *recent = menu.addAction(i18n("Recent"));
    recent->setCheckable(true);
    recent->setChecked(PaneroRecent::shown());
    connect(recent, &QAction::toggled, this, [this](bool on) {
        PaneroRecent::setShown(on);
        loadRecent();
        if (on)
            PaneroRecent::self()->refresh();
    });
    QAction *cloud = menu.addAction(i18n("Cloud"));
    cloud->setCheckable(true);
    cloud->setChecked(KConfigGroup(krConfig, "Panero Appearance").readEntry("Show Cloud", PANERO_CLOUD_DEFAULT));
    connect(cloud, &QAction::toggled, this, [this](bool on) {
        KConfigGroup(krConfig, "Panero Appearance").writeEntry("Show Cloud", on);
        loadCloud();
    });
    menu.exec(globalPos);
}

void PaneroNavigationDock::loadDevices()
{
    m_devices->clear();
    for (const PaneroDrive &drive : PaneroDrives::instance()->drives()) {
        if (drive.kind != PaneroDrive::Phone)
            continue;
        auto *item = new QListWidgetItem(drive.icon, drive.label, m_devices);
        item->setToolTip(drive.toolTip);
        item->setData(Qt::UserRole, drive.id);
    }
    m_devicesSection->setVisible(m_devices->count() > 0);
}

#ifdef Q_OS_WIN
void PaneroNavigationDock::loadCloud()
{
    const bool show = KConfigGroup(krConfig, "Panero Appearance").readEntry("Show Cloud", PANERO_CLOUD_DEFAULT);
    const QList<PaneroCloudFiles::SyncRoot> roots = PaneroCloudFiles::syncRoots();
    // the section is there only while a cloud app is connected
    m_cloudSection->setVisible(show && !roots.isEmpty());
    QStringList signature;
    for (const PaneroCloudFiles::SyncRoot &r : roots)
        signature << r.path + QLatin1Char('|') + r.name;
    if (signature == m_cloudSignature)
        return;
    m_cloudSignature = signature;
    m_cloud->clear();
    for (const PaneroCloudFiles::SyncRoot &r : roots) {
        // the folder's own shell icon (OneDrive's cloud folder, Google Drive's drive)
        const QIcon icon = r.virtualDrive ? PaneroWinShell::driveIcon(r.path) : PaneroWinShell::fileIcon(r.path, true);
        auto *item = new QListWidgetItem(QIcon(icon.pixmap(KrFileTreeView::IconSize)), r.name, m_cloud);
        item->setData(UrlRole, QUrl::fromLocalFile(r.path));
        item->setSizeHint(QSize(0, KrFileTreeView::RowHeight));
        item->setToolTip(QDir::toNativeSeparators(r.path));
    }
    updateCloudHighlight();
}

void PaneroNavigationDock::cloudContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_cloud->itemAt(pos);
    if (!item)
        return;
    const QUrl url = item->data(UrlRole).toUrl();
    QMenu menu(this);
    QAction *open = menu.addAction(Icon(QStringLiteral("document-open-folder")), i18n("Open in Active Panel"));
    QAction *other = menu.addAction(Icon(QStringLiteral("view-split-left-right")), i18n("Open in Other Panel"));
    menu.addSeparator();
    QAction *pin = menu.addAction(Icon(QStringLiteral("pin")), i18n("Pin"));
    for (int i = 0; i < m_pins->count(); ++i) {
        if (m_pins->item(i)->data(UrlRole).toUrl().adjusted(QUrl::StripTrailingSlash) == url.adjusted(QUrl::StripTrailingSlash))
            pin->setEnabled(false); // pinned already
    }
    QAction *chosen = menu.exec(m_cloud->viewport()->mapToGlobal(pos));
    if (chosen == open) {
        openUrlInActivePanel(url);
    } else if (chosen == other && ACTIVE_PANEL) {
        KrPanel *target = ACTIVE_PANEL->otherPanel();
        target->func->openUrl(url);
        target->gui->slotFocusOnMe();
    } else if (chosen == pin) {
        pinUrl(url, item->text());
    }
}
#else

void PaneroNavigationDock::loadCloud()
{
    const bool show = KConfigGroup(krConfig, "Panero Appearance").readEntry("Show Cloud", PANERO_CLOUD_DEFAULT);
    m_cloudSection->setVisible(show);
    if (!show)
        return;
    auto *cloud = PaneroCloud::instance();
    m_cloud->clear();
    for (const PaneroCloud::Entry &e : cloud->entries()) {
        // Google Drive and OneDrive show their own icon, everything else as before
        const bool ownIcon = e.rcloneType == QLatin1String("drive") || e.rcloneType == QLatin1String("onedrive");
        const QIcon icon = e.isServer() ? Icon(QStringLiteral("network-server"))
                                        : ownIcon ? PaneroCloud::iconForType(e.rcloneType) : Icon(QStringLiteral("folder-cloud"));
        auto *item = new QListWidgetItem(icon, e.label, m_cloud);
        item->setData(UrlRole, e.id);
        item->setSizeHint(QSize(0, KrFileTreeView::RowHeight));
        QString tip = e.isServer() ? e.url.toDisplayString() : i18n("Cloud drive (rclone: %1)", e.rcloneRemote);
        if (e.isRclone()) {
            PaneroOffline *offline = PaneroOffline::instance();
            const QStringList pins = offline->pins(e.rcloneRemote);
            if (!pins.isEmpty()) {
                int problems = 0;
                for (const QString &p : pins)
                    problems += offline->status(e.rcloneRemote, p).error.isEmpty() ? 0 : 1;
                tip += QLatin1Char('\n') + i18np("1 folder kept on this device", "%1 folders kept on this device", pins.count());
                if (offline->isBusy(e.rcloneRemote))
                    tip += QLatin1Char('\n') + i18n("Synchronizing…");
                else if (problems)
                    tip += QLatin1Char('\n') + i18np("1 folder could not be synchronized", "%1 folders could not be synchronized", problems);
            }
        }
        if (cloud->isMounted(e.id))
            tip += QLatin1Char('\n') + i18n("Connected");
        else if (cloud->isMounting(e.id))
            tip += QLatin1Char('\n') + i18n("Connecting…");
        item->setToolTip(tip);
        if (cloud->isMounting(e.id))
            item->setText(i18nc("cloud entry while connecting", "%1 (connecting…)", e.label));
    }
    if (m_cloud->count() == 0) {
        auto *hint = new QListWidgetItem(i18n("Add a cloud drive with +"), m_cloud);
        hint->setFlags(Qt::NoItemFlags);
        inkHints(m_cloud);
    }
    updateCloudHighlight();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // where the drives are once laid out, for the window tests (screen coordinates)
        QTimer::singleShot(250, this, [this]() {
            QString rows;
            for (int i = 0; i < m_cloud->count(); ++i) {
                const QString id = m_cloud->item(i)->data(UrlRole).toString();
                if (id.isEmpty())
                    continue;
                const QPoint c = m_cloud->viewport()->mapToGlobal(m_cloud->visualItemRect(m_cloud->item(i)).center());
                rows += QStringLiteral(" %1=%2,%3").arg(id).arg(c.x()).arg(c.y());
            }
            fprintf(stderr, "ui: cloud rows%s%s\n", qPrintable(rows), qPrintable(treeTrace(m_tree)));
        });
    }
}

void PaneroNavigationDock::addCloud()
{
    PaneroAddCloudDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted)
        openCloudEntry(dialog.createdEntry());
}

void PaneroNavigationDock::openCloudEntry(const PaneroCloud::Entry &entry)
{
    auto *cloud = PaneroCloud::instance();
    if (entry.id.isEmpty())
        return;
    if (entry.isServer()) {
        openUrlInActivePanel(cloud->urlFor(entry, this));
        return;
    }
    if (cloud->isMounted(entry.id)) {
        openUrlInActivePanel(cloud->urlFor(entry, this));
        return;
    }
    if (!cloud->ensureRclone(this))
        return;
    m_pendingCloud = entry.id;
    cloud->mount(entry);
    loadCloud();
    // connecting takes a few seconds: a small window instead of a frozen look
    if (cloud->isMounting(entry.id)) {
        delete m_connecting;
        m_connecting = new QProgressDialog(i18n("Connecting to %1…", entry.label), i18n("Cancel"), 0, 0, this);
        m_connecting->setWindowTitle(i18n("Cloud Drive"));
        m_connecting->setMinimumDuration(400);
        m_connecting->setAutoClose(false);
        m_connecting->setAutoReset(false);
        const QString id = entry.id;
        connect(m_connecting.data(), &QProgressDialog::canceled, this, [this, id]() {
            if (m_pendingCloud == id)
                m_pendingCloud.clear();
            PaneroCloud::instance()->cancelMount(id);
        });
    }
}

void PaneroNavigationDock::cloudContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_cloud->itemAt(pos);
    auto *cloud = PaneroCloud::instance();
    const PaneroCloud::Entry entry = item ? cloud->entry(item->data(UrlRole).toString()) : PaneroCloud::Entry();
    QMenu menu(this);
    QAction *open = nullptr, *disconnect = nullptr, *remove = nullptr, *offlineFiles = nullptr, *openOffline = nullptr, *rename = nullptr,
            *ownClient = nullptr;
    if (!entry.id.isEmpty()) {
        open = menu.addAction(Icon(QStringLiteral("document-open-folder")), i18n("Open in Active Panel"));
        if (entry.isRclone()) {
            if (!PaneroOffline::instance()->pins(entry.rcloneRemote).isEmpty())
                openOffline = menu.addAction(Icon(QStringLiteral("document-open-folder")), i18n("Open Offline Files"));
            offlineFiles = menu.addAction(Icon(QStringLiteral("configure")), i18n("Offline Files…"));
        }
        if (entry.isRclone() && cloud->isMounted(entry.id))
            disconnect = menu.addAction(Icon(QStringLiteral("media-eject")), i18n("Disconnect"));
        rename = menu.addAction(Icon(QStringLiteral("edit-rename")), i18n("Rename…"));
        if (entry.isRclone() && entry.rcloneType == QLatin1String("drive"))
            ownClient = menu.addAction(Icon(QStringLiteral("speedometer")), i18n("Use Own Google Client ID (Faster)…"));
        menu.addSeparator();
        remove = menu.addAction(Icon(QStringLiteral("list-remove")), entry.isRclone() ? i18n("Sign Out and Remove…") : i18n("Remove…"));
        menu.addSeparator();
    }
    QAction *addCloud = menu.addAction(Icon(QStringLiteral("panero-cloud")), i18n("Add Cloud…"));
    QAction *addServer = menu.addAction(Icon(QStringLiteral("network-server")), i18n("Connect to Server…"));
    QAction *signOutAll = nullptr;
    for (const PaneroCloud::Entry &e : cloud->entries()) {
        if (e.isRclone()) {
            menu.addSeparator();
            signOutAll = menu.addAction(Icon(QStringLiteral("system-log-out")), i18n("Sign Out of All Clouds…"));
            break;
        }
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) { // window tests choose an entry by its place
        QStringList texts;
        for (const QAction *action : menu.actions()) {
            if (!action->isSeparator())
                texts << action->text();
        }
        fprintf(stderr, "ui: cloud menu: %s\n", qPrintable(texts.join(QLatin1Char('|'))));
    }
    QAction *chosen = menu.exec(m_cloud->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    if (chosen == open) {
        openCloudEntry(entry);
    } else if (chosen == disconnect) {
        const PaneroUploads::Answer uploads = PaneroUploads::letFinish(this, {entry.id}, PaneroUploads::Before::Disconnect);
        if (uploads == PaneroUploads::Answer::Anyway)
            cloud->unmountNow(entry.id);
        else if (uploads == PaneroUploads::Answer::Uploaded)
            cloud->unmount(entry.id);
    } else if (chosen && chosen == ownClient) {
        if (PaneroAddCloudDialog::useOwnGoogleClient(this, entry))
            PaneroMessage::information(this, i18n("%1 now uses your own Google client ID.", entry.label));
    } else if (chosen && chosen == rename) {
        // only the name shown in Panero: the account, its files and the
        // offline copies are not touched
        bool ok = false;
        PaneroFieldPopup ask(this, i18n("Rename “%1”", entry.label), i18n("The name shown in Panero. The drive and its files do not change."),
                             QIcon::fromTheme(QStringLiteral("edit-rename")));
        ask.field()->setText(entry.label);
        ask.setVerb(i18n("Rename"), QIcon::fromTheme(QStringLiteral("edit-rename")));
        const QString name = ask.ask(&ok).trimmed();
        if (ok && !name.isEmpty() && name != entry.label) {
            cloud->setLabel(entry, name);
            // panels showing the drive pick up the new name (drive button)
            if (ACTIVE_PANEL) {
                ACTIVE_FUNC->refresh();
                if (OTHER_PANEL)
                    OTHER_FUNC->refresh();
            }
        }
    } else if (chosen && chosen == openOffline) {
        openUrlInActivePanel(QUrl::fromLocalFile(PaneroOffline::mirrorRoot(entry.rcloneRemote)));
    } else if (chosen && chosen == offlineFiles) {
        showOfflineFiles(entry.id);
    } else if (chosen && chosen == signOutAll) {
        cloud->signOutAll(this);
    } else if (chosen == remove) {
        cloud->confirmAndRemove(this, entry);
    } else if (chosen == addCloud) {
        PaneroNavigationDock::addCloud();
    } else if (chosen == addServer) {
        PaneroConnectServerDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted)
            openCloudEntry(dialog.createdEntry());
    }
}

void PaneroNavigationDock::showOfflineFiles(const QString &id)
{
    const PaneroCloud::Entry entry = PaneroCloud::instance()->entry(id);
    if (!entry.isRclone())
        return;
    PaneroOfflineDialog dialog(entry.rcloneRemote, entry.label, this);
    dialog.exec();
    if (dialog.urlToOpen().isValid())
        openUrlInActivePanel(dialog.urlToOpen());
}

// A drive is not connected any more: what a panel still shows of it is not there, and
// what is put there would not reach the drive. Every tab in it goes to the home folder.
void PaneroNavigationDock::leaveDrive(const QString &id, const QString &label, const QString &dir, bool byItself)
{
    if (!MAIN_VIEW)
        return;
    int left = 0;
    for (PanelManager *side : {LEFT_MNG, RIGHT_MNG}) {
        const int tabs = side ? side->tabCount() : 0; // a locked tab would open a new one
        for (int i = 0; i < tabs; ++i) {
            ListPanel *panel = side->tabAt(i);
            const QString path = panel ? panel->virtualPath().path() : QString(); // also in an archive there
            if (path != dir && !path.startsWith(dir + QLatin1Char('/')))
                continue;
            if (panel->isLocked())
                panel->setTabState(ListPanel::TabState::DEFAULT);
            panel->func->openAlone(QUrl::fromLocalFile(QDir::homePath()));
            ++left;
        }
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: cloud drive gone %s tabs=%d by itself=%d\n", qPrintable(id), left, byItself ? 1 : 0);
    if (left == 0 && !byItself)
        return;
    if (PaneroNotice *notice = PaneroMainNotice::get()) {
        const QPointer<PaneroNavigationDock> self(this);
        notice->showMessage(byItself ? i18n("The connection to %1 ended", label) : i18n("%1 is disconnected", label), i18n("Connect Again"), [self, id]() {
            if (self)
                self->openCloudEntry(PaneroCloud::instance()->entry(id));
        });
    }
}

#endif // !Q_OS_WIN

void PaneroNavigationDock::activeLocationChanged(const QUrl &url, bool leftPanel)
{
    Q_UNUSED(leftPanel)
    const bool changed = url != m_currentUrl;
    m_currentUrl = url;
    if (changed)
        PaneroRecent::self()->noteFolder(url);
    updatePinHighlight();
    updateCloudHighlight();
    if (changed && isVisible())
        m_tree->setCurrentUrl(url);
}

void PaneroNavigationDock::updatePinHighlight()
{
    // a pin is highlighted only while exactly its folder is shown (not a subfolder)
    const QUrl current = m_currentUrl.adjusted(QUrl::StripTrailingSlash);
    QListWidgetItem *match = nullptr;
    for (int i = 0; i < m_pins->count() && !match; ++i) {
        if (m_pins->item(i)->data(UrlRole).toUrl().adjusted(QUrl::StripTrailingSlash) == current)
            match = m_pins->item(i);
    }
    const QSignalBlocker blocker(m_pins);
    if (match) {
        m_pins->setCurrentItem(match);
    } else {
        m_pins->clearSelection();
        m_pins->setCurrentRow(-1);
    }
}

void PaneroNavigationDock::updateCloudHighlight()
{
    // stays selected while the active panel is anywhere inside the drive (or
    // in its offline copies), deselected as soon as it is somewhere else
#ifdef Q_OS_WIN
    if (!m_cloud)
        return;
    QListWidgetItem *match = nullptr;
    if (m_currentUrl.isLocalFile()) {
        const QString path = m_currentUrl.toLocalFile();
        int best = -1;
        for (int i = 0; i < m_cloud->count(); ++i) {
            const QString root = m_cloud->item(i)->data(UrlRole).toUrl().toLocalFile();
            if (PaneroCloudFiles::isInside(path, root) && root.length() > best) {
                best = root.length();
                match = m_cloud->item(i);
            }
        }
    }
    const QSignalBlocker blocker(m_cloud);
    if (match) {
        m_cloud->setCurrentItem(match);
    } else {
        m_cloud->clearSelection();
        m_cloud->setCurrentRow(-1);
    }
#else
    if (!m_cloud)
        return;
    QString remote;
    if (m_currentUrl.isLocalFile()) {
        QString rel;
        bool mirror = false;
        if (!PaneroOffline::instance()->cloudPath(m_currentUrl.toLocalFile(), &remote, &rel, &mirror))
            remote.clear();
    }
    QListWidgetItem *match = nullptr;
    auto *cloud = PaneroCloud::instance();
    for (const PaneroCloud::Entry &e : cloud->entries()) {
        bool inside = false;
        if (e.isRclone()) {
            inside = !remote.isEmpty() && remote == e.rcloneRemote;
        } else if (e.isServer() && e.url.isValid() && !m_currentUrl.isLocalFile()) {
            const QString base = e.url.adjusted(QUrl::StripTrailingSlash).path();
            const QString path = m_currentUrl.adjusted(QUrl::StripTrailingSlash).path();
            inside = m_currentUrl.scheme() == e.url.scheme() && m_currentUrl.host() == e.url.host()
                && m_currentUrl.port() == e.url.port() && (base.isEmpty() || path == base || path.startsWith(base + QLatin1Char('/')));
        }
        if (!inside)
            continue;
        for (int i = 0; i < m_cloud->count() && !match; ++i) {
            if (m_cloud->item(i)->data(UrlRole).toString() == e.id)
                match = m_cloud->item(i);
        }
        break;
    }
    // a drive that is still connecting after a click stays selected meanwhile
    for (int i = 0; i < m_cloud->count() && !match && !m_pendingCloud.isEmpty(); ++i) {
        if (m_cloud->item(i)->data(UrlRole).toString() == m_pendingCloud)
            match = m_cloud->item(i);
    }
    const QSignalBlocker blocker(m_cloud);
    if (match) {
        m_cloud->setCurrentItem(match);
    } else {
        m_cloud->clearSelection();
        m_cloud->setCurrentRow(-1);
    }
#endif
}

void PaneroNavigationDock::showEvent(QShowEvent *event)
{
    QDockWidget::showEvent(event);
    // the tree is only updated while visible: catch up with the active panel
    if (m_currentUrl.isValid())
        m_tree->setCurrentUrl(m_currentUrl);
}

void PaneroNavigationDock::treeUrlActivated(const QUrl &url)
{
    openUrlInActivePanel(url);
}

void PaneroNavigationDock::openUrlInActivePanel(const QUrl &url)
{
    if (!url.isValid() || !ACTIVE_PANEL)
        return;
    ACTIVE_FUNC->openUrl(url);
    ACTIVE_PANEL->gui->slotFocusOnMe();
}

void PaneroNavigationDock::pinCurrentFolder()
{
    if (!ACTIVE_PANEL)
        return;
    pinUrl(ACTIVE_PANEL->virtualPath());
}

bool PaneroNavigationDock::pinUrl(const QUrl &folderUrl, const QString &label)
{
    takeOtherPins(); // first, so the new one is the last in the list
    Pin pin;
    pin.url = folderUrl.adjusted(QUrl::StripTrailingSlash);
    if (!pin.url.isValid())
        return false;
    for (int i = 0; i < m_pins->count(); ++i) {
        if (m_pins->item(i)->data(UrlRole).toUrl() == pin.url)
            return false; // already pinned
    }
    pin.label = pin.url.isLocalFile() ? QFileInfo(pin.url.toLocalFile()).fileName() : pin.url.fileName();
    if (!label.isEmpty())
        pin.label = label;
    if (pin.label.isEmpty())
        pin.label = pin.url.toDisplayString(QUrl::PreferLocalFile);
    if (pin.url.isLocalFile()) {
        const QString udi = krMtMan.findUdiForPath(pin.url.toLocalFile(), Solid::DeviceInterface::StorageAccess);
        if (!udi.isEmpty()) {
            Solid::Device device(udi);
            pin.driveUdi = udi;
            pin.driveLabel = device.description();
        }
    }
    addPin(pin);
    savePins();
    updatePinHighlight();
    return true;
}

QMenu *PaneroNavigationDock::createTreeOptionsMenu(QWidget *parent)
{
    // Panero offers two clear starting points instead of upstream's three modes:
    //  Home: the tree starts at Home, or at the drive / "/" when outside Home
    //        (upstream "start from place"), and Whole file system: always "/".
    auto *menu = new QMenu(parent);
    auto *group = new QActionGroup(menu);
    QAction *home = menu->addAction(Icon(QStringLiteral("user-home")), i18n("Start at Home"));
    home->setToolTip(i18n("Outside Home the tree starts at that drive or at /"));
    QAction *root = menu->addAction(Icon(QStringLiteral("drive-harddisk-root")), i18n("Start at the Whole File System (/)"));
    for (QAction *a : {home, root}) {
        a->setCheckable(true);
        group->addAction(a);
    }
    menu->setToolTipsVisible(true);

    connect(menu, &QMenu::aboutToShow, this, [this, home, root]() {
        const KConfigGroup g = treeConfig();
        const bool fromRoot = !g.readEntry("StartFromPlace", true) && !g.readEntry("StartFromCurrent", false);
        root->setChecked(fromRoot);
        home->setChecked(!fromRoot);
    });
    auto apply = [this, root]() {
        KConfigGroup g = treeConfig();
        g.writeEntry("StartFromPlace", !root->isChecked());
        g.writeEntry("StartFromCurrent", false);
        g.writeEntry("BriefMode", true);
        m_tree->restoreSettings(KConfigGroup(krConfig, "Panero Navigation Tree"));
        if (m_currentUrl.isValid())
            m_tree->setCurrentUrl(m_currentUrl);
    };
    connect(group, &QActionGroup::triggered, this, apply);
    return menu;
}

KConfigGroup PaneroNavigationDock::treeConfig() const
{
    KConfigGroup navTree(krConfig, "Panero Navigation Tree");
    return KConfigGroup(&navTree, "TreeView");
}

bool PaneroNavigationDock::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_pins->viewport())
        return QDockWidget::eventFilter(watched, event);
    switch (event->type()) {
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *e = static_cast<QDropEvent *>(event);
        if (e->mimeData()->hasUrls()) {
            e->setDropAction(Qt::LinkAction);
            e->accept();
            return true;
        }
        return false;
    }
    case QEvent::Drop: {
        auto *e = static_cast<QDropEvent *>(event);
        int pinned = 0;
        for (const QUrl &url : KUrlMimeData::urlsFromMimeData(e->mimeData())) {
            // local: only folders; remote locations are pinned as given
            if (url.isLocalFile() && !QFileInfo(url.toLocalFile()).isDir())
                continue;
            if (pinUrl(url))
                ++pinned;
        }
        e->setDropAction(Qt::LinkAction);
        e->accept();
        return true;
    }
    default:
        return false;
    }
}

void PaneroNavigationDock::addPin(const Pin &pin)
{
    auto *item = new QListWidgetItem(placeIcon(pin.url, true), pin.label, m_pins);
    item->setData(UrlRole, pin.url);
    item->setSizeHint(QSize(0, KrFileTreeView::RowHeight));
    item->setData(UdiRole, pin.driveUdi);
    item->setData(DriveLabelRole, pin.driveLabel);
    QString tip = pin.url.toDisplayString(QUrl::PreferLocalFile);
    if (!pin.driveLabel.isEmpty())
        tip += QLatin1Char('\n') + i18n("Drive: %1", pin.driveLabel);
    item->setToolTip(tip);
}

PaneroNavigationDock::Pin PaneroNavigationDock::pinFromItem(const QListWidgetItem *item) const
{
    Pin pin;
    pin.url = item->data(UrlRole).toUrl();
    pin.label = item->text();
    pin.driveUdi = item->data(UdiRole).toString();
    pin.driveLabel = item->data(DriveLabelRole).toString();
    return pin;
}

bool PaneroNavigationDock::tryMountAndOpen(const Pin &pin)
{
    if (pin.driveUdi.isEmpty())
        return false;
    Solid::Device device(pin.driveUdi);
    auto *access = device.is<Solid::StorageAccess>() ? device.as<Solid::StorageAccess>() : nullptr;
    if (!device.isValid() || !access || access->isAccessible())
        return false;
    const QUrl url = pin.url;
    PaneroVolumes::mount(pin.driveUdi, this, [this, url](const QString &) { openUrlInActivePanel(url); });
    return true;
}

void PaneroNavigationDock::openPin(QListWidgetItem *item)
{
    if (!item)
        return;
    const Pin pin = pinFromItem(item);
    // remote pins: KIO reports errors in the panel. A folder of a cloud drive: the panel
    // connects the drive first; a look at it here would wait for the network
    if (!pin.url.isLocalFile() || PaneroSlowPaths::isSlowPath(pin.url.toLocalFile())
        || QFileInfo(pin.url.toLocalFile()).isDir()) {
        openUrlInActivePanel(pin.url);
        return;
    }

    // local folder is missing: drive unplugged / not mounted, or folder removed
    Solid::Device device(pin.driveUdi);
    const bool canMount = device.isValid() && device.is<Solid::StorageAccess>()
                          && !device.as<Solid::StorageAccess>()->isAccessible();
    QString message = i18n("<p>The pinned folder <b>%1</b> is not available.</p>",
                           pin.url.toDisplayString(QUrl::PreferLocalFile).toHtmlEscaped());
    if (canMount)
        message += i18n("<p>The drive <b>%1</b> is connected but not mounted.</p>", pin.driveLabel.toHtmlEscaped());
    else if (!pin.driveLabel.isEmpty())
        message += i18n("<p>It is on the drive <b>%1</b>, which may be disconnected.</p>", pin.driveLabel.toHtmlEscaped());

    const auto answer = PaneroMessage::warningTwoActionsCancel(
        this, message, i18n("Pinned Folder Unavailable"),
        canMount ? KGuiItem(i18n("Mount and Open"), QStringLiteral("media-mount")) : KGuiItem(i18n("Retry"), QStringLiteral("view-refresh")),
        KGuiItem(i18n("Unpin"), QStringLiteral("list-remove")));
    if (answer == KMessageBox::PrimaryAction) {
        if (canMount)
            tryMountAndOpen(pin);
        else
            openPin(item); // retry
    } else if (answer == KMessageBox::SecondaryAction) {
        delete item;
        savePins();
    }
}

void PaneroNavigationDock::pinContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_pins->itemAt(pos);
#ifdef Q_OS_WIN
    // a pinned drive: Explorer's drive menu (Properties, Format, Eject, BitLocker, ...)
    // with Panero's items on top; the shell's "Open" opens it in the active panel
    const QUrl pinned = item ? item->data(UrlRole).toUrl() : QUrl();
    const QString drivePath = pinned.isLocalFile() ? QDir::cleanPath(pinned.toLocalFile()) : QString();
    if (drivePath.size() <= 3 && drivePath.size() >= 2 && drivePath.at(1) == QLatin1Char(':')) {
        QMenu panero(this);
        QAction *other = panero.addAction(Icon(QStringLiteral("view-split-left-right")), i18n("Open in Other Panel"));
        QAction *up = panero.addAction(Icon(QStringLiteral("go-up")), i18n("Move Up"));
        QAction *down = panero.addAction(Icon(QStringLiteral("go-down")), i18n("Move Down"));
        panero.addSeparator();
        QAction *unpin = panero.addAction(Icon(QStringLiteral("list-remove")), i18n("Unpin"));
        QAction open(this);
        QAction *chosen = nullptr;
        if (PaneroWinShell::execItemMenu(this, drivePath, &panero, m_pins->viewport()->mapToGlobal(pos), &chosen, &open)) {
            if (chosen == &open) {
                openPin(item);
            } else if (chosen == other && ACTIVE_PANEL) {
                KrPanel *target = ACTIVE_PANEL->otherPanel();
                target->func->openUrl(pinned);
                target->gui->slotFocusOnMe();
            } else if (chosen == unpin) {
                delete item;
                savePins();
            } else if (chosen == up || chosen == down) {
                const int row = m_pins->row(item);
                const int target = chosen == up ? row - 1 : row + 1;
                if (target >= 0 && target < m_pins->count()) {
                    m_pins->insertItem(target, m_pins->takeItem(row));
                    m_pins->setCurrentRow(target);
                    savePins();
                }
            }
            return;
        }
    }
#endif
    QMenu menu(this);
    QAction *open = nullptr, *unpin = nullptr, *up = nullptr, *down = nullptr;
    if (item) {
        open = menu.addAction(Icon(QStringLiteral("document-open-folder")), i18n("Open in Active Panel"));
        up = menu.addAction(Icon(QStringLiteral("go-up")), i18n("Move Up"));
        down = menu.addAction(Icon(QStringLiteral("go-down")), i18n("Move Down"));
        menu.addSeparator();
        unpin = menu.addAction(Icon(QStringLiteral("list-remove")), i18n("Unpin"));
        menu.addSeparator();
#ifndef Q_OS_WIN
        // a pinned drive (USB stick, partition, "/"): its system actions (D-022)
        const QString udi = item->data(UdiRole).toString();
        const QUrl url = item->data(UrlRole).toUrl();
        bool drive = !udi.isEmpty();
        if (!drive && url.isLocalFile()) {
            const KMountPoint::Ptr mp = KMountPoint::currentMountPoints().findByPath(url.toLocalFile());
            drive = mp && QDir::cleanPath(mp->mountPoint()) == QDir::cleanPath(url.toLocalFile());
        }
        if (drive && PaneroDriveActions::addTo(&menu, udi, url.isLocalFile() ? url.toLocalFile() : QString(), this) > 0)
            menu.addSeparator();
#endif
    }
    QAction *pinCurrent = menu.addAction(Icon(QStringLiteral("list-add")), i18n("Pin Active Panel's Folder"));
    QAction *chosen = menu.exec(m_pins->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    if (chosen == open) {
        openPin(item);
    } else if (chosen == unpin) {
        delete item;
        savePins();
    } else if (chosen == up || chosen == down) {
        const int row = m_pins->row(item);
        const int target = chosen == up ? row - 1 : row + 1;
        if (target >= 0 && target < m_pins->count()) {
            m_pins->insertItem(target, m_pins->takeItem(row));
            m_pins->setCurrentRow(target);
            savePins();
        }
    } else if (chosen == pinCurrent) {
        pinCurrentFolder();
    }
}

QList<PaneroNavigationDock::Pin> PaneroNavigationDock::pinsIn(const KConfigGroup &group)
{
    const QStringList urls = group.readEntry("Urls", QStringList());
    const QStringList labels = group.readEntry("Labels", QStringList());
    const QStringList udis = group.readEntry("Drive Udis", QStringList());
    const QStringList drives = group.readEntry("Drive Labels", QStringList());
    QList<Pin> pins;
    for (int i = 0; i < urls.size(); ++i) {
        Pin pin;
        pin.url = QUrl(urls[i]);
        pin.label = labels.value(i, pin.url.fileName());
        pin.driveUdi = udis.value(i);
        pin.driveLabel = drives.value(i);
        if (pin.url.isValid())
            pins << pin;
    }
    return pins;
}

void PaneroNavigationDock::takeOtherPins()
{
    // from the file itself: the settings in memory are as old as this program
    const KConfig file(krConfig->name(), KConfig::SimpleConfig);
    const KConfigGroup group(&file, PIN_GROUP);
    if (!group.hasKey("Urls"))
        return; // never saved
    QSet<QUrl> theirs, mine;
    const QList<Pin> pins = pinsIn(group);
    for (const Pin &pin : pins)
        theirs << pin.url;
    for (int i = m_pins->count() - 1; i >= 0; --i) {
        const QUrl url = m_pins->item(i)->data(UrlRole).toUrl();
        if (m_savedPins.contains(url) && !theirs.contains(url))
            delete m_pins->takeItem(i); // unpinned there
        else
            mine << url;
    }
    for (const Pin &pin : pins) {
        if (!mine.contains(pin.url) && !m_savedPins.contains(pin.url))
            addPin(pin); // pinned there
    }
    m_savedPins = theirs;
}

void PaneroNavigationDock::savePins()
{
    takeOtherPins();
    KConfigGroup g(krConfig, PIN_GROUP);
    QStringList urls, labels, udis, drives;
    m_savedPins.clear();
    for (int i = 0; i < m_pins->count(); ++i) {
        const QListWidgetItem *item = m_pins->item(i);
        m_savedPins << item->data(UrlRole).toUrl();
        urls << item->data(UrlRole).toUrl().toString();
        labels << item->text();
        udis << item->data(UdiRole).toString();
        drives << item->data(DriveLabelRole).toString();
    }
    g.writeEntry("Urls", urls);
    g.writeEntry("Labels", labels);
    g.writeEntry("Drive Udis", udis);
    g.writeEntry("Drive Labels", drives);
    g.sync();
    updateRecentExcluded();
    tracePins();
}

QList<QPair<QUrl, QString>> PaneroNavigationDock::defaultPins()
{
    QList<QPair<QUrl, QString>> pins;
    pins << qMakePair(QUrl::fromLocalFile(QDir::homePath()), i18n("Home"));
    // the desktop's own folders (shared with Panero's file chooser, Q8 of p30-dev1)
    pins << PaneroPinnedFolders::desktopFolders();
#ifdef Q_OS_WIN
    // Windows: the drives of "This PC" too
    for (const PaneroWinShell::Drive &drive : PaneroWinShell::drives()) {
        if (!QStorageInfo(drive.rootPath).isReady())
            continue; // empty card reader or DVD drive
        pins << qMakePair(QUrl::fromLocalFile(drive.rootPath), drive.name);
    }
#endif
    return pins;
}

void PaneroNavigationDock::loadPins()
{
    m_pins->clear();
    m_savedPins.clear();
    const KConfigGroup g(krConfig, PIN_GROUP);
    if (!g.hasKey("Urls")) {
        // first start: a sensible default; the first-start assistant may have left some out
        const QStringList leftOut = g.readEntry("Left Out Defaults", QStringList());
        for (const auto &place : defaultPins()) {
            if (leftOut.contains(place.first.toString()))
                continue;
            Pin pin;
            pin.url = place.first;
            pin.label = place.second;
            addPin(pin);
            m_savedPins << pin.url;
        }
        importBookmarksOnce();
        updateRecentExcluded();
        tracePins();
        return;
    }
    for (const Pin &pin : pinsIn(g)) {
        addPin(pin);
        m_savedPins << pin.url;
    }
    importBookmarksOnce();
    updateRecentExcluded();
    tracePins();
}

namespace
{
void collectBookmarks(const QDomElement &parent, QList<QPair<QUrl, QString>> *out, const QString &prefix = QString())
{
    for (QDomElement e = parent.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
        if (e.tagName() == QLatin1String("folder")) {
            // Pinned is one flat list; the group's name stays in front, so two "Reports"
            // from different groups can be told apart (UX-13, D-045)
            const QString group = e.firstChildElement(QStringLiteral("title")).text().trimmed();
            collectBookmarks(e, out, group.isEmpty() ? prefix : prefix + group + QStringLiteral(" / "));
        } else if (e.tagName() == QLatin1String("bookmark") && e.hasAttribute(QStringLiteral("href"))) {
            const QUrl url = QUrl::fromUserInput(e.attribute(QStringLiteral("href")), QString(), QUrl::AssumeLocalFile);
            const QString title = e.firstChildElement(QStringLiteral("title")).text();
            if (url.isValid() && !url.isRelative())
                out->append({url, title.isEmpty() ? QString() : prefix + title});
        }
    }
}
} // namespace

int PaneroNavigationDock::importBookmarks(const QString &bookmarksFile, QList<QPair<QUrl, QString>> *pins)
{
    QFile file(bookmarksFile);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray data = file.readAll();
    file.close();
    QDomDocument doc;
    if (!doc.setContent(data))
        return 0;
    const QString backup = bookmarksFile + QStringLiteral(".before-pinned");
    if (!QFileInfo::exists(backup))
        QFile::copy(bookmarksFile, backup);
    QList<QPair<QUrl, QString>> found;
    collectBookmarks(doc.documentElement(), &found);
    int added = 0;
    for (const auto &bookmark : qAsConst(found)) {
        const QUrl url = bookmark.first.adjusted(QUrl::StripTrailingSlash);
        bool known = false;
        for (const auto &pin : qAsConst(*pins))
            known = known || pin.first.adjusted(QUrl::StripTrailingSlash) == url;
        if (known)
            continue;
        pins->append({url, bookmark.second});
        ++added;
    }
    return added;
}

void PaneroNavigationDock::importBookmarksOnce()
{
    KConfigGroup g(krConfig, PIN_GROUP);
    if (g.readEntry("Bookmarks Imported", false))
        return;
    g.writeEntry("Bookmarks Imported", true);
    const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/panero/krbookmarks.xml");
    QList<QPair<QUrl, QString>> pins;
    for (int i = 0; i < m_pins->count(); ++i)
        pins.append({m_pins->item(i)->data(UrlRole).toUrl(), m_pins->item(i)->text()});
    const int before = pins.size();
    if (importBookmarks(file, &pins) > 0) {
        for (int i = before; i < pins.size(); ++i) {
            Pin pin;
            pin.url = pins[i].first;
            pin.label = pins[i].second;
            if (pin.label.isEmpty())
                pin.label = pin.url.isLocalFile() ? QFileInfo(pin.url.toLocalFile()).fileName() : pin.url.fileName();
            if (pin.label.isEmpty())
                pin.label = pin.url.toDisplayString(QUrl::PreferLocalFile);
            addPin(pin);
        }
        savePins();
    }
    g.sync();
}

void PaneroNavigationDock::fillPinMenu(QMenu *menu, const std::function<void(const QUrl &)> &open)
{
    for (int i = 0; i < m_pins->count(); ++i) {
        QListWidgetItem *item = m_pins->item(i);
        QAction *action = menu->addAction(item->icon(), paneroLabel(item->text()));
        action->setToolTip(item->toolTip());
        const QUrl url = item->data(UrlRole).toUrl();
        QPointer<QListWidget> pins(m_pins);
        connect(action, &QAction::triggered, this, [this, url, open, pins]() {
            if (url.isLocalFile() && !QFileInfo(url.toLocalFile()).isDir()) {
                // missing folder: the sidebar's way (mount the drive, retry or unpin)
                for (int row = 0; pins && row < pins->count(); ++row) {
                    if (pins->item(row)->data(UrlRole).toUrl() == url) {
                        openPin(pins->item(row));
                        return;
                    }
                }
            }
            if (open)
                open(url);
            else
                openUrlInActivePanel(url);
        });
    }
    if (m_pins->count() == 0)
        menu->addAction(i18n("No pinned folders"))->setEnabled(false);
    menu->addSeparator();
    QAction *pin = menu->addAction(Icon(QStringLiteral("list-add")), i18n("Pin Current Folder"));
    if (QAction *add = krApp ? krApp->actionCollection()->action(QStringLiteral("add bookmark")) : nullptr)
        pin->setShortcut(add->shortcut()); // shown in the menu; the action itself has the key
    connect(pin, &QAction::triggered, this, &PaneroNavigationDock::pinCurrentFolder);
    QAction *sidebar = menu->addAction(Icon(QStringLiteral("view-list-tree")), i18n("Show Pinned Folders in the Sidebar"));
    connect(sidebar, &QAction::triggered, this, [this]() {
        show();
        raise();
    });
}

void PaneroNavigationDock::saveSettings() const
{
    KConfigGroup g(krConfig, NAV_GROUP);
    g.writeEntry("Visible", isVisible());
    g.writeEntry("Width", width());
    m_tree->saveSettings(KConfigGroup(krConfig, "Panero Navigation Tree"));
    g.writeEntry("Splitter Sections 5", m_splitter->saveState()); // Panero: with Recent (FM-4) and Devices (D-045)
}

void PaneroNavigationDock::restoreSettings()
{
    const KConfigGroup g(krConfig, NAV_GROUP);
    // Panero default: root the tree at the nearest place (e.g. Home) instead of "/"
    KConfigGroup navTree(krConfig, "Panero Navigation Tree");
    KConfigGroup treeGroup(&navTree, "TreeView");
    if (!treeGroup.hasKey("StartFromPlace") || treeGroup.readEntry("StartFromCurrent", false)) {
        // Panero offers Home (start from place) or the whole file system only
        treeGroup.writeEntry("StartFromPlace", true);
        treeGroup.writeEntry("StartFromCurrent", false);
    }
    m_tree->restoreSettings(KConfigGroup(krConfig, "Panero Navigation Tree"));
    const QByteArray splitter = g.readEntry("Splitter Sections 5", QByteArray());
    if (!splitter.isEmpty())
        m_splitter->restoreState(splitter);
    // single name column (default): no header needed
    m_tree->header()->setVisible(m_tree->header()->count() - m_tree->header()->hiddenSectionCount() > 1);
    setVisible(g.readEntry("Visible", true));
    resize(g.readEntry("Width", 230), height());
}
