/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroduplicatesview.h"

#include "Dialogs/paneropopup.h"
#include "FileSystem/fileitem.h"
#include "FileSystem/filesystem.h"
#include "FileSystem/panerocloudfiles.h"
#include "FileSystem/paneroslowpaths.h"
#include "JobMan/jobman.h"
#include "JobMan/krjob.h"
#include "JobMan/paneroactivity.h"
#include "Panel/PanelView/krview.h"
#include "Panel/krpanel.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "icon.h"
#include "kractions.h"
#include "krglobal.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "panerowording.h"
#include "paneroviewercontroller.h"
#ifndef Q_OS_WIN
#include "Cloud/panerocloud.h"
#endif

#include <KConfigCore/KConfigGroup>
#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <algorithm>
#include <cstdio>

namespace
{
PaneroDuplicatesController *s_instance = nullptr;

constexpr int PathRole = Qt::UserRole;      ///< a file row: its path
constexpr int GroupRole = Qt::UserRole + 1; ///< every row: its group's index
constexpr int InFolderMenuSize = 12;        ///< the folders offered by "In Folder"

QString formatSize(qint64 size)
{
    return KFormat().formatByteSize(double(size), 1);
}

QString folderOf(const QString &path)
{
    return QFileInfo(path).path();
}

/// The folders whose files are never read: cloud drives (mounts, local copies,
/// Windows sync folders). Collected in the GUI thread, used in the worker.
QStringList cloudFolders()
{
    QStringList folders;
#ifndef Q_OS_WIN
    if (PaneroCloud *cloud = PaneroCloud::instance()) {
        const QHash<QString, QString> mounts = cloud->mountDirs();
        for (auto it = mounts.constBegin(); it != mounts.constEnd(); ++it)
            folders << it.value();
    }
    folders << QDir::homePath() + QLatin1String("/Cloud Offline");
#endif
    for (const PaneroCloudFiles::SyncRoot &root : PaneroCloudFiles::syncRoots())
        folders << root.path;
    return folders;
}

bool inCloud(const QString &folder, const QStringList &cloud)
{
    if (PaneroSlowPaths::isSlowPath(folder + QLatin1Char('/')))
        return true;
    for (const QString &root : cloud) {
        if (PaneroCloudFiles::isInside(folder, root))
            return true;
    }
    return false;
}

QString buttonPlace(const QWidget *w)
{
    if (!w || !w->isVisible())
        return QStringLiteral("-");
    const QPoint p = w->mapToGlobal(w->rect().center());
    return QStringLiteral("%1,%2").arg(p.x()).arg(p.y());
}
} // namespace

// ================================================================ the view

PaneroDuplicatesView::PaneroDuplicatesView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("paneroDuplicates"));
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setFocusPolicy(Qt::NoFocus);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // header: icon, "Duplicates", the scope, close (as Quick View's)
    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("paneroDuplicatesHeader"));
    header->setAutoFillBackground(true);
    header->setBackgroundRole(QPalette::Window);
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(8, 4, 4, 4);
    hl->setSpacing(8);
    auto *icon = new QLabel(header);
    icon->setPixmap(Icon(QStringLiteral("panero-duplicates"), Icon(QStringLiteral("edit-copy"))).pixmap(22, 22));
    auto *title = new QLabel(i18n("Duplicates"), header);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    m_scope = new QLabel(header);
    m_scope->setTextFormat(Qt::PlainText);
    m_scope->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_scope->setForegroundRole(QPalette::PlaceholderText);
    auto *close = new QToolButton(header);
    close->setObjectName(QStringLiteral("duplicatesClose"));
    close->setAutoRaise(true);
    close->setIcon(Icon(QStringLiteral("window-close")));
    close->setToolTip(i18n("Close Duplicates (Esc)"));
    close->setFocusPolicy(Qt::NoFocus);
    connect(close, &QToolButton::clicked, this, &PaneroDuplicatesView::closeRequested);
    hl->addWidget(icon);
    hl->addWidget(title);
    hl->addWidget(m_scope, 1);
    hl->addWidget(close);
    layout->addWidget(header);

    // the state: progress and Stop, or the summary and Find Again
    auto *statusRow = new QWidget(this);
    auto *sl = new QHBoxLayout(statusRow);
    sl->setContentsMargins(10, 6, 6, 2);
    sl->setSpacing(8);
    m_status = new QLabel(statusRow);
    m_status->setObjectName(QStringLiteral("duplicatesStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_stop = new QPushButton(Icon(QStringLiteral("process-stop")), i18n("Stop"), statusRow);
    m_stop->setFocusPolicy(Qt::NoFocus);
    connect(m_stop, &QPushButton::clicked, this, &PaneroDuplicatesView::stop);
    m_again = new QPushButton(Icon(QStringLiteral("view-refresh")), i18n("Find Again"), statusRow);
    m_again->setFocusPolicy(Qt::NoFocus);
    m_again->setToolTip(i18n("Look through the same folders again"));
    connect(m_again, &QPushButton::clicked, this, [this]() { start(m_roots, m_recursive, m_scopeText); });
    sl->addWidget(m_status, 1);
    sl->addWidget(m_stop);
    sl->addWidget(m_again);
    layout->addWidget(statusRow);

    // the keep rules: each marks all but one file of every group
    m_rules = new QWidget(this);
    auto *rl = new QHBoxLayout(m_rules);
    rl->setContentsMargins(6, 0, 6, 4);
    rl->setSpacing(2);
    auto *keep = new QLabel(i18nc("keep rules: Keep Newest, Oldest, …", "Keep:"), m_rules);
    keep->setForegroundRole(QPalette::PlaceholderText);
    rl->addSpacing(4);
    rl->addWidget(keep);
    const auto ruleButton = [this, rl](const QString &name, const QString &text, const QString &tip) {
        auto *button = new QPushButton(text, m_rules);
        button->setObjectName(name);
        button->setFlat(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        rl->addWidget(button);
        return button;
    };
    m_newest = ruleButton(QStringLiteral("duplicatesNewest"), i18nc("keep the newest", "Newest"),
                          i18n("In each group, keep the most recently changed file and mark the others"));
    m_oldest = ruleButton(QStringLiteral("duplicatesOldest"), i18nc("keep the oldest", "Oldest"),
                          i18n("In each group, keep the oldest file and mark the others"));
    m_shortest = ruleButton(QStringLiteral("duplicatesShortest"), i18nc("keep the shortest path", "Shortest Path"),
                            i18n("In each group, keep the file with the shortest path and mark the others"));
    m_inFolder = ruleButton(QStringLiteral("duplicatesInFolder"), i18nc("keep the one in a folder", "In Folder"),
                            i18n("In each group, keep the file in the folder you choose and mark the others"));
    m_inFolder->setMenu(new QMenu(m_inFolder));
    connect(m_inFolder->menu(), &QMenu::aboutToShow, this, &PaneroDuplicatesView::fillFolderMenu);
    rl->addStretch();
    m_unmark = ruleButton(QStringLiteral("duplicatesUnmark"), i18n("Unmark All"), i18n("Mark nothing"));
    connect(m_newest, &QPushButton::clicked, this, [this]() { applyRule(Rule::Newest); });
    connect(m_oldest, &QPushButton::clicked, this, [this]() { applyRule(Rule::Oldest); });
    connect(m_shortest, &QPushButton::clicked, this, [this]() { applyRule(Rule::Shortest); });
    connect(m_unmark, &QPushButton::clicked, this, [this]() {
        m_marks.clear();
        fill();
        marksChanged();
        trace(QStringLiteral("unmarked"));
    });
    layout->addWidget(m_rules);

    // the groups, or a message
    m_stack = new QStackedWidget(this);
    m_tree = new QTreeWidget(m_stack);
    m_tree->setObjectName(QStringLiteral("duplicatesList"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({i18n("Name"), i18n("Folder"), i18n("Modified")});
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->installEventFilter(this);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        if (column == 0)
            itemChanged(item);
    });
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int) {
        const QString path = item ? item->data(0, PathRole).toString() : QString();
        if (!path.isEmpty())
            emit revealRequested(path);
    });
    m_message = new QLabel(m_stack);
    m_message->setObjectName(QStringLiteral("duplicatesMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::RichText);
    m_message->setMargin(24);
    m_message->setForegroundRole(QPalette::PlaceholderText);
    // reachable with Tab while there is no list (searching, nothing found): Esc closes, Tab returns
    m_message->setFocusPolicy(Qt::StrongFocus);
    m_message->installEventFilter(this);
    m_stack->addWidget(m_tree);
    m_stack->addWidget(m_message);
    layout->addWidget(m_stack, 1);

    // footer: what is marked, and the one command that changes files
    m_footer = new QWidget(this);
    m_footer->setObjectName(QStringLiteral("paneroDuplicatesFooter"));
    m_footer->setAutoFillBackground(true);
    m_footer->setBackgroundRole(QPalette::Window);
    auto *fl = new QHBoxLayout(m_footer);
    fl->setContentsMargins(10, 4, 6, 4);
    fl->setSpacing(8);
    m_marked = new QLabel(m_footer);
    m_marked->setObjectName(QStringLiteral("duplicatesMarked"));
    m_marked->setTextFormat(Qt::PlainText);
    // wraps instead of widening the view: the panels keep their sizes while the text changes
    m_marked->setWordWrap(true);
    m_marked->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_trash = new QPushButton(Icon(QStringLiteral("user-trash")), PANERO_TEXT(i18n("Move Marked to Trash"), i18n("Move Marked to Recycle Bin")),
                              m_footer);
    m_trash->setObjectName(QStringLiteral("duplicatesTrash"));
    m_trash->setFocusPolicy(Qt::NoFocus);
    connect(m_trash, &QPushButton::clicked, this, &PaneroDuplicatesView::trashRequested);
    fl->addWidget(m_marked, 1);
    fl->addWidget(m_trash);
    layout->addWidget(m_footer);

    m_hintTimer.setSingleShot(true);
    m_hintTimer.setInterval(4000);
    connect(&m_hintTimer, &QTimer::timeout, this, [this]() {
        m_hint.clear();
        marksChanged();
    });
    m_progressTimer.setInterval(200);
    connect(&m_progressTimer, &QTimer::timeout, this, &PaneroDuplicatesView::showProgress);

    m_rules->hide();
    m_footer->hide();
    m_again->hide();
    m_stop->hide();
}

PaneroDuplicatesView::~PaneroDuplicatesView()
{
    stop();
    if (m_watcher)
        m_watcher->waitForFinished(); // the worker reads m_shared until it ends
}

void PaneroDuplicatesView::trace(const QString &message)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: duplicates %s\n", qPrintable(message));
        fflush(stderr);
    }
}

bool PaneroDuplicatesView::searching() const
{
    return m_watcher && m_watcher->isRunning();
}

void PaneroDuplicatesView::start(const QStringList &roots, bool recursive, const QString &scope)
{
    stop();
    m_roots = roots;
    m_recursive = recursive;
    m_scopeText = scope;
    m_scope->setText(scope);
    m_scope->setToolTip(roots.join(QLatin1Char('\n')));
    m_groups.clear();
    m_marks.clear();
    m_unreadable = 0;
    m_skipped = 0;
    m_hint.clear();
    m_tree->clear();
    m_rules->hide();
    m_footer->hide();
    m_again->hide();
    m_stop->show();
    m_message->setText(QStringLiteral("<p>%1</p>").arg(i18n("Files with the same content will be listed here.").toHtmlEscaped()));
    m_stack->setCurrentWidget(m_message);

    const int generation = ++m_generation;
    m_stopFlag = std::make_shared<std::atomic<bool>>(false);
    m_skippedCount = std::make_shared<std::atomic<int>>(0);
    m_shared = std::make_shared<Shared>();

    PaneroDuplicates::Options options;
    options.roots = roots;
    options.recursive = recursive;
    options.hidden = KrActions::actToggleHidden && KrActions::actToggleHidden->isChecked(); // as the panel shows them
    const QStringList cloud = cloudFolders();
    const std::shared_ptr<std::atomic<int>> skipped = m_skippedCount;
    options.skip = [cloud, skipped](const QString &folder) {
        if (!inCloud(folder, cloud))
            return false;
        ++*skipped;
        return true;
    };
    trace(QStringLiteral("started roots=%1 subfolders=%2 hidden=%3").arg(roots.size()).arg(recursive ? 1 : 0).arg(options.hidden ? 1 : 0));

    // the Activity row, with Stop
    m_activityKey = QStringLiteral("duplicates:%1").arg(generation);
    PaneroActivityTransfer transfer;
    transfer.key = m_activityKey;
    transfer.name = i18n("Finding duplicates in %1", scope);
    transfer.source = QStringLiteral("files");
    transfer.percent = -1;
    const QPointer<PaneroDuplicatesView> self(this);
    transfer.cancel = [self]() {
        if (self)
            self->stop();
    };
    PaneroActivity::self()->setTransfer(transfer);

    m_watcher = new QFutureWatcher<PaneroDuplicates::Result>(this);
    QFutureWatcher<PaneroDuplicates::Result> *watcher = m_watcher;
    const QString activityKey = m_activityKey;
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, activityKey]() {
        watcher->deleteLater();
        if (watcher == m_watcher)
            m_watcher = nullptr;
        PaneroActivity::self()->removeTransfer(activityKey); // also when a newer search replaced it
        if (generation == m_generation)
            finished(watcher->result());
    });
    const std::shared_ptr<std::atomic<bool>> stopFlag = m_stopFlag;
    const std::shared_ptr<Shared> shared = m_shared;
    // the result travels with the future; a newer search does not see it
    watcher->setFuture(QtConcurrent::run([options, stopFlag, shared]() {
        return PaneroDuplicates::find(options, stopFlag.get(), [shared](const PaneroDuplicates::Progress &progress) {
            QMutexLocker lock(&shared->mutex);
            shared->progress = progress;
        });
    }));
    showProgress();
    m_progressTimer.start();
}

void PaneroDuplicatesView::stop()
{
    if (m_stopFlag)
        *m_stopFlag = true;
}

void PaneroDuplicatesView::showProgress()
{
    if (!m_shared)
        return;
    PaneroDuplicates::Progress progress;
    {
        QMutexLocker lock(&m_shared->mutex);
        progress = m_shared->progress;
    }
    QString text;
    int percent = -1;
    if (m_stopFlag && *m_stopFlag) {
        text = i18n("Stopping…");
    } else if (progress.phase == PaneroDuplicates::Progress::Listing) {
        text = i18np("Looking at files… 1 found", "Looking at files… %1 found", progress.files);
    } else {
        percent = progress.total > 0 ? int(progress.done * 100 / progress.total) : 0;
        text = i18np("Comparing 1 file of the same size… %2%", "Comparing %1 files of the same size… %2%", progress.files, percent);
    }
    m_status->setText(text);
    PaneroActivityTransfer transfer;
    transfer.key = m_activityKey;
    transfer.name = i18n("Finding duplicates in %1", m_scopeText);
    transfer.source = QStringLiteral("files");
    transfer.percent = percent;
    if (progress.phase == PaneroDuplicates::Progress::Comparing && progress.total > 0) {
        transfer.done = progress.done;
        transfer.total = progress.total;
    }
    const QPointer<PaneroDuplicatesView> self(this);
    transfer.cancel = [self]() {
        if (self)
            self->stop();
    };
    PaneroActivity::self()->setTransfer(transfer);
}


void PaneroDuplicatesView::finished(const PaneroDuplicates::Result &result)
{
    m_progressTimer.stop();
    PaneroActivity::self()->removeTransfer(m_activityKey);
    m_stop->hide();
    m_again->show();
    m_files = result.files;
    m_unreadable = result.unreadable.size();
    m_skipped = m_skippedCount ? m_skippedCount->load() : 0;
    QStringList unreadable = result.unreadable.mid(0, 20);
    if (result.unreadable.size() > unreadable.size())
        unreadable << QStringLiteral("…");
    m_status->setToolTip(unreadable.isEmpty() ? QString() : i18n("Could not be read:") + QLatin1Char('\n') + unreadable.join(QLatin1Char('\n')));
    if (result.stopped) {
        m_status->setText(i18n("Stopped. Nothing was changed."));
        showMessage(i18n("The search was stopped before it ended."));
        trace(QStringLiteral("done stopped=1"));
        traceButtons();
        return;
    }
    m_groups = result.groups;
    fill();
    updateSummary();
    marksChanged();
    qint64 saving = 0;
    for (const PaneroDuplicates::Group &group : qAsConst(m_groups))
        saving += group.saving();
    trace(QStringLiteral("done groups=%1 files=%2 saving=%3 unreadable=%4 skipped=%5 stopped=0")
              .arg(m_groups.size())
              .arg(m_files)
              .arg(saving)
              .arg(m_unreadable)
              .arg(m_skipped));
    traceButtons();
}

QString PaneroDuplicatesView::shownFolder(const QString &folder) const
{
    for (const QString &root : m_roots) {
        const QString name = QFileInfo(root).fileName().isEmpty() ? root : QFileInfo(root).fileName();
        if (folder == root)
            return name;
        if (folder.startsWith(root + QLatin1Char('/')))
            return name + folder.mid(root.size());
    }
    const QString home = QDir::homePath();
    if (folder == home || folder.startsWith(home + QLatin1Char('/')))
        return QLatin1Char('~') + folder.mid(home.size());
    return folder;
}

QString PaneroDuplicatesView::shownPath(const QString &path) const
{
    const QFileInfo info(path);
    return shownFolder(info.path()) + QLatin1Char('/') + info.fileName();
}

QString PaneroDuplicatesView::relative(const QString &path) const
{
    for (const QString &root : m_roots) {
        if (path == root)
            return QStringLiteral(".");
        if (path.startsWith(root + QLatin1Char('/')))
            return path.mid(root.size() + 1);
    }
    return path;
}

void PaneroDuplicatesView::fill()
{
    const QSignalBlocker block(m_tree);
    const QTreeWidgetItem *current = m_tree->currentItem();
    const QString currentPath = current ? current->data(0, PathRole).toString() : QString();
    m_tree->clear();
    QFont bold = m_tree->font();
    bold.setBold(true);
    QTreeWidgetItem *restore = nullptr;
    QTreeWidgetItem *firstFile = nullptr;
    for (int g = 0; g < m_groups.size(); ++g) {
        const PaneroDuplicates::Group &group = m_groups.at(g);
        auto *top = new QTreeWidgetItem(m_tree);
        top->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        top->setText(0, i18np("%2 · 1 copy of %3", "%2 · %1 copies of %3 each", group.files.size(), QFileInfo(group.files.first().path).fileName(),
                              formatSize(group.size)));
        top->setFont(0, bold);
        top->setData(0, GroupRole, g);
        top->setFirstColumnSpanned(true);
        for (const PaneroDuplicates::File &file : group.files) {
            auto *row = new QTreeWidgetItem(top);
            row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            const QFileInfo info(file.path);
            row->setText(0, info.fileName());
            row->setText(1, shownFolder(info.path()));
            row->setText(2, QLocale().toString(file.modified, QLocale::ShortFormat));
            row->setToolTip(0, file.path);
            row->setToolTip(1, info.path());
            row->setCheckState(0, m_marks.contains(file.path) ? Qt::Checked : Qt::Unchecked);
            row->setData(0, PathRole, file.path);
            row->setData(0, GroupRole, g);
            if (!firstFile)
                firstFile = row;
            if (file.path == currentPath)
                restore = row;
        }
    }
    m_tree->expandAll();
    m_tree->resizeColumnToContents(1);
    if (restore || firstFile)
        m_tree->setCurrentItem(restore ? restore : firstFile);
}

void PaneroDuplicatesView::syncChecks()
{
    const QSignalBlocker block(m_tree);
    for (int t = 0; t < m_tree->topLevelItemCount(); ++t) {
        QTreeWidgetItem *top = m_tree->topLevelItem(t);
        for (int c = 0; c < top->childCount(); ++c) {
            QTreeWidgetItem *row = top->child(c);
            row->setCheckState(0, m_marks.contains(row->data(0, PathRole).toString()) ? Qt::Checked : Qt::Unchecked);
        }
    }
}

void PaneroDuplicatesView::applyRule(Rule rule, const QString &folder)
{
    int without = 0;
    for (const PaneroDuplicates::Group &group : qAsConst(m_groups)) {
        for (const PaneroDuplicates::File &file : group.files)
            m_marks.remove(file.path);
        int keep = -1;
        for (int i = 0; i < group.files.size(); ++i) {
            const PaneroDuplicates::File &file = group.files.at(i);
            if (rule == Rule::Folder) {
                if (folderOf(file.path) == folder) {
                    keep = i;
                    break;
                }
                continue;
            }
            if (keep < 0) {
                keep = i;
                continue;
            }
            const PaneroDuplicates::File &best = group.files.at(keep);
            // ties: the shorter path, then the first by name (the files are sorted by path)
            bool better = false;
            if (rule == Rule::Newest && file.modified != best.modified)
                better = file.modified > best.modified;
            else if (rule == Rule::Oldest && file.modified != best.modified)
                better = file.modified < best.modified;
            else
                better = file.path.size() < best.path.size();
            if (better)
                keep = i;
        }
        if (keep < 0) {
            ++without;
            continue;
        }
        for (int i = 0; i < group.files.size(); ++i) {
            if (i != keep)
                m_marks.insert(group.files.at(i).path);
        }
    }
    syncChecks();
    m_hint.clear();
    if (without > 0) {
        m_hint = i18np("1 group has no copy in %2: nothing is marked there.", "%1 groups have no copy in %2: nothing is marked there.", without,
                       shownFolder(folder));
        m_hintTimer.start();
    }
    marksChanged();
    const QString name = rule == Rule::Newest ? QStringLiteral("newest")
        : rule == Rule::Oldest                ? QStringLiteral("oldest")
        : rule == Rule::Shortest              ? QStringLiteral("shortest")
                                              : QStringLiteral("folder=") + relative(folder);
    trace(QStringLiteral("rule %1 kept-none=%2").arg(name).arg(without));
}

void PaneroDuplicatesView::fillFolderMenu()
{
    QMenu *menu = m_inFolder->menu();
    menu->clear();
    QHash<QString, int> counts;
    for (const PaneroDuplicates::Group &group : qAsConst(m_groups)) {
        for (const PaneroDuplicates::File &file : group.files)
            ++counts[folderOf(file.path)];
    }
    QList<QPair<int, QString>> folders;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        folders.append(qMakePair(-it.value(), it.key())); // the most files first
    std::sort(folders.begin(), folders.end());
    folders = folders.mid(0, InFolderMenuSize);
    std::sort(folders.begin(), folders.end(), [this](const QPair<int, QString> &a, const QPair<int, QString> &b) {
        return shownFolder(a.second).localeAwareCompare(shownFolder(b.second)) < 0;
    });
    QStringList shown;
    for (const auto &entry : qAsConst(folders)) {
        const QString folder = entry.second;
        QAction *action = menu->addAction(Icon(QStringLiteral("folder")),
                                          i18np("%2 · 1 file", "%2 · %1 files", -entry.first, shownFolder(folder)));
        action->setToolTip(folder);
        connect(action, &QAction::triggered, this, [this, folder]() { applyRule(Rule::Folder, folder); });
        shown << relative(folder);
    }
    trace(QStringLiteral("folders %1").arg(shown.join(QLatin1Char('|'))));
}

void PaneroDuplicatesView::itemChanged(QTreeWidgetItem *item)
{
    const QString path = item->data(0, PathRole).toString();
    if (path.isEmpty())
        return;
    const bool checked = item->checkState(0) == Qt::Checked;
    if (checked == m_marks.contains(path))
        return;
    if (checked) {
        // a group always keeps one file
        const int g = item->data(0, GroupRole).toInt();
        int unmarked = 0;
        if (g >= 0 && g < m_groups.size()) {
            for (const PaneroDuplicates::File &file : m_groups.at(g).files) {
                if (file.path != path && !m_marks.contains(file.path))
                    ++unmarked;
            }
        }
        if (unmarked == 0) {
            const QSignalBlocker block(m_tree);
            item->setCheckState(0, Qt::Unchecked);
            m_hint = i18n("One copy of each file stays: unmark another copy first.");
            m_hintTimer.start();
            marksChanged();
            trace(QStringLiteral("refused %1").arg(relative(path)));
            return;
        }
        m_marks.insert(path);
    } else {
        m_marks.remove(path);
    }
    marksChanged();
}

void PaneroDuplicatesView::marksChanged()
{
    qint64 bytes = 0;
    for (const PaneroDuplicates::Group &group : qAsConst(m_groups)) {
        for (const PaneroDuplicates::File &file : group.files) {
            if (m_marks.contains(file.path))
                bytes += group.size;
        }
    }
    const int count = m_marks.size();
    m_trash->setEnabled(count > 0);
    if (!m_hint.isEmpty())
        m_marked->setText(m_hint);
    else if (count == 0)
        m_marked->setText(i18n("Nothing marked. Mark the copies to remove, or choose which one to keep."));
    else
        m_marked->setText(i18np("1 marked · %2", "%1 marked · %2", count, formatSize(bytes)));
    trace(QStringLiteral("marked %1 bytes=%2").arg(count).arg(bytes));
    traceRows();
    traceButtons();
}

void PaneroDuplicatesView::updateSummary()
{
    QStringList parts;
    if (m_groups.isEmpty()) {
        parts << i18np("1 file looked at", "%1 files looked at", m_files);
    } else {
        qint64 saving = 0;
        for (const PaneroDuplicates::Group &group : qAsConst(m_groups))
            saving += group.saving();
        parts << i18np("1 group", "%1 groups", m_groups.size()) << i18n("%1 can be freed", formatSize(saving));
    }
    if (m_unreadable > 0)
        parts << i18np("1 file could not be read", "%1 files could not be read", m_unreadable);
    if (m_skipped > 0)
        parts << i18np("1 cloud folder left out", "%1 cloud folders left out", m_skipped);
    m_status->setText(parts.join(QStringLiteral(" · ")));
    if (m_groups.isEmpty()) {
        m_rules->hide();
        m_footer->hide();
        showMessage(m_files == 0 ? i18n("There are no files to compare here.") : i18n("Every file here is different."));
        return;
    }
    m_rules->show();
    m_footer->show();
    m_stack->setCurrentWidget(m_tree);
}

void PaneroDuplicatesView::showMessage(const QString &text, const QString &heading)
{
    const QString title = !heading.isEmpty() ? heading : m_groups.isEmpty() ? i18n("No duplicates") : QString();
    m_message->setText(QStringLiteral("<p style='font-size:large'><b>%1</b></p><p>%2</p>").arg(title.toHtmlEscaped(), text.toHtmlEscaped()));
    m_stack->setCurrentWidget(m_message);
}

void PaneroDuplicatesView::traceRows() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    QStringList groups;
    for (const PaneroDuplicates::Group &group : m_groups) {
        QStringList files;
        for (const PaneroDuplicates::File &file : group.files)
            files << (m_marks.contains(file.path) ? QStringLiteral("*") : QString()) + relative(file.path);
        groups << files.join(QLatin1Char('|'));
    }
    trace(QStringLiteral("rows %1").arg(groups.join(QStringLiteral(" ; "))));
}

void PaneroDuplicatesView::traceButtons() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    // where the buttons are once laid out, for the window tests (screen coordinates)
    const QPointer<const PaneroDuplicatesView> self(this);
    QTimer::singleShot(300, this, [self]() {
        if (!self)
            return;
        trace(QStringLiteral("buttons newest=%1 oldest=%2 shortest=%3 folder=%4 unmark=%5 trash=%6 again=%7 close=%8")
                  .arg(buttonPlace(self->m_newest), buttonPlace(self->m_oldest), buttonPlace(self->m_shortest), buttonPlace(self->m_inFolder),
                       buttonPlace(self->m_unmark), buttonPlace(self->m_trash), buttonPlace(self->m_again),
                       buttonPlace(self->findChild<QToolButton *>(QStringLiteral("duplicatesClose")))));
    });
}

QStringList PaneroDuplicatesView::markedToTrash(QStringList *leftOut) const
{
    const auto unchanged = [](const PaneroDuplicates::File &file) {
        const QFileInfo info(file.path);
        return info.isFile() && !info.isSymLink() && info.size() == file.size && info.lastModified() == file.modified;
    };
    QStringList paths;
    for (const PaneroDuplicates::Group &group : m_groups) {
        // one copy stays: an unmarked file of the group, unchanged since the search
        int kept = 0;
        for (const PaneroDuplicates::File &file : group.files) {
            if (!m_marks.contains(file.path) && unchanged(file))
                ++kept;
        }
        for (const PaneroDuplicates::File &file : group.files) {
            if (!m_marks.contains(file.path))
                continue;
            if (kept > 0 && unchanged(file))
                paths << file.path;
            else if (leftOut)
                *leftOut << file.path;
        }
    }
    return paths;
}

void PaneroDuplicatesView::removeGone()
{
    int gone = 0;
    QList<PaneroDuplicates::Group> left;
    for (const PaneroDuplicates::Group &group : qAsConst(m_groups)) {
        PaneroDuplicates::Group still = group;
        still.files.clear();
        for (const PaneroDuplicates::File &file : group.files) {
            if (QFileInfo::exists(file.path)) {
                still.files << file;
            } else {
                ++gone;
                m_marks.remove(file.path);
            }
        }
        if (still.files.size() >= 2) {
            left << still;
        } else {
            for (const PaneroDuplicates::File &file : qAsConst(still.files))
                m_marks.remove(file.path);
        }
    }
    m_groups = left;
    trace(QStringLiteral("gone %1 groups=%2").arg(gone).arg(m_groups.size()));
    fill();
    updateSummary();
    if (m_groups.isEmpty() && gone > 0)
        showMessage(PANERO_TEXT(i18n("The marked copies are in the Trash. One copy of each file stayed."),
                                i18n("The marked copies are in the Recycle Bin. One copy of each file stayed.")),
                    i18n("No duplicates left"));
    marksChanged();
}

void PaneroDuplicatesView::focusList()
{
    if (m_stack->currentWidget() != m_tree) {
        m_message->setFocus(Qt::TabFocusReason);
        trace(QStringLiteral("focus=message"));
        return;
    }
    if (!m_tree->currentItem() && m_tree->topLevelItemCount() > 0)
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
    m_tree->setFocus(Qt::TabFocusReason);
    trace(QStringLiteral("focus=list"));
}

bool PaneroDuplicatesView::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if ((watched != m_tree && watched != m_message) || (type != QEvent::KeyPress && type != QEvent::ShortcutOverride))
        return QWidget::eventFilter(watched, event);
    auto *ke = static_cast<QKeyEvent *>(event);
    const Qt::KeyboardModifiers mods = ke->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier);
    const int key = ke->key();
    const bool listKey = watched == m_tree
        && (key == Qt::Key_Space || key == Qt::Key_Insert || key == Qt::Key_Return || key == Qt::Key_Enter);
    const bool ours = mods == Qt::NoModifier && (key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Escape || listKey);
    if (!ours)
        return QWidget::eventFilter(watched, event);
    if (type == QEvent::ShortcutOverride) {
        // these keys are the panel's shortcuts elsewhere (Tab switches panels): the list takes them
        ke->accept();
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
    case Qt::Key_Insert: {
        // as in the panel: mark and go down
        QTreeWidgetItem *item = m_tree->currentItem();
        if (item && !item->data(0, PathRole).toString().isEmpty())
            item->setCheckState(0, item->checkState(0) == Qt::Checked ? Qt::Unchecked : Qt::Checked);
        if (QTreeWidgetItem *next = item ? m_tree->itemBelow(item) : nullptr)
            m_tree->setCurrentItem(next);
        return true;
    }
    default:
        return QWidget::eventFilter(watched, event); // Space marks, Enter shows the file
    }
}

void PaneroDuplicatesView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit closeRequested();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ================================================================ the controller

void PaneroDuplicatesController::setupActions(KActionCollection *collection, QObject *parent)
{
    if (!s_instance)
        s_instance = new PaneroDuplicatesController(parent);
    auto *action = new QAction(Icon(QStringLiteral("panero-duplicates"), Icon(QStringLiteral("edit-copy"))), i18n("Find D&uplicates…"), parent);
    action->setToolTip(i18n("Find files with the same content in the marked folders or in this folder"));
    collection->addAction(QStringLiteral("panero find duplicates"), action);
    connect(action, &QAction::triggered, s_instance, []() {
        if (!MAIN_VIEW || !MAIN_VIEW->activePanel())
            return;
        KrPanel *panel = MAIN_VIEW->activePanel();
        // the marked folders, otherwise the panel's folder
        QStringList folders;
        QStringList names;
        if (panel->view)
            panel->view->getSelectedItems(&names, false);
        for (const QString &name : qAsConst(names)) {
            FileItem *item = panel->func->files()->getFileItem(name);
            if (item && item->isDir() && item->getUrl().isLocalFile())
                folders << item->getUrl().toLocalFile();
        }
        if (folders.isEmpty() && panel->virtualPath().isLocalFile())
            folders << panel->virtualPath().toLocalFile();
        ask(panel, folders);
    });
}

PaneroDuplicatesController *PaneroDuplicatesController::instance()
{
    return s_instance;
}

PaneroDuplicatesController::PaneroDuplicatesController(QObject *parent)
    : QObject(parent)
{
}

PaneroDuplicatesController::~PaneroDuplicatesController()
{
    qApp->removeEventFilter(this);
    if (s_instance == this)
        s_instance = nullptr;
}

bool PaneroDuplicatesController::canSearch(const QString &folder)
{
    // the cloud test first: it reads nothing, while isDir() would wait for a network drive
    return !folder.isEmpty() && !inCloud(QDir::cleanPath(folder), cloudFolders()) && QFileInfo(folder).isDir();
}

void PaneroDuplicatesController::ask(KrPanel *panel, const QStringList &folders)
{
    QWidget *parent = krMainWindow;
    QStringList roots;
    for (const QString &folder : folders) {
        const QString clean = QDir::cleanPath(folder);
        if (canSearch(clean) && !roots.contains(clean))
            roots << clean;
    }
    if (roots.isEmpty()) {
        PaneroPopup popup(parent, PaneroPopup::Information, i18n("Duplicates are found only in folders on this computer"),
                          i18n("On a cloud or network drive every file would have to be downloaded to compare it."));
        popup.addButton(i18n("OK"), QIcon(), 1, PaneroPopup::Primary);
        PaneroDuplicatesView::trace(QStringLiteral("refused cloud"));
        popup.run();
        return;
    }
    const QString name = QFileInfo(roots.first()).fileName().isEmpty() ? roots.first() : QFileInfo(roots.first()).fileName();
    PaneroPopup popup(parent, PaneroPopup::Question,
                      roots.size() == 1 ? i18n("Find duplicates in “%1”", name) : i18np("Find duplicates in 1 folder", "Find duplicates in %1 folders", roots.size()),
                      i18n("Files with the same content are listed in groups. Nothing changes until you choose."));
    popup.setObjectName(QStringLiteral("paneroDuplicatesQuestion"));
    popup.setBadgeIcon(Icon(QStringLiteral("panero-duplicates"), Icon(QStringLiteral("edit-copy"))));
    KConfigGroup group(krConfig, "Panero Duplicates");
    auto *subfolders = new QCheckBox(i18n("Include &subfolders"), &popup);
    subfolders->setChecked(group.readEntry("Subfolders", true));
    popup.addContent(subfolders);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(i18n("&Find"), Icon(QStringLiteral("edit-find")), 1, PaneroPopup::Primary);
    PaneroDuplicatesView::trace(QStringLiteral("ask \"%1\" folders=%2 subfolders=%3").arg(name).arg(roots.size()).arg(subfolders->isChecked() ? 1 : 0));
    if (popup.run() != 1) {
        PaneroDuplicatesView::trace(QStringLiteral("ask cancelled"));
        return;
    }
    group.writeEntry("Subfolders", subfolders->isChecked());
    Q_UNUSED(panel)
    if (!s_instance)
        return;
    s_instance->open(roots, subfolders->isChecked());
}

ListPanel *PaneroDuplicatesController::sourcePanel() const
{
    if (!m_source || !m_source->currentPanel())
        return nullptr;
    return m_source->currentPanel()->gui;
}

bool PaneroDuplicatesController::isOpen() const
{
    return !m_host.isNull();
}

void PaneroDuplicatesController::open(const QStringList &roots, bool recursive)
{
    if (!MAIN_VIEW || !MAIN_VIEW->activeManager())
        return;
    QString scope;
    const QString name = QFileInfo(roots.first()).fileName().isEmpty() ? roots.first() : QFileInfo(roots.first()).fileName();
    if (roots.size() == 1)
        scope = recursive ? i18nc("Duplicates in …", "%1 and its subfolders", name) : name;
    else
        scope = recursive ? i18np("1 folder and its subfolders", "%1 folders and their subfolders", roots.size()) : i18np("1 folder", "%1 folders", roots.size());

    if (!isOpen()) {
        // Quick View closes first and restores the layout
        MAIN_VIEW->takeOverlay(this, [this]() { close(); });
        m_source = MAIN_VIEW->activeManager();
        m_host = MAIN_VIEW->inactiveManager();
        if (!m_view) {
            m_view = new PaneroDuplicatesView;
            connect(m_view, &PaneroDuplicatesView::closeRequested, this, &PaneroDuplicatesController::close);
            connect(m_view, &PaneroDuplicatesView::focusBackRequested, this, &PaneroDuplicatesController::focusSource);
            connect(m_view, &PaneroDuplicatesView::trashRequested, this, &PaneroDuplicatesController::trash);
            connect(m_view, &PaneroDuplicatesView::revealRequested, this, [](const QString &path) {
                // in the files' panel, the cursor on it; the list stays (Tab returns)
                PaneroDuplicatesView::trace(QStringLiteral("reveal %1").arg(QFileInfo(path).fileName()));
                PaneroViewerController::reveal(path, QSet<QString>());
            });
        }
        MAIN_VIEW->setQuickViewLayout(m_source);
        m_host->setOverlay(m_view);
        MAIN_VIEW->updatePanelVisibility(); // one-panel mode: the list appears beside the files
        // the covered side becomes active (a command, a click on its drive bar): show it again
        m_connections << connect(m_host, &PanelManager::setActiveManager, this, &PaneroDuplicatesController::close, Qt::QueuedConnection);
        qApp->installEventFilter(this);
        PaneroDuplicatesView::trace(QStringLiteral("opened source=%1").arg(m_source->isLeft() ? QStringLiteral("left") : QStringLiteral("right")));
    }
    m_view->start(roots, recursive, scope);
}

void PaneroDuplicatesController::close()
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
        m_view->stop();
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
    PaneroDuplicatesView::trace(QStringLiteral("closed"));
}

void PaneroDuplicatesController::focusSource()
{
    if (ListPanel *panel = sourcePanel()) {
        panel->slotFocusOnMe();
        if (panel->view && panel->view->widget())
            panel->view->widget()->setFocus(Qt::TabFocusReason);
        PaneroDuplicatesView::trace(QStringLiteral("focus=panel"));
    }
}

void PaneroDuplicatesController::trash()
{
    if (!m_view)
        return;
    QStringList leftOut;
    const QStringList paths = m_view->markedToTrash(&leftOut);
    QWidget *parent = krMainWindow;
    if (paths.isEmpty()) {
        PaneroPopup popup(parent, PaneroPopup::Warning, i18n("The marked files changed since the search"),
                          i18n("Nothing was moved. Use Find Again to compare them again."));
        popup.setItems(leftOut);
        popup.addButton(i18n("OK"), QIcon(), 1, PaneroPopup::Primary);
        PaneroDuplicatesView::trace(QStringLiteral("trash none left-out=%1").arg(leftOut.size()));
        popup.run();
        return;
    }
    QString text = PANERO_TEXT(i18n("One copy of each file stays. You can bring them back with Undo (Ctrl+Z) or from the Trash."),
                               i18n("One copy of each file stays. You can bring them back with Undo (Ctrl+Z) or from the Recycle Bin."));
    if (!leftOut.isEmpty())
        text += QLatin1Char(' ') + i18np("1 marked file changed since the search and stays.", "%1 marked files changed since the search and stay.", leftOut.size());
    PaneroPopup popup(parent, PaneroPopup::Question,
                      PANERO_TEXT(i18np("Move this duplicate to the Trash?", "Move these %1 duplicates to the Trash?", paths.size()),
                                  i18np("Move this duplicate to the Recycle Bin?", "Move these %1 duplicates to the Recycle Bin?", paths.size())),
                      text);
    popup.setObjectName(QStringLiteral("paneroDuplicatesTrash"));
    popup.setBadgeIcon(Icon(QStringLiteral("user-trash")));
    QStringList shown;
    for (const QString &path : paths)
        shown << QDir::toNativeSeparators(m_view->shownPath(path));
    popup.setItems(shown);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(PANERO_TEXT(i18n("Move to &Trash"), i18n("Move to &Recycle Bin")), Icon(QStringLiteral("user-trash")), 1, PaneroPopup::Primary);
    PaneroDuplicatesView::trace(QStringLiteral("trash ask %1 left-out=%2").arg(paths.size()).arg(leftOut.size()));
    if (popup.run() != 1) {
        PaneroDuplicatesView::trace(QStringLiteral("trash cancelled"));
        return;
    }
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls << QUrl::fromLocalFile(path);
    // the panel's job: Undo (Ctrl+Z) brings the files back
    ListPanel *panel = sourcePanel();
    KrJob *job = panel ? panel->func->files()->createDeleteJob(urls, true) : KrJob::createDeleteJob(urls, true);
    const QPointer<PaneroDuplicatesView> view(m_view);
    connect(job, &KrJob::terminated, this, [view](KrJob *) {
        if (view)
            view->removeGone();
    });
    PaneroDuplicatesView::trace(QStringLiteral("trash %1").arg(paths.size()));
    krJobMan->manageJob(job);
}

bool PaneroDuplicatesController::eventFilter(QObject *watched, QEvent *event)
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
    // Tab in the files moves into the list (not to the covered panel)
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
