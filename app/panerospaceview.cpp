/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerospaceview.h"

#include "DiskUsage/filelightParts/Config.h"
#include "DiskUsage/radialMap/radialMap.h"
#include "DiskUsage/radialMap/widget.h"
#include "Dialogs/paneropopup.h"
#include "FileSystem/fileitem.h"
#include "FileSystem/filesystem.h"
#include "JobMan/jobman.h"
#include "JobMan/krjob.h"
#include "JobMan/paneroactivity.h"
#include "Panel/PanelView/krview.h"
#include "Panel/krpanel.h"
#include "Panel/listpanel.h"
#include "Panel/panerocloudscope.h"
#include "Panel/panelfunc.h"
#include "icon.h"
#include "krglobal.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "panerowording.h"
#include "paneroviewercontroller.h"

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>

#include <QApplication>
#include <QButtonGroup>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMimeDatabase>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <algorithm>
#include <cstdio>
#include <functional>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

namespace
{
PaneroSpaceController *s_instance = nullptr;

constexpr int FileRole = Qt::UserRole;      ///< a row: its File (quintptr), 0 for "more items"
constexpr int ShareRole = Qt::UserRole + 1; ///< the share column: 0…1 of the folder, -1 not counted
constexpr int MaxRows = 500;                ///< rows shown; the rest are summed in one row

QString formatSize(quint64 size)
{
    return KFormat().formatByteSize(double(size), 1);
}

QString buttonPlace(const QWidget *w)
{
    if (!w || !w->isVisible())
        return QStringLiteral("-");
    const QPoint p = w->mapToGlobal(w->rect().center());
    return QStringLiteral("%1,%2").arg(p.x()).arg(p.y());
}

QString skipWord(PaneroSpace::Skip skip)
{
    switch (skip) {
    case PaneroSpace::Skip::Cloud:
        return QStringLiteral("cloud");
    case PaneroSpace::Skip::OtherDrive:
        return QStringLiteral("drive");
    case PaneroSpace::Skip::System:
        return QStringLiteral("system");
    case PaneroSpace::Skip::Trash:
        return QStringLiteral("trash");
    default:
        return QString();
    }
}

QString trashHint()
{
    return PANERO_TEXT(i18n("What you moved to the Trash. Empty the Trash in the sidebar to free this space."),
                       i18n("What you moved to the Recycle Bin. Empty it in the sidebar to free this space."));
}

QList<File *> largestFirst(const Directory *dir)
{
    QList<File *> list;
    if (!dir)
        return list;
    for (Iterator<File> it = dir->iterator(); it != dir->end(); ++it)
        list << *it;
    std::sort(list.begin(), list.end(), [](const File *a, const File *b) {
        if (a->size() != b->size())
            return a->size() > b->size();
        return QString::localeAwareCompare(a->name(), b->name()) < 0;
    });
    return list;
}

/// The bar of the share column: how much of the folder a row takes.
class ShareDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QString text = opt.text;
        opt.text.clear();
        QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget); // background, selection
        const bool selected = opt.state & QStyle::State_Selected;
        const QPalette::ColorGroup group = (opt.state & QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
        const QColor textColor = opt.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
        const double share = index.data(ShareRole).toDouble();
        const QRect area = opt.rect.adjusted(6, 0, -6, 0);
        const int textWidth = opt.fontMetrics.horizontalAdvance(QStringLiteral("100%")) + 8;
        painter->save();
        if (share >= 0) {
            const int barHeight = qMax(4, opt.fontMetrics.height() / 2);
            QRect track(area.left(), area.center().y() - barHeight / 2 + 1, qMax(0, area.width() - textWidth), barHeight);
            QColor trackColor = textColor;
            trackColor.setAlphaF(0.12);
            QColor fill = selected ? textColor : opt.palette.color(group, QPalette::Highlight);
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(trackColor);
            painter->drawRoundedRect(track, 2, 2);
            const int filled = int(track.width() * qBound(0.0, share, 1.0) + 0.5);
            if (filled > 0) {
                painter->setBrush(fill);
                painter->drawRoundedRect(QRect(track.left(), track.top(), qMax(filled, 2), track.height()), 2, 2);
            }
            painter->setPen(textColor);
            painter->drawText(QRect(area.right() - textWidth, area.top(), textWidth, area.height()), Qt::AlignRight | Qt::AlignVCenter, text);
        } else {
            QColor dim = textColor;
            if (!selected)
                dim = opt.palette.color(group, QPalette::PlaceholderText);
            painter->setPen(dim);
            painter->drawText(area, Qt::AlignLeft | Qt::AlignVCenter, opt.fontMetrics.elidedText(text, Qt::ElideRight, area.width()));
        }
        painter->restore();
    }
};
} // namespace

/// Krusader's radial map of the folder (the second view). Its own menu is not
/// offered: it deletes without the Trash. A click on a folder goes into it,
/// on the middle back out.
class PaneroSpaceMap : public RadialMap::Widget
{
public:
    explicit PaneroSpaceMap(QWidget *parent)
        : RadialMap::Widget(parent)
    {
    }

    std::function<void(Directory *)> openFolder;
    std::function<void(const File *)> showFile;
    std::function<void()> goUp;
    const Directory *shown = nullptr;

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        setFocus(Qt::MouseFocusReason);
        QPoint at = event->pos(); // the segment under the press, also without a hover before it
        const RadialMap::Segment *focus = segmentAt(at);
        event->accept();
        if (event->button() != Qt::LeftButton || !focus || focus->isFake())
            return;
        if (focus->file() == shown) {
            if (goUp)
                goUp();
        } else if (focus->file()->isDir()) {
            if (openFolder)
                openFolder(static_cast<Directory *>(const_cast<File *>(focus->file())));
        } else if (showFile) {
            showFile(focus->file());
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        event->accept();
    }
};

// ================================================================ the view

PaneroSpaceView::PaneroSpaceView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("paneroSpace"));
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setFocusPolicy(Qt::NoFocus);
    Filelight::Config::read();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // header: icon, "What Takes Space", the folder, close (as Quick View's)
    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("paneroSpaceHeader"));
    header->setAutoFillBackground(true);
    header->setBackgroundRole(QPalette::Window);
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(8, 4, 4, 4);
    hl->setSpacing(8);
    auto *icon = new QLabel(header);
    icon->setPixmap(Icon(QStringLiteral("panero-space"), Icon(QStringLiteral("kr_diskusage"))).pixmap(22, 22));
    auto *title = new QLabel(i18n("What Takes Space"), header);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    m_scope = new QLabel(header);
    m_scope->setTextFormat(Qt::PlainText);
    m_scope->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_scope->setForegroundRole(QPalette::PlaceholderText);
    auto *close = new QToolButton(header);
    close->setObjectName(QStringLiteral("spaceClose"));
    close->setAutoRaise(true);
    close->setIcon(Icon(QStringLiteral("window-close")));
    close->setToolTip(i18n("Close What Takes Space (Esc)"));
    close->setFocusPolicy(Qt::NoFocus);
    connect(close, &QToolButton::clicked, this, &PaneroSpaceView::closeRequested);
    hl->addWidget(icon);
    hl->addWidget(title);
    hl->addWidget(m_scope, 1);
    hl->addWidget(close);
    layout->addWidget(header);

    // the state: progress and Stop, or the summary and Count Again
    auto *statusRow = new QWidget(this);
    auto *sl = new QHBoxLayout(statusRow);
    sl->setContentsMargins(10, 6, 6, 2);
    sl->setSpacing(8);
    m_status = new QLabel(statusRow);
    m_status->setObjectName(QStringLiteral("spaceStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_stop = new QPushButton(Icon(QStringLiteral("process-stop")), i18n("Stop"), statusRow);
    m_stop->setObjectName(QStringLiteral("spaceStop"));
    m_stop->setFocusPolicy(Qt::NoFocus);
    connect(m_stop, &QPushButton::clicked, this, &PaneroSpaceView::stop);
    m_again = new QPushButton(Icon(QStringLiteral("view-refresh")), i18n("Count Again"), statusRow);
    m_again->setObjectName(QStringLiteral("spaceAgain"));
    m_again->setFocusPolicy(Qt::NoFocus);
    m_again->setToolTip(i18n("Count the same folder again"));
    connect(m_again, &QPushButton::clicked, this, [this]() { start(m_rootPath); });
    sl->addWidget(m_status, 1);
    sl->addWidget(m_stop);
    sl->addWidget(m_again);
    layout->addWidget(statusRow);

    // where the list is: Up, the folder, List or Map
    m_nav = new QWidget(this);
    auto *nl = new QHBoxLayout(m_nav);
    nl->setContentsMargins(6, 0, 6, 4);
    nl->setSpacing(4);
    m_up = new QToolButton(m_nav);
    m_up->setObjectName(QStringLiteral("spaceUp"));
    m_up->setAutoRaise(true);
    m_up->setIcon(Icon(QStringLiteral("go-up")));
    m_up->setToolTip(i18n("Back to the folder above (Backspace)"));
    m_up->setFocusPolicy(Qt::NoFocus);
    connect(m_up, &QToolButton::clicked, this, &PaneroSpaceView::up);
    m_where = new QLabel(m_nav);
    m_where->setObjectName(QStringLiteral("spaceWhere"));
    m_where->setTextFormat(Qt::PlainText);
    m_where->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    const auto viewButton = [this](const QString &name, const QString &text, const QString &iconName, const QString &tip) {
        auto *button = new QPushButton(Icon(iconName), text, m_nav);
        button->setObjectName(name);
        button->setFlat(true);
        button->setCheckable(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        return button;
    };
    m_listButton = viewButton(QStringLiteral("spaceListView"), i18nc("the list view of What Takes Space", "List"), QStringLiteral("view-list-details"),
                              i18n("The folders and files, the largest first"));
    m_mapButton = viewButton(QStringLiteral("spaceMapView"), i18nc("the radial map view of What Takes Space", "Map"), QStringLiteral("panero-space"),
                             i18n("Rings of folders around this folder: the larger, the wider"));
    auto *views = new QButtonGroup(m_nav);
    views->setExclusive(true);
    views->addButton(m_listButton);
    views->addButton(m_mapButton);
    connect(m_listButton, &QPushButton::clicked, this, [this]() { showMap(false); });
    connect(m_mapButton, &QPushButton::clicked, this, [this]() { showMap(true); });
    nl->addWidget(m_up);
    nl->addWidget(m_where, 1);
    nl->addWidget(m_listButton);
    nl->addWidget(m_mapButton);
    layout->addWidget(m_nav);

    // the list, the map, or a message
    m_stack = new QStackedWidget(this);
    m_list = new QTreeWidget(m_stack);
    m_list->setObjectName(QStringLiteral("spaceList"));
    m_list->setColumnCount(3);
    m_list->setHeaderLabels({i18n("Name"), i18n("Size"), i18nc("how much of the folder", "Share")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setItemDelegateForColumn(2, new ShareDelegate(m_list));
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionsClickable(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_list->header()->resizeSection(2, fontMetrics().horizontalAdvance(QStringLiteral("M")) * 12);
    m_list->installEventFilter(this);
    m_list->viewport()->installEventFilter(this); // the context menu of a row
    connect(m_list, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int) { activate(item); });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &PaneroSpaceView::updateSelection);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &PaneroSpaceView::updateSelection);
    m_map = new PaneroSpaceMap(m_stack);
    m_map->setObjectName(QStringLiteral("spaceMap"));
    m_map->setFocusPolicy(Qt::StrongFocus);
    m_map->installEventFilter(this);
    m_map->openFolder = [this](Directory *dir) { enter(dir); };
    m_map->goUp = [this]() { up(); };
    m_map->showFile = [this](const File *file) {
        trace(QStringLiteral("map file %1").arg(relative(file)));
        emit revealRequested(file->fullPath());
    };
    m_message = new QLabel(m_stack);
    m_message->setObjectName(QStringLiteral("spaceMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::RichText);
    m_message->setMargin(24);
    m_message->setForegroundRole(QPalette::PlaceholderText);
    // reachable with Tab while there is no list (counting, an empty folder): Esc closes, Tab returns
    m_message->setFocusPolicy(Qt::StrongFocus);
    m_message->installEventFilter(this);
    m_stack->addWidget(m_list);
    m_stack->addWidget(m_map);
    m_stack->addWidget(m_message);
    layout->addWidget(m_stack, 1);

    // footer: the selection and what can be done with it
    m_footer = new QWidget(this);
    m_footer->setObjectName(QStringLiteral("paneroSpaceFooter"));
    m_footer->setAutoFillBackground(true);
    m_footer->setBackgroundRole(QPalette::Window);
    auto *fl = new QHBoxLayout(m_footer);
    fl->setContentsMargins(10, 4, 6, 4);
    fl->setSpacing(8);
    m_selected = new QLabel(m_footer);
    m_selected->setObjectName(QStringLiteral("spaceSelected"));
    m_selected->setTextFormat(Qt::PlainText);
    // wraps instead of widening the view: the panels keep their sizes while the text changes
    m_selected->setWordWrap(true);
    m_selected->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_show = new QPushButton(Icon(QStringLiteral("document-open-folder")), i18n("Show in Panel"), m_footer);
    m_show->setObjectName(QStringLiteral("spaceShow"));
    m_show->setFocusPolicy(Qt::NoFocus);
    m_show->setToolTip(i18n("Show it in the files' panel"));
    connect(m_show, &QPushButton::clicked, this, [this]() {
        if (File *file = fileAt(m_list->currentItem())) {
            trace(QStringLiteral("reveal %1").arg(relative(file)));
            emit revealRequested(file->fullPath());
        }
    });
    m_trash = new QPushButton(Icon(QStringLiteral("user-trash")), PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")), m_footer);
    m_trash->setObjectName(QStringLiteral("spaceTrash"));
    m_trash->setFocusPolicy(Qt::NoFocus);
    connect(m_trash, &QPushButton::clicked, this, &PaneroSpaceView::trashRequested);
    fl->addWidget(m_selected, 1);
    fl->addWidget(m_show);
    fl->addWidget(m_trash);
    layout->addWidget(m_footer);

    m_hintTimer.setSingleShot(true);
    m_hintTimer.setInterval(5000);
    connect(&m_hintTimer, &QTimer::timeout, this, [this]() {
        m_hint.clear();
        updateSelection();
    });
    m_progressTimer.setInterval(200);
    connect(&m_progressTimer, &QTimer::timeout, this, &PaneroSpaceView::showProgress);

    KConfigGroup group(krConfig, "Panero Space");
    m_mapShown = group.readEntry("View", QString()) == QLatin1String("map");
    m_listButton->setChecked(!m_mapShown);
    m_mapButton->setChecked(m_mapShown);
    m_nav->hide();
    m_footer->hide();
    m_again->hide();
    m_stop->hide();
}

PaneroSpaceView::~PaneroSpaceView()
{
    stop();
    if (m_watcher) {
        m_watcher->waitForFinished(); // the worker reads m_shared until it ends
        delete m_watcher->result().root;
    }
    clearTree();
}

void PaneroSpaceView::trace(const QString &message)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: space %s\n", qPrintable(message));
        fflush(stderr);
    }
}

bool PaneroSpaceView::counting() const
{
    return m_watcher && m_watcher->isRunning();
}

void PaneroSpaceView::clearTree()
{
    m_list->clear();
    m_map->invalidate(false);
    m_map->shown = nullptr;
    delete m_root;
    m_root = nullptr;
    m_current = nullptr;
    m_skipped.clear();
}

void PaneroSpaceView::reset()
{
    // closed: a count still running is dropped when it ends, and the tree is freed
    stop();
    ++m_generation;
    m_target = nullptr;
    m_progressTimer.stop();
    if (!m_activityKey.isEmpty())
        PaneroActivity::self()->removeTransfer(m_activityKey);
    clearTree();
    m_nav->hide();
    m_footer->hide();
    m_stop->hide();
    m_again->hide();
}

void PaneroSpaceView::start(const QString &folder)
{
    stop();
    if (m_watcher) {
        m_watcher->waitForFinished(); // its result is deleted when its signal arrives (an older generation)
    }
    clearTree();
    m_rootPath = QDir::cleanPath(folder);
    m_unreadable.clear();
    m_files = 0;
    m_stopped = false;
    m_hint.clear();
    QString shown = QDir::toNativeSeparators(m_rootPath);
    const QString home = QDir::homePath();
    if (m_rootPath == home)
        shown = QStringLiteral("~");
    else if (m_rootPath.startsWith(home + QLatin1Char('/')))
        shown = QStringLiteral("~") + QDir::toNativeSeparators(m_rootPath.mid(home.size()));
    m_scope->setText(shown);
    m_scope->setToolTip(QDir::toNativeSeparators(m_rootPath));
    m_nav->hide();
    m_footer->hide();
    m_message->setText(QStringLiteral("<p>%1</p>").arg(i18n("The folders and files that take the most space will be listed here.").toHtmlEscaped()));
    m_stack->setCurrentWidget(m_message);
    run(m_rootPath, nullptr);
}

void PaneroSpaceView::run(const QString &folder, Directory *target)
{
    const int generation = ++m_generation;
    m_target = target;
    m_stopFlag = std::make_shared<std::atomic<bool>>(false);
    m_shared = std::make_shared<Shared>();
    QString name = QFileInfo(folder).fileName();
    if (name.isEmpty())
        name = QDir::toNativeSeparators(folder);
    m_countName = name;

    PaneroSpace::Options options;
    // a folder that was not counted is counted on request with everything below it
    const QStringList cloud = target ? QStringList() : PaneroCloudScope::folders();
    if (!target && !PaneroCloudScope::contains(folder, cloud)) { // a cloud folder itself was asked for: all of it counts
        options.skip = [cloud](const QString &path) { return PaneroCloudScope::contains(path, cloud) ? PaneroSpace::Skip::Cloud : PaneroSpace::Skip::None; };
    }
    trace(QStringLiteral("started %1 %2").arg(target ? QStringLiteral("folder=") + relative(target) : QStringLiteral("root=") + name).arg(generation));

    // the Activity row, with Stop
    m_activityKey = QStringLiteral("space:%1").arg(generation);
    m_watcher = new QFutureWatcher<PaneroSpace::Result>(this);
    QFutureWatcher<PaneroSpace::Result> *watcher = m_watcher;
    const QString activityKey = m_activityKey;
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, activityKey]() {
        watcher->deleteLater();
        if (watcher == m_watcher)
            m_watcher = nullptr;
        PaneroActivity::self()->removeTransfer(activityKey); // also when a newer count replaced it
        const PaneroSpace::Result result = watcher->result();
        if (generation == m_generation)
            finished(result);
        else
            delete result.root; // a newer count replaced it
    });
    const std::shared_ptr<std::atomic<bool>> stopFlag = m_stopFlag;
    const std::shared_ptr<Shared> shared = m_shared;
    watcher->setFuture(QtConcurrent::run([folder, options, stopFlag, shared]() {
        return PaneroSpace::count(folder, options, stopFlag.get(), [shared](const PaneroSpace::Progress &progress) {
            QMutexLocker lock(&shared->mutex);
            shared->progress = progress;
        });
    }));
    m_stop->show();
    m_again->hide();
    updateSelection();
    showProgress();
    m_progressTimer.start();
}

void PaneroSpaceView::stop()
{
    if (m_stopFlag)
        *m_stopFlag = true;
}

void PaneroSpaceView::showProgress()
{
    if (!m_shared)
        return;
    PaneroSpace::Progress progress;
    {
        QMutexLocker lock(&m_shared->mutex);
        progress = m_shared->progress;
    }
    const QString files = i18np("1 file", "%1 files", progress.files);
    QString text;
    if (m_stopFlag && *m_stopFlag)
        text = i18n("Stopping…");
    else
        text = i18nc("Counting “Projects”… 1,234 files, 3.4 GB", "Counting “%1”… %2, %3", m_countName, files, formatSize(progress.bytes));
    m_status->setText(text);
    PaneroActivityTransfer transfer;
    transfer.key = m_activityKey;
    transfer.name = i18n("Counting what takes space in %1", m_countName);
    transfer.source = QStringLiteral("files");
    transfer.percent = -1;
    const QPointer<PaneroSpaceView> self(this);
    transfer.cancel = [self]() {
        if (self)
            self->stop();
    };
    PaneroActivity::self()->setTransfer(transfer);
}

void PaneroSpaceView::finished(const PaneroSpace::Result &result)
{
    m_progressTimer.stop();
    PaneroActivity::self()->removeTransfer(m_activityKey);
    m_stop->hide();
    m_again->show();
    Directory *target = m_target;
    m_target = nullptr;
    m_unreadable << result.unreadable;

    if (target) {
        // a folder counted on request takes its place in the tree
        if (!result.root || result.stopped) {
            delete result.root;
            showHint(result.stopped ? i18n("Counting “%1” was stopped. It stays not counted.", m_countName)
                                    : i18n("“%1” could not be read.", m_countName));
            trace(QStringLiteral("counted %1 stopped=%2").arg(relative(target)).arg(result.stopped ? 1 : 0));
            updateSummary();
            updateSelection();
            return;
        }
        m_skipped.remove(target);
        for (auto it = result.skipped.constBegin(); it != result.skipped.constEnd(); ++it)
            m_skipped.insert(it.key(), it.value());
        m_files += result.files;
        m_map->invalidate(false); // the map must not hold a folder that is deleted
        m_map->shown = nullptr;
        PaneroSpace::replace(target, result.root); // deletes target
        trace(QStringLiteral("counted %1 bytes=%2 stopped=0").arg(relative(result.root)).arg(result.root->size()));
        fill(result.root);
        updateSummary();
        return;
    }

    m_root = result.root;
    m_current = m_root;
    m_skipped = result.skipped;
    m_files = result.files;
    m_stopped = result.stopped;
    if (!m_root) {
        m_status->setText(i18n("“%1” could not be read.", m_countName));
        showMessage(i18n("The folder may have been moved, or you may not have permission to open it."), i18n("Nothing to count"));
        trace(QStringLiteral("done unreadable root"));
        return;
    }
    int skipped = 0;
    for (auto it = m_skipped.constBegin(); it != m_skipped.constEnd(); ++it)
        skipped += it.value() != PaneroSpace::Skip::System && it.value() != PaneroSpace::Skip::Trash ? 1 : 0;
    trace(QStringLiteral("done files=%1 folders=%2 bytes=%3 skipped=%4 unreadable=%5 stopped=%6")
              .arg(result.files)
              .arg(result.folders)
              .arg(m_root->size())
              .arg(skipped)
              .arg(m_unreadable.size())
              .arg(result.stopped ? 1 : 0));
    m_nav->show();
    m_footer->show();
    fill();
    updateSummary();
    QTimer::singleShot(300, this, &PaneroSpaceView::traceButtons); // after the layout settles
}

void PaneroSpaceView::updateSummary()
{
    if (counting() || !m_root)
        return;
    QStringList parts;
    parts << i18nc("12.4 GB in 3,210 files", "%1 in %2", formatSize(m_root->size()), i18np("1 file", "%1 files", m_files));
    int notCounted = 0;
    for (auto it = m_skipped.constBegin(); it != m_skipped.constEnd(); ++it)
        notCounted += it.value() != PaneroSpace::Skip::System && it.value() != PaneroSpace::Skip::Trash ? 1 : 0;
    if (notCounted > 0)
        parts << i18np("1 folder not counted", "%1 folders not counted", notCounted);
    if (!m_unreadable.isEmpty())
        parts << i18np("1 folder could not be read", "%1 folders could not be read", m_unreadable.size());
    QString text = parts.join(QStringLiteral(" · "));
    if (m_stopped)
        text = i18n("Stopped before the end: the sizes are too small.") + QLatin1Char(' ') + text;
    m_status->setText(text);
    QStringList unreadable = m_unreadable.mid(0, 20);
    if (m_unreadable.size() > unreadable.size())
        unreadable << QStringLiteral("…");
    m_status->setToolTip(unreadable.isEmpty() ? QString() : i18n("Could not be read:") + QLatin1Char('\n') + unreadable.join(QLatin1Char('\n')));
}

void PaneroSpaceView::enter(Directory *dir, const File *select)
{
    if (!dir || !m_root)
        return;
    if (skipOf(dir) == PaneroSpace::Skip::Trash) { // (from the map)
        showHint(trashHint());
        return;
    }
    m_current = dir;
    trace(QStringLiteral("enter %1").arg(relative(dir)));
    fill(select);
}

void PaneroSpaceView::up()
{
    if (!m_current || m_current == m_root)
        return;
    Directory *from = m_current;
    m_current = const_cast<Directory *>(from->parent());
    trace(QStringLiteral("up %1").arg(relative(m_current)));
    fill(from);
}

void PaneroSpaceView::fill(const File *select)
{
    if (!m_current)
        return;
    // where: Projects › src › lib
    QStringList names;
    for (const File *d = m_current; d->parent(); d = d->parent())
        names.prepend(d->name());
    names.prepend(QFileInfo(m_rootPath).fileName().isEmpty() ? QDir::toNativeSeparators(m_rootPath) : QFileInfo(m_rootPath).fileName());
    m_where->setText(names.join(QStringLiteral(" › ")) + QStringLiteral(" · ") + formatSize(m_current->size()));
    m_where->setToolTip(QDir::toNativeSeparators(m_current->fullPath()));
    m_up->setEnabled(m_current != m_root);

    m_list->clear();
    const QList<File *> list = largestFirst(m_current);
    const double total = double(m_current->size());
    const QLocale locale;
    QMimeDatabase mimes;
    QHash<QString, QIcon> icons;
    QTreeWidgetItem *selectItem = nullptr;
    QList<QTreeWidgetItem *> items;
    quint64 restSize = 0;
    for (int i = 0; i < list.size(); ++i) {
        File *file = list.at(i);
        if (i >= MaxRows) {
            restSize += file->size();
            continue;
        }
        auto *item = new QTreeWidgetItem;
        item->setText(0, file->name());
        item->setData(0, FileRole, QVariant::fromValue(quintptr(file)));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        const PaneroSpace::Skip skip = skipOf(file);
        if (skip != PaneroSpace::Skip::None && skip != PaneroSpace::Skip::Trash) {
            QString note;
            QString tip;
            QIcon icon;
            switch (skip) {
            case PaneroSpace::Skip::Cloud:
                note = i18n("Not counted");
                tip = i18n("A cloud or network folder: counting reads all its folders over the network. Press Enter to count it.");
                icon = Icon(QStringLiteral("folder-cloud"), Icon(QStringLiteral("folder-remote")));
                break;
            case PaneroSpace::Skip::OtherDrive:
                note = i18n("Not counted");
                tip = i18n("Another drive. Press Enter to count it.");
                icon = Icon(QStringLiteral("drive-harddisk"));
                break;
            default:
                note = i18n("Not counted");
                tip = i18n("The system's own folders: they take no space on a drive.");
                icon = Icon(QStringLiteral("folder-locked"), Icon(QStringLiteral("folder")));
                break;
            }
            item->setIcon(0, icon);
            item->setText(1, QStringLiteral("—"));
            item->setText(2, note);
            item->setData(2, ShareRole, -1.0);
            for (int c = 0; c < 3; ++c)
                item->setToolTip(c, tip);
            item->setForeground(0, palette().brush(QPalette::PlaceholderText));
        } else {
            if (skip == PaneroSpace::Skip::Trash) {
                item->setText(0, PANERO_TEXT(i18n("Trash"), i18n("Recycle Bin")));
                item->setIcon(0, Icon(QStringLiteral("user-trash")));
                for (int c = 0; c < 3; ++c)
                    item->setToolTip(c, trashHint());
            } else if (file->isDir()) {
                item->setIcon(0, Icon(QStringLiteral("folder")));
            } else {
                const QMimeType mime = mimes.mimeTypeForFile(file->name(), QMimeDatabase::MatchExtension);
                auto icon = icons.find(mime.name());
                if (icon == icons.end())
                    icon = icons.insert(mime.name(), Icon(mime.iconName(), Icon(mime.genericIconName(), Icon(QStringLiteral("text-plain")))));
                item->setIcon(0, icon.value());
            }
            const double share = total > 0 ? double(file->size()) / total : 0.0;
            item->setText(1, formatSize(file->size()));
            const double percent = share * 100.0;
            QString shareText;
            if (percent >= 10 || file->size() == 0)
                shareText = i18nc("a share in percent", "%1%", locale.toString(qRound(percent)));
            else if (percent < 0.1)
                shareText = i18nc("a share below 0.1 percent", "<%1%", locale.toString(0.1, 'f', 1));
            else
                shareText = i18nc("a share in percent", "%1%", locale.toString(percent, 'f', 1));
            item->setText(2, shareText);
            item->setData(2, ShareRole, share);
        }
        if (file == select)
            selectItem = item;
        items << item;
    }
    if (list.size() > MaxRows) {
        auto *item = new QTreeWidgetItem;
        item->setText(0, i18np("1 smaller item", "%1 smaller items", list.size() - MaxRows));
        item->setData(0, FileRole, QVariant::fromValue(quintptr(0)));
        item->setText(1, formatSize(restSize));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setText(2, QString());
        item->setData(2, ShareRole, total > 0 ? double(restSize) / total : 0.0);
        item->setFlags(Qt::ItemIsEnabled);
        for (int c = 0; c < 3; ++c)
            item->setForeground(c, palette().brush(QPalette::PlaceholderText));
        items << item;
    }
    m_list->addTopLevelItems(items);

    const bool focused = QApplication::focusWidget() && isAncestorOf(QApplication::focusWidget());
    if (items.isEmpty()) {
        showMessage(m_current == m_root ? i18n("There are no files in this folder.") : i18n("There are no files in this folder. Backspace goes back."),
                    i18n("Nothing takes space here"));
    } else {
        m_stack->setCurrentWidget(m_mapShown ? static_cast<QWidget *>(m_map) : m_list);
        QTreeWidgetItem *current = selectItem ? selectItem : items.first();
        m_list->setCurrentItem(current);
        m_list->scrollToItem(current);
    }
    if (m_mapShown)
        fillMap();
    if (focused)
        focusList();
    updateSelection();
    traceRows();
}

void PaneroSpaceView::fillMap()
{
    if (!m_current || m_map->shown == m_current)
        return;
    m_map->invalidate(false);
    m_map->shown = m_current;
    if (m_current->size() > 0)
        m_map->create(m_current);
    trace(QStringLiteral("map %1 center=%2").arg(relative(m_current), buttonPlace(m_map)));
}

void PaneroSpaceView::showMap(bool map)
{
    m_mapShown = map;
    m_listButton->setChecked(!map);
    m_mapButton->setChecked(map);
    KConfigGroup group(krConfig, "Panero Space");
    group.writeEntry("View", map ? QStringLiteral("map") : QStringLiteral("list"));
    trace(QStringLiteral("view %1").arg(map ? QStringLiteral("map") : QStringLiteral("list")));
    if (!m_current)
        return;
    if (m_stack->currentWidget() != m_message || m_list->topLevelItemCount() > 0) {
        m_map->shown = nullptr; // the tree may have changed while the list was shown
        m_stack->setCurrentWidget(map ? static_cast<QWidget *>(m_map) : m_list);
        if (map)
            fillMap();
    }
    focusList();
    updateSelection();
}

void PaneroSpaceView::activate(QTreeWidgetItem *item)
{
    File *file = fileAt(item);
    if (!file)
        return;
    const PaneroSpace::Skip skip = skipOf(file);
    if (skip == PaneroSpace::Skip::System) {
        showHint(i18n("The system's own folders are not counted."));
        return;
    }
    if (skip == PaneroSpace::Skip::Trash) {
        showHint(trashHint());
        return;
    }
    if (skip != PaneroSpace::Skip::None) {
        countLater(static_cast<Directory *>(file));
        return;
    }
    if (file->isDir()) {
        enter(static_cast<Directory *>(file));
        return;
    }
    trace(QStringLiteral("reveal %1").arg(relative(file)));
    emit revealRequested(file->fullPath());
}

void PaneroSpaceView::countLater(Directory *dir)
{
    if (counting()) {
        showHint(i18n("Wait until the count ends, or stop it."));
        return;
    }
    run(dir->fullPath(), dir);
}

void PaneroSpaceView::showContextMenu(QTreeWidgetItem *item, const QPoint &globalPos)
{
    File *file = fileAt(item);
    if (!file)
        return;
    QMenu menu(this);
    const PaneroSpace::Skip skip = skipOf(file);
    QStringList entries;
    // (paths, not the entries of the tree: a count that ends or a file that reaches the Trash
    // while the menu is open takes them away)
    const QString path = file->fullPath();
    const auto still = [this, path]() -> Directory * {
        File *now = find(path);
        if (!now || !now->isDir()) {
            showHint(i18n("“%1” is no longer here.", QFileInfo(path).fileName()));
            return nullptr;
        }
        return static_cast<Directory *>(now);
    };
    const QStringList selected = selectedPaths();
    if (skip == PaneroSpace::Skip::Cloud || skip == PaneroSpace::Skip::OtherDrive) {
        menu.addAction(Icon(QStringLiteral("view-refresh")), i18n("Count It"), this, [this, still]() {
            if (Directory *dir = still())
                countLater(dir);
        });
    } else if (skip == PaneroSpace::Skip::None && file->isDir()) {
        menu.addAction(Icon(QStringLiteral("go-next")), i18n("Open"), this, [this, still]() {
            if (Directory *dir = still())
                enter(dir);
        });
    }
    menu.addAction(m_show->icon(), m_show->text(), m_show, &QPushButton::click)->setEnabled(m_list->selectedItems().size() <= 1);
    if (skip == PaneroSpace::Skip::None) {
        menu.addSeparator();
        menu.addAction(m_trash->icon(), m_trash->text(), this, [this, selected]() {
            if (selectedPaths() == selected)
                emit trashRequested();
            else
                showHint(i18n("The list has changed; nothing was done."));
        })->setEnabled(m_trash->isEnabled());
    }
    for (QAction *action : menu.actions())
        if (!action->isSeparator())
            entries << action->text();
    trace(QStringLiteral("menu %1").arg(entries.join(QLatin1Char('|'))));
    menu.exec(globalPos);
}

void PaneroSpaceView::showHint(const QString &text)
{
    m_hint = text;
    m_hintTimer.start();
    updateSelection();
    trace(QStringLiteral("hint %1").arg(text));
}

void PaneroSpaceView::updateSelection()
{
    const QList<File *> files = selectedFiles();
    quint64 bytes = 0;
    for (const File *file : files)
        bytes += file->size();
    File *current = fileAt(m_list->currentItem());
    const bool onList = m_stack->currentWidget() == m_list;
    QString text = m_hint;
    if (text.isEmpty()) {
        if (m_stack->currentWidget() == m_map)
            text = i18n("Click a ring to go into its folder, the middle to go back.");
        else if (onList && current && skipOf(current) != PaneroSpace::Skip::None)
            text = m_list->currentItem()->toolTip(0);
        else if (onList && files.size() == 1)
            text = i18nc("“big.iso” · 4.2 GB", "“%1” · %2", files.first()->name(), formatSize(bytes));
        else if (onList && files.size() > 1)
            text = i18nc("3 selected · 5.1 GB", "%1 selected · %2", files.size(), formatSize(bytes));
    }
    m_selected->setText(text);
    m_show->setEnabled(onList && current && m_list->selectedItems().size() <= 1);
    m_trash->setEnabled(onList && !files.isEmpty() && !counting());
}

void PaneroSpaceView::showMessage(const QString &text, const QString &heading)
{
    const bool focused = QApplication::focusWidget() && isAncestorOf(QApplication::focusWidget());
    m_message->setText(QStringLiteral("<p style=\"font-size:large\"><b>%1</b></p><p>%2</p>").arg(heading.toHtmlEscaped(), text.toHtmlEscaped()));
    m_stack->setCurrentWidget(m_message);
    if (focused)
        m_message->setFocus(Qt::OtherFocusReason);
}

void PaneroSpaceView::traceRows() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE") || !m_current)
        return;
    QStringList rows;
    for (int i = 0; i < m_list->topLevelItemCount() && i < 12; ++i) {
        const QTreeWidgetItem *item = m_list->topLevelItem(i);
        const File *file = fileAt(const_cast<QTreeWidgetItem *>(item));
        if (!file) {
            rows << QStringLiteral("[%1]").arg(item->text(0));
            continue;
        }
        const PaneroSpace::Skip skip = skipOf(file);
        rows << QStringLiteral("%1%2=%3").arg(file->name(), file->isDir() ? QStringLiteral("/") : QString(),
                                              skip == PaneroSpace::Skip::None      ? QString::number(file->size())
                                                  : skip == PaneroSpace::Skip::Trash ? skipWord(skip) + QString::number(file->size())
                                                                                     : skipWord(skip));
    }
    trace(QStringLiteral("rows folder=%1 size=%2 count=%3: %4")
              .arg(relative(m_current))
              .arg(m_current->size())
              .arg(m_list->topLevelItemCount())
              .arg(rows.join(QStringLiteral(", "))));
}

void PaneroSpaceView::traceButtons() const
{
    trace(QStringLiteral("buttons up=%1 list=%2 map=%3 again=%4 show=%5 trash=%6 close=%7")
              .arg(buttonPlace(m_up), buttonPlace(m_listButton), buttonPlace(m_mapButton), buttonPlace(m_again), buttonPlace(m_show),
                   buttonPlace(m_trash), buttonPlace(findChild<QToolButton *>(QStringLiteral("spaceClose")))));
}

File *PaneroSpaceView::fileAt(QTreeWidgetItem *item) const
{
    return item ? reinterpret_cast<File *>(item->data(0, FileRole).value<quintptr>()) : nullptr;
}

QList<File *> PaneroSpaceView::selectedFiles() const
{
    QList<File *> files;
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    for (QTreeWidgetItem *item : items) {
        File *file = fileAt(item);
        if (file && skipOf(file) == PaneroSpace::Skip::None)
            files << file;
    }
    return files;
}

QStringList PaneroSpaceView::selectedPaths(quint64 *bytes) const
{
    QStringList paths;
    quint64 total = 0;
    if (!counting() && m_stack->currentWidget() == m_list) {
        const QList<File *> files = selectedFiles();
        for (const File *file : files) {
            paths << file->fullPath();
            total += file->size();
        }
    }
    if (bytes)
        *bytes = total;
    return paths;
}

File *PaneroSpaceView::find(const QString &path) const
{
    if (!m_root)
        return nullptr;
    const QString clean = QDir::cleanPath(path);
    const QString prefix = m_rootPath.endsWith(QLatin1Char('/')) ? m_rootPath : m_rootPath + QLatin1Char('/');
    if (clean == m_rootPath)
        return m_root;
    if (!clean.startsWith(prefix))
        return nullptr;
    const QStringList parts = clean.mid(prefix.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const Directory *dir = m_root;
    File *found = nullptr;
    for (int i = 0; i < parts.size(); ++i) {
        found = nullptr;
        for (Iterator<File> it = dir->iterator(); it != dir->end(); ++it) {
            if ((*it)->name() == parts.at(i)) {
                found = *it;
                break;
            }
        }
        if (!found || (i + 1 < parts.size() && !found->isDir()))
            return nullptr;
        if (found->isDir())
            dir = static_cast<Directory *>(found);
    }
    return found;
}

void PaneroSpaceView::forgetSkipped(const File *file)
{
    for (auto it = m_skipped.begin(); it != m_skipped.end();) {
        bool below = false;
        for (const File *f = it.key(); f; f = f->parent()) {
            if (f == file) {
                below = true;
                break;
            }
        }
        if (below)
            it = m_skipped.erase(it);
        else
            ++it;
    }
}

void PaneroSpaceView::removeGone(const QStringList &paths)
{
    int gone = 0;
    quint64 freed = 0;
    m_map->invalidate(false); // the map must not hold a folder that is deleted
    m_map->shown = nullptr;
    for (const QString &path : paths) {
#ifndef Q_OS_WIN
        struct stat st;
        if (::lstat(QFile::encodeName(path).constData(), &st) == 0)
            continue; // still there (the job failed or was stopped for it)
#else
        if (QFileInfo::exists(path))
            continue;
#endif
        File *file = find(path);
        if (!file || file == m_root)
            continue;
        // the list shows a folder at or below it: the list moves to the folder above it
        for (const File *f = m_current; f; f = f->parent()) {
            if (f == file) {
                m_current = const_cast<Directory *>(file->parent());
                break;
            }
        }
        forgetSkipped(file);
        freed += file->size();
        PaneroSpace::remove(file);
        ++gone;
    }
    trace(QStringLiteral("gone %1 bytes=%2").arg(gone).arg(freed));
    if (gone == 0) {
        if (m_mapShown && m_current)
            fillMap();
        return;
    }
    fill();
    updateSummary();
    showHint(PANERO_TEXT(i18n("%1 moved to the Trash. Undo (Ctrl+Z) brings it back.", formatSize(freed)),
                         i18n("%1 moved to the Recycle Bin. Undo (Ctrl+Z) brings it back.", formatSize(freed))));
}

QString PaneroSpaceView::relative(const File *file) const
{
    if (!file || !m_root)
        return QStringLiteral("?");
    if (file == m_root)
        return QStringLiteral(".");
    // (File::fullPath(root) still starts at the top folder)
    QStringList names;
    for (const File *f = file; f && f != m_root; f = f->parent())
        names.prepend(f->name());
    return names.join(QLatin1Char('/'));
}

PaneroSpace::Skip PaneroSpaceView::skipOf(const File *file) const
{
    return m_skipped.value(file, PaneroSpace::Skip::None);
}

QString PaneroSpaceView::shownPath(const QString &path) const
{
    const QString base = QFileInfo(m_rootPath).path();
    if (path.startsWith(base + QLatin1Char('/')) && base != QLatin1String("/"))
        return path.mid(base.size() + 1);
    return path;
}

void PaneroSpaceView::focusList()
{
    QWidget *page = m_stack->currentWidget();
    if (page == m_list) {
        if (!m_list->currentItem() && m_list->topLevelItemCount() > 0)
            m_list->setCurrentItem(m_list->topLevelItem(0));
        m_list->setFocus(Qt::TabFocusReason);
        trace(QStringLiteral("focus=list"));
    } else if (page == m_map) {
        m_map->setFocus(Qt::TabFocusReason);
        trace(QStringLiteral("focus=map"));
    } else {
        m_message->setFocus(Qt::TabFocusReason);
        trace(QStringLiteral("focus=message"));
    }
}

bool PaneroSpaceView::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if (type == QEvent::ContextMenu && (watched == m_list || watched == m_list->viewport())) {
        // the mouse: the row under it; the keyboard (Menu, Shift+F10): the current row
        auto *ce = static_cast<QContextMenuEvent *>(event);
        QTreeWidgetItem *item = nullptr;
        QPoint at = ce->globalPos();
        if (ce->reason() == QContextMenuEvent::Keyboard) {
            item = m_list->currentItem();
            if (item)
                at = m_list->viewport()->mapToGlobal(m_list->visualItemRect(item).center());
        } else {
            item = m_list->itemAt(m_list->viewport()->mapFromGlobal(ce->globalPos()));
            if (item && !item->isSelected())
                m_list->setCurrentItem(item);
        }
        showContextMenu(item, at);
        return true;
    }
    if ((watched != m_list && watched != m_map && watched != m_message) || (type != QEvent::KeyPress && type != QEvent::ShortcutOverride))
        return QWidget::eventFilter(watched, event);
    auto *ke = static_cast<QKeyEvent *>(event);
    const Qt::KeyboardModifiers mods = ke->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier);
    const int key = ke->key();
    const bool onList = watched == m_list;
    const bool plain = mods == Qt::NoModifier;
    bool ours = plain && (key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Escape || key == Qt::Key_Backspace);
    ours = ours || (mods == Qt::AltModifier && key == Qt::Key_Up);
    ours = ours || (onList && plain && (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Delete || key == Qt::Key_Left || key == Qt::Key_Right));
    // the row's menu (the panel's Shift+F10 would open the files' menu)
    const bool menuKey = onList && plain && (key == Qt::Key_Menu || (key == Qt::Key_F10 && (ke->modifiers() & Qt::ShiftModifier)));
    ours = ours || menuKey;
    // the panel's file keys would work on the panel beside the list
    const QAction *fileAction = ours ? nullptr : PaneroToolList::fileAction(ke);
    if (!ours && !fileAction)
        return QWidget::eventFilter(watched, event);
    if (type == QEvent::ShortcutOverride) {
        // these keys are the panel's shortcuts elsewhere (Tab switches panels, Delete deletes): the view takes them
        ke->accept();
        return true;
    }
    if (fileAction) {
        perform(fileAction);
        return true;
    }
    if (menuKey) {
        QTreeWidgetItem *item = m_list->currentItem();
        if (item)
            showContextMenu(item, m_list->viewport()->mapToGlobal(m_list->visualItemRect(item).center()));
        return true;
    }
    switch (key) {
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        emit focusBackRequested();
        return true;
    case Qt::Key_Escape:
        emit closeRequested();
        return true;
    case Qt::Key_Backspace:
    case Qt::Key_Left:
    case Qt::Key_Up:
        up();
        return true;
    case Qt::Key_Right: {
        File *file = fileAt(m_list->currentItem());
        if (file && file->isDir() && skipOf(file) == PaneroSpace::Skip::None)
            enter(static_cast<Directory *>(file));
        return true;
    }
    case Qt::Key_Return:
    case Qt::Key_Enter:
        activate(m_list->currentItem());
        return true;
    case Qt::Key_Delete:
        trashFromKey();
        return true;
    default:
        return QWidget::eventFilter(watched, event);
    }
}

void PaneroSpaceView::trashFromKey()
{
    trace(QStringLiteral("trash key enabled=%1").arg(m_trash->isEnabled() ? 1 : 0));
    if (m_trash->isEnabled())
        emit trashRequested();
}

void PaneroSpaceView::fileKeyRefused()
{
    trace(QStringLiteral("file key refused"));
    showHint(i18n("This key works in the panels. Tab goes to the files."));
}

void PaneroSpaceView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit closeRequested();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ================================================================ the controller

void PaneroSpaceController::setup(QObject *parent)
{
    if (!s_instance)
        s_instance = new PaneroSpaceController(parent);
}

PaneroSpaceController *PaneroSpaceController::instance()
{
    return s_instance;
}

PaneroSpaceController::PaneroSpaceController(QObject *parent)
    : QObject(parent)
{
}

PaneroSpaceController::~PaneroSpaceController()
{
    qApp->removeEventFilter(this);
    if (s_instance == this)
        s_instance = nullptr;
}

void PaneroSpaceController::openFor(KrPanel *panel)
{
    if (!panel)
        return;
    // the one marked folder, otherwise the panel's folder
    QStringList names;
    if (panel->view)
        panel->view->getSelectedItems(&names, false);
    QString folder;
    if (names.size() == 1) {
        FileItem *item = panel->func->files()->getFileItem(names.first());
        if (item && item->isDir() && item->getUrl().isLocalFile())
            folder = item->getUrl().toLocalFile();
    }
    if (folder.isEmpty() && panel->virtualPath().isLocalFile())
        folder = panel->virtualPath().toLocalFile();
    ask(folder);
}

void PaneroSpaceController::ask(const QString &folder)
{
    QWidget *parent = krMainWindow;
    const QString clean = QDir::cleanPath(folder);
    if (folder.isEmpty()) {
        PaneroPopup popup(parent, PaneroPopup::Information, i18n("What takes space is counted only in folders on this computer"),
                          i18n("Open a folder on this computer, a drive or a cloud drive in the panel first."));
        popup.addButton(i18n("OK"), QIcon(), 1, PaneroPopup::Primary);
        PaneroSpaceView::trace(QStringLiteral("refused not local"));
        popup.run();
        return;
    }
    // the cloud test first: it reads nothing
    if (PaneroCloudScope::contains(clean, PaneroCloudScope::folders())) {
        const QString name = QFileInfo(clean).fileName().isEmpty() ? clean : QFileInfo(clean).fileName();
        PaneroPopup popup(parent, PaneroPopup::Question, i18n("Count what takes space in “%1”?", name),
                          i18n("It is a cloud or network folder: counting reads all its folders over the network and can take a while. "
                               "No file is downloaded."));
        popup.setObjectName(QStringLiteral("paneroSpaceCloudQuestion"));
        popup.setBadgeIcon(Icon(QStringLiteral("panero-space"), Icon(QStringLiteral("kr_diskusage"))));
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("&Count"), Icon(QStringLiteral("panero-space")), 1, PaneroPopup::Primary);
        PaneroSpaceView::trace(QStringLiteral("ask cloud \"%1\"").arg(name));
        if (popup.run() != 1) {
            PaneroSpaceView::trace(QStringLiteral("ask cancelled"));
            return;
        }
    }
    if (s_instance)
        s_instance->open(clean);
}

ListPanel *PaneroSpaceController::sourcePanel() const
{
    if (!m_source || !m_source->currentPanel())
        return nullptr;
    return m_source->currentPanel()->gui;
}

bool PaneroSpaceController::isOpen() const
{
    return !m_host.isNull();
}

void PaneroSpaceController::open(const QString &folder)
{
    if (!MAIN_VIEW || !MAIN_VIEW->activeManager())
        return;
    if (!isOpen()) {
        // Quick View or Duplicates closes first and restores the layout
        MAIN_VIEW->takeOverlay(this, [this]() { close(); });
        m_source = MAIN_VIEW->activeManager();
        m_host = MAIN_VIEW->inactiveManager();
        if (!m_view) {
            m_view = new PaneroSpaceView;
            connect(m_view, &PaneroSpaceView::closeRequested, this, &PaneroSpaceController::close);
            connect(m_view, &PaneroSpaceView::focusBackRequested, this, &PaneroSpaceController::focusSource);
            connect(m_view, &PaneroSpaceView::trashRequested, this, &PaneroSpaceController::trash);
            connect(m_view, &PaneroSpaceView::revealRequested, this, [](const QString &path) {
                // in the files' panel, the cursor on it; the view stays (Tab returns)
                PaneroViewerController::reveal(path, QSet<QString>());
            });
        }
        MAIN_VIEW->setQuickViewLayout(m_source);
        m_host->setOverlay(m_view);
        MAIN_VIEW->updatePanelVisibility(); // one-panel mode: the view appears beside the files
        // the covered side becomes active (a command, a click on its drive bar): show it again
        m_connections << connect(m_host, &PanelManager::setActiveManager, this, &PaneroSpaceController::close, Qt::QueuedConnection);
        qApp->installEventFilter(this);
        PaneroSpaceView::trace(QStringLiteral("opened source=%1").arg(m_source->isLeft() ? QStringLiteral("left") : QStringLiteral("right")));
    }
    m_view->start(folder);
}

void PaneroSpaceController::close()
{
    if (!isOpen())
        return;
    if (MAIN_VIEW)
        MAIN_VIEW->releaseOverlay(this);
    qApp->removeEventFilter(this);
    for (const auto &c : qAsConst(m_connections))
        disconnect(c);
    m_connections.clear();
    const bool viewHadFocus = m_view && QApplication::focusWidget() && m_view->isAncestorOf(QApplication::focusWidget());
    if (m_view)
        m_view->reset();
    if (m_host)
        m_host->setOverlay(nullptr);
    m_host = nullptr;
    if (MAIN_VIEW) {
        MAIN_VIEW->setQuickViewLayout(nullptr);
        MAIN_VIEW->updatePanelVisibility();
    }
    if (viewHadFocus)
        focusSource();
    m_source = nullptr;
    PaneroSpaceView::trace(QStringLiteral("closed"));
}

void PaneroSpaceController::focusSource()
{
    if (ListPanel *panel = sourcePanel()) {
        panel->slotFocusOnMe();
        if (panel->view && panel->view->widget())
            panel->view->widget()->setFocus(Qt::TabFocusReason);
        PaneroSpaceView::trace(QStringLiteral("focus=panel"));
    }
}

void PaneroSpaceController::trash()
{
    if (!m_view)
        return;
    quint64 bytes = 0;
    const QStringList paths = m_view->selectedPaths(&bytes);
    if (paths.isEmpty())
        return;
    QWidget *parent = krMainWindow;
    const QString name = QFileInfo(paths.first()).fileName();
    PaneroPopup popup(parent, PaneroPopup::Question,
                      paths.size() == 1 ? PANERO_TEXT(i18n("Move “%1” to the Trash?", name), i18n("Move “%1” to the Recycle Bin?", name))
                                        : PANERO_TEXT(i18np("Move 1 item to the Trash?", "Move these %1 items to the Trash?", paths.size()),
                                                      i18np("Move 1 item to the Recycle Bin?", "Move these %1 items to the Recycle Bin?", paths.size())),
                      PANERO_TEXT(i18n("They take %1. You can bring them back with Undo (Ctrl+Z) or from the Trash.", formatSize(bytes)),
                                  i18n("They take %1. You can bring them back with Undo (Ctrl+Z) or from the Recycle Bin.", formatSize(bytes))));
    popup.setObjectName(QStringLiteral("paneroSpaceTrash"));
    popup.setBadgeIcon(Icon(QStringLiteral("user-trash")));
    if (paths.size() > 1) {
        QStringList shown;
        for (const QString &path : paths)
            shown << QDir::toNativeSeparators(m_view->shownPath(path));
        popup.setItems(shown);
    }
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(PANERO_TEXT(i18n("Move to &Trash"), i18n("Move to &Recycle Bin")), Icon(QStringLiteral("user-trash")), 1, PaneroPopup::Primary);
    PaneroSpaceView::trace(QStringLiteral("trash ask %1 bytes=%2").arg(paths.size()).arg(bytes));
    if (popup.run() != 1) {
        PaneroSpaceView::trace(QStringLiteral("trash cancelled"));
        return;
    }
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls << QUrl::fromLocalFile(path);
    // the panel's job: Undo (Ctrl+Z) brings the files back
    ListPanel *panel = sourcePanel();
    KrJob *job = panel ? panel->func->files()->createDeleteJob(urls, true) : KrJob::createDeleteJob(urls, true);
    const QPointer<PaneroSpaceView> view(m_view);
    connect(job, &KrJob::terminated, this, [view, paths](KrJob *) {
        if (view)
            view->removeGone(paths);
    });
    PaneroSpaceView::trace(QStringLiteral("trash %1").arg(paths.size()));
    krJobMan->manageJob(job);
}

bool PaneroSpaceController::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if ((type != QEvent::KeyPress && type != QEvent::ShortcutOverride) || !isOpen() || !m_view)
        return QObject::eventFilter(watched, event);
    QWidget *focus = QApplication::focusWidget();
    if (watched != focus)
        return QObject::eventFilter(watched, event); // each key once, at the focus widget
    auto *ke = static_cast<QKeyEvent *>(event);
    if (ke->key() != Qt::Key_Tab || (ke->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
        return QObject::eventFilter(watched, event);
    // Tab in the files moves into the view (not to the covered panel)
    ListPanel *panel = sourcePanel();
    QWidget *list = panel && panel->view ? panel->view->widget() : nullptr;
    if (!list || !focus || (focus != list && !list->isAncestorOf(focus)))
        return QObject::eventFilter(watched, event);
    if (type == QEvent::ShortcutOverride) {
        ke->accept();
        return true;
    }
    m_view->focusList();
    return true;
}
