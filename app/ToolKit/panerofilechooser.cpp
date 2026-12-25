/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofilechooser.h"
#include "../FileSystem/paneropaths.h"
#include "paneropathbar.h"

#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../FileSystem/paneroslowpaths.h"
#include "panerochooserplaces.h"
#include "panerochooserpreview.h"
#include "panerofolderlist.h"
#include "panerofoldertiles.h"
#include "panerofoldertree.h"
#include "paneromodebar.h"
#include "paneroplacessource.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"
#include "paneroviewswitch.h"

#include <KConfigGroup>
#include <KFilePlacesModel>
#include <KLocalizedString>
#include <KSharedConfig>
#include <KUrlComboBox>
#include <KUrlNavigator>
#include <kio_version.h>

#include <QAbstractButton>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QDropEvent>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrentRun>

namespace
{
constexpr int RecentFolders = 5;
constexpr int SidebarWidth = 220;
constexpr int QuickViewWidth = 360;
constexpr int FollowDelay = 150; ///< ms, as Quick View beside a panel
const char OpenProperty[] = "paneroFileChooserOpen";
const char Group[] = "Panero Chooser"; ///< the look, the same for every tool and program

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QString centreOf(const QWidget *widget)
{
    const QPoint centre = widget->mapToGlobal(widget->rect().center());
    return QStringLiteral("%1,%2").arg(centre.x()).arg(centre.y());
}

/// A path as people type or paste it: "~/Documents", "file:///home/…", quoted.
QString typedPath(QString text)
{
    text = text.trimmed();
    if (text.size() > 1 && (text.startsWith(QLatin1Char('"')) || text.startsWith(QLatin1Char('\''))) && text.endsWith(text.at(0)))
        text = text.mid(1, text.size() - 2);
    if (text.startsWith(QLatin1String("file:")))
        return QUrl(text).toLocalFile();
    const QString place = PaneroPaths::typed(text);
    return place.isEmpty() ? QDir::fromNativeSeparators(text) : place;
}

bool looksLikePath(const QString &text)
{
    return !text.contains(QLatin1Char('\n')) && (!PaneroPaths::typed(text).isEmpty() || text.startsWith(QLatin1String("file:/")));
}

QString folderName(const QString &folder)
{
    const QString name = QFileInfo(folder).fileName();
    return folder == QDir::homePath() ? i18n("Home") : name.isEmpty() ? folder : name;
}

/// A text of another program for a label whose "&" marks a letter.
QString withoutMnemonic(QString text)
{
    return text.replace(QLatin1Char('&'), QLatin1String("&&"));
}

/// The panels' rows: 24 px, room around the text.
class FileRow : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(int(PaneroFolderTree::RowHeight), option.fontMetrics.height() + 4));
        return size;
    }
};
}

void PaneroFileChooser::choose(QMainWindow *window, const Request &request, const std::function<void(const QStringList &)> &done)
{
    choose(window, request, [done](const Result &result) {
        done(result.paths);
    });
}

void PaneroFileChooser::choose(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done)
{
    if (!window || !window->centralWidget() || isOpen(window)) {
        done(Result());
        return;
    }
    new PaneroFileChooser(window, request, done);
}

bool PaneroFileChooser::isOpen(const QWidget *window)
{
    return window && window->property(OpenProperty).toBool();
}

// ================================================================ the parts

PaneroFileChooser::PaneroFileChooser(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done)
    : QWidget(window) // over the central widget, not in it: a stack's page switch would cover it
    , m_window(window)
    , m_request(request)
    , m_done(done)
{
    setObjectName(QStringLiteral("paneroFileChooser"));
    setAutoFillBackground(true);
    setAcceptDrops(true);
    window->setProperty(OpenProperty, true);

    // The mode bar replaces the tool's bars while the chooser is open.
    for (QToolBar *bar : window->findChildren<QToolBar *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (bar->isVisible()) {
            m_hiddenBars.append(bar);
            bar->hide();
        }
    }
    m_cancel = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    m_cancel->setToolTip(i18n("Choose nothing (Esc)"));
    m_accept = new QAction(request.action.isEmpty() ? i18n("Open") : request.action, this);
    if (!request.ownWindow) {
        m_bar = new PaneroModeBar(request.title, QStringLiteral("fileChooserBar"), window);
        m_bar->addStretch();
        m_bar->addTitle()->setText(request.title);
        m_bar->addStretch();
        // Cancel beside the main button, as in every mode (D-066)
        m_bar->addFixed(m_cancel);
        m_bar->addPrimary(m_accept);
        m_bar->show();
    }
    connect(m_cancel, &QAction::triggered, this, [this]() {
        finish({});
    });
    connect(m_accept, &QAction::triggered, this, &PaneroFileChooser::accept);

    const KConfigGroup look(KSharedConfig::openConfig(), Group);
    const QStringList recent = KConfigGroup(KSharedConfig::openConfig(), request.settingsGroup).readEntry("Chooser Folders", QStringList());
    // the start: the given folder, else the one used last, else Documents. (Nothing on a
    // cloud drive or phone is looked at here: the list says it when it is not there.)
    const auto usable = [](const QString &folder) {
        return !folder.isEmpty() && (PaneroSlowPaths::isSlowPath(folder) || QFileInfo(folder).isDir());
    };
    QString start = request.startFolder;
    if (!usable(start))
        start = recent.value(0);
    if (!usable(start))
        start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!usable(start))
        start = QDir::homePath();

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_split = new QSplitter(Qt::Horizontal, this);
    m_split->setChildrenCollapsible(false);
    m_split->setHandleWidth(4);
    layout->addWidget(m_split);

    // left: the sidebar; recent files only when files are opened, and only of the kind wanted
    QStringList folders = recent;
    if (!request.startFolder.isEmpty()) {
        folders.removeAll(request.startFolder);
        folders.prepend(request.startFolder);
    }
    std::function<bool(const QString &)> fileShown;
    if (request.kind == Kind::Files)
        fileShown = [this](const QString &name) { return m_files && m_files->matches(name); };
    m_files = new PaneroFolderList(this);
    m_files->setFoldersOnly(request.kind == Kind::Folder);

    auto *right = new QWidget(m_split);
    auto *column = new QVBoxLayout(right);
    column->setContentsMargins(4, 6, 8, 8);
    column->setSpacing(6);
    column->addWidget(buildPathRow());
    m_pathNote = PaneroPopupParts::problemLine(right);
    column->addWidget(m_pathNote);

    m_views = new QStackedWidget(right);
    m_list = new QTreeView(m_views);
    m_list->setObjectName(QStringLiteral("fileChooserList"));
    m_list->setAccessibleName(i18n("Files"));
    m_list->setModel(m_files);
    m_list->setItemDelegate(new FileRow(m_list));
    m_list->setIconSize(QSize(22, 22));
    m_list->setAlternatingRowColors(true);
    m_list->setRootIsDecorated(false);
    m_list->setItemsExpandable(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setSelectionMode(request.multiple ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setFrameShape(QFrame::StyledPanel);
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(qBound(0, look.readEntry("Sort Column", 0), int(PaneroFolderList::ColumnCount) - 1),
                         look.readEntry("Sort Descending", false) ? Qt::DescendingOrder : Qt::AscendingOrder);
    QHeaderView *header = m_list->header();
    paneroSortArrows(header);
    header->setStretchLastSection(false);
    header->setSectionsMovable(false);
    header->setSectionResizeMode(PaneroFolderList::Name, QHeaderView::Stretch);
    const QFontMetrics metrics = m_list->fontMetrics();
    header->resizeSection(PaneroFolderList::Extension, metrics.horizontalAdvance(QStringLiteral("tar.gz")) + 24);
    header->resizeSection(PaneroFolderList::Size, metrics.horizontalAdvance(QStringLiteral("1,023.9 MiB")) + 20);
    header->resizeSection(PaneroFolderList::Modified, metrics.horizontalAdvance(QLocale().toString(QDateTime({2026, 12, 28}, {22, 58}), QLocale::ShortFormat)) + 28);
    paneroThinScrollBars(m_list);
    m_tiles = new PaneroFolderTiles(m_files, m_views);
    m_tiles->setObjectName(QStringLiteral("fileChooserTiles"));
    m_tiles->setAccessibleName(m_list->accessibleName());
    m_tiles->setSelectionMode(m_list->selectionMode());
    m_tiles->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tiles->setFrameShape(QFrame::StyledPanel);
    m_tiles->setThumbnailSize(look.readEntry("Thumbnail Size", int(PaneroFolderTiles::DefaultSize)));
    QItemSelectionModel *own = m_tiles->selectionModel();
    m_tiles->setSelectionModel(m_list->selectionModel());
    delete own;
    paneroThinScrollBars(m_tiles);
    m_views->addWidget(m_list);
    m_views->addWidget(m_tiles);
    m_view = m_list;
    column->addWidget(m_views, 1);

    m_message = new QWidget(m_views);
    auto *messageLayout = new QVBoxLayout(m_message);
    m_messageText = new QLabel(m_message);
    m_messageText->setTextFormat(Qt::PlainText); // it names folders
    m_messageText->setAlignment(Qt::AlignCenter);
    m_messageText->setWordWrap(true);
    m_messageButton = new QPushButton(m_message);
    messageLayout->addWidget(m_messageText);
    messageLayout->addWidget(m_messageButton, 0, Qt::AlignCenter);
    m_message->hide();
    connect(m_messageButton, &QPushButton::clicked, this, &PaneroFileChooser::cancelOpening);

    m_bottom = buildBottomRow();
    if (m_bottom)
        column->addWidget(m_bottom);
    applyFilter();

    m_places = new PaneroChooserPlaces(folders, fileShown, m_split);
    m_split->insertWidget(0, m_places);
    m_split->setStretchFactor(0, 0);
    m_split->setStretchFactor(1, 1);
    m_split->setSizes({look.readEntry("Sidebar Width", SidebarWidth), 2000});
    m_places->setSectionSizes(look.readEntry("Sidebar Sections", QList<int>()));

    connectParts();
    const bool hidden = look.readEntry("Show Hidden", KConfigGroup(KSharedConfig::openConfig(), "Look&Feel").readEntry("Show Hidden", false));
    setShowHidden(hidden);
    setThumbnails(look.readEntry("Thumbnails", false));

    setGeometry(window->centralWidget()->geometry());
    window->centralWidget()->installEventFilter(this);
    qApp->installEventFilter(this);
    raise();
    QWidget::show();
    go(start);
    if (m_quickView)
        setQuickView(look.readEntry("Quick View", false));
    if (m_name) {
        // the name is typed first; the extension stays (as other Save dialogs do)
        m_name->setFocus();
        const int dot = m_name->text().lastIndexOf(QLatin1Char('.'));
        m_name->setSelection(0, dot > 0 ? dot : m_name->text().size());
    } else {
        m_view->setFocus();
    }
    trace(QStringLiteral("open title=%1 folder=%2").arg(request.title, start));
}

QWidget *PaneroFileChooser::buildPathRow()
{
    auto *row = new QWidget(this);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    const auto button = [this, row, layout](const QString &icon, const QString &name, const QString &tip) {
        auto *tool = new QToolButton(row);
        tool->setObjectName(name);
        tool->setIcon(PaneroToolIcons::icon(icon));
        tool->setIconSize(QSize(18, 18));
        tool->setAutoRaise(true);
        tool->setToolTip(tip);
        tool->setAccessibleName(tip.section(QLatin1String(" ("), 0, 0));
        tool->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(tool);
        return tool;
    };
    m_back = button(QStringLiteral("go-previous"), QStringLiteral("fileChooserBack"), i18n("Back (Alt+Left)"));
    m_forward = button(QStringLiteral("go-next"), QStringLiteral("fileChooserForward"), i18n("Forward (Alt+Right)"));
    m_up = button(QStringLiteral("go-up"), QStringLiteral("fileChooserUp"), i18n("Folder Above (Backspace)"));
    // the panels' path bar: a click on a folder of the path, a menu of the folders beside
    // it, a click on the empty part (or Ctrl+L) to type
    m_path = PaneroPathBar::create(row);
    m_path->setObjectName(QStringLiteral("fileChooserPath"));
    m_path->setPlacesSelectorVisible(false);
    // no list of protocols: files on this computer only
    m_path->setSupportedSchemes({QStringLiteral("file")});
    m_path->setAccessibleName(i18n("Path"));
    m_path->setToolTip(i18n("Click a folder of the path, or type a path (Ctrl+L)"));
    layout->addWidget(m_path, 1);
    m_newFolder = button(QStringLiteral("folder-new"), QStringLiteral("fileChooserNewFolder"), i18n("New Folder (F7)"));
    m_hidden = button(QStringLiteral("view-hidden"), QStringLiteral("fileChooserHidden"), i18n("Hidden Files (Ctrl+H)"));
    m_hidden->setCheckable(true);
    layout->addSpacing(6);
    // the panels' two views and their keys
    m_viewSwitch = new PaneroViewSwitch(row);
    const auto half = [](QToolButton *view, const QString &icon, const QString &name, const QString &tip) {
        view->setIcon(PaneroToolIcons::icon(icon));
        view->setIconSize(QSize(18, 18));
        view->setToolTip(tip);
        view->setAccessibleName(name);
    };
    half(m_viewSwitch->details(), QStringLiteral("view-list-details"), i18n("Details"), i18n("Details (Alt+Shift+D)"));
    half(m_viewSwitch->thumbnails(), QStringLiteral("view-preview"), i18n("Thumbnails"), i18n("Thumbnails (Alt+Shift+T)"));
    layout->addWidget(m_viewSwitch);
    layout->addSpacing(4);
    m_sort = button(QStringLiteral("view-sort"), QStringLiteral("fileChooserSort"), i18n("Sort"));
    m_sort->setPopupMode(QToolButton::InstantPopup);
    auto *order = new QMenu(m_sort);
    connect(order, &QMenu::aboutToShow, this, [this, order]() { fillSortMenu(order); });
    m_sort->setMenu(order);
    if (PaneroChooserPreview::instance()) {
        layout->addSpacing(6);
        m_quickView = button(QStringLiteral("panero-quick-view"), QStringLiteral("fileChooserQuickView"), i18n("Quick View (Ctrl+Q)"));
        if (m_quickView->icon().isNull())
            m_quickView->setIcon(QIcon::fromTheme(QStringLiteral("document-preview")));
        m_quickView->setCheckable(true);
    }
    return row;
}

QWidget *PaneroFileChooser::buildBottomRow()
{
    const bool save = m_request.kind == Kind::Save;
    if (!save && !m_request.writes && !m_request.ownWindow && m_request.filters.size() < 2 && m_request.choices.isEmpty())
        return nullptr;
    auto *bottom = new QWidget(this);
    auto *column = new QVBoxLayout(bottom);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(8);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    column->addLayout(row);
    m_note = PaneroPopupParts::problemLine(bottom);
    column->insertWidget(save ? 1 : 0, m_note); // below the name, or above the buttons
    QHBoxLayout *last = row; // the program's choices, and the buttons in a window of its own
    if (save) {
        auto *label = new QLabel(i18n("&Name:"), bottom);
        m_name = new QLineEdit(bottom);
        m_name->setObjectName(QStringLiteral("fileChooserName"));
        m_name->setAccessibleName(i18n("Name"));
        setName(m_request.name.section(QLatin1Char('/'), -1)); // a name; paths are the user's
        PaneroPopupParts::styleField(m_name);
        label->setBuddy(m_name);
        row->addWidget(label);
        row->addWidget(m_name, 1);
        connect(m_name, &QLineEdit::textEdited, this, [this]() { m_nameTyped = true; });
        connect(m_name, &QLineEdit::textChanged, this, &PaneroFileChooser::updateState);
        connect(m_name, &QLineEdit::returnPressed, this, &PaneroFileChooser::accept);
        if (m_request.ownWindow) {
            last = new QHBoxLayout;
            last->setSpacing(8);
            column->addLayout(last);
        }
    } else if (!m_request.ownWindow) {
        row->addStretch(1);
    }
    for (const Choice &choice : qAsConst(m_request.choices)) {
        if (choice.options.isEmpty()) {
            auto *box = new QCheckBox(withoutMnemonic(choice.label), bottom);
            box->setChecked(choice.value == QLatin1String("true"));
            last->addWidget(box);
            m_choices.insert(choice.id, box);
            continue;
        }
        auto *label = new QLabel(bottom);
        label->setTextFormat(Qt::PlainText); // another program's words
        label->setText(withoutMnemonic(choice.label));
        auto *list = new QComboBox(bottom);
        for (const auto &option : choice.options)
            list->addItem(option.second, option.first);
        list->setCurrentIndex(qMax(0, list->findData(choice.value)));
        PaneroPopupParts::styleField(list);
        label->setBuddy(list);
        last->addWidget(label);
        last->addWidget(list);
        m_choices.insert(choice.id, list);
    }
    if (m_request.filters.size() > 1) {
        m_filterBox = new QComboBox(bottom);
        m_filterBox->setObjectName(QStringLiteral("fileChooserFilter"));
        m_filterBox->setAccessibleName(i18n("Kind of file"));
        for (const Filter &filter : qAsConst(m_request.filters))
            m_filterBox->addItem(filter.name);
        m_filterBox->setCurrentIndex(qBound(0, m_request.filter, m_request.filters.size() - 1));
        // a program may name dozens of endings: the row does not get wider than the window
        m_filterBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_filterBox->setMinimumContentsLength(18);
        PaneroPopupParts::styleField(m_filterBox);
        row->addWidget(m_filterBox);
    }
    if (m_request.ownWindow) {
        last->addStretch(1);
        auto *cancel = new QPushButton(m_cancel->text(), bottom);
        cancel->setToolTip(m_cancel->toolTip());
        PaneroPopup::styleButton(cancel, PaneroPopup::Cancel);
        connect(cancel, &QPushButton::clicked, m_cancel, &QAction::trigger);
        auto *accept = new QPushButton(m_accept->text(), bottom);
        PaneroPopup::styleButton(accept, PaneroPopup::Primary);
        accept->setEnabled(m_accept->isEnabled());
        connect(accept, &QPushButton::clicked, m_accept, &QAction::trigger);
        connect(m_accept, &QAction::changed, accept, [this, accept]() {
            accept->setEnabled(m_accept->isEnabled());
        });
        last->addWidget(cancel);
        last->addWidget(accept);
    }
    PaneroPopupParts::styleComboLists(bottom);
    return bottom;
}

void PaneroFileChooser::connectParts()
{
    // the files have the keyboard then, as a panel has after a click in the sidebar
    connect(m_places, &PaneroChooserPlaces::folderChosen, this, [this](const QString &folder) {
        go(folder);
        m_view->setFocus();
    });
    connect(m_places, &PaneroChooserPlaces::fileChosen, this, [this](const QString &path) {
        const QFileInfo file(path); // (the name and folder only: nothing is looked at)
        go(file.path(), file.fileName());
        m_view->setFocus();
    });
    connect(m_places, &PaneroChooserPlaces::openRequested, this, [this](const QString &id, const QString &label) {
        m_select.clear();
        openPlace(id, label);
        m_view->setFocus();
    });
    connect(m_back, &QToolButton::clicked, this, [this]() { step(-1); });
    connect(m_forward, &QToolButton::clicked, this, [this]() { step(1); });
    connect(m_up, &QToolButton::clicked, this, &PaneroFileChooser::up);
    connect(m_newFolder, &QToolButton::clicked, this, &PaneroFileChooser::newFolder);
    connect(m_hidden, &QToolButton::toggled, this, [this](bool on) {
        setShowHidden(on);
        KConfigGroup(KSharedConfig::openConfig(), Group).writeEntry("Show Hidden", on);
    });
    connect(m_path, &KUrlNavigator::urlChanged, this, [this](const QUrl &url) {
        if (url.isLocalFile() && QDir::cleanPath(url.toLocalFile()) != m_folder)
            go(url.toLocalFile());
    });
    connect(m_path, &KUrlNavigator::urlsDropped, this, [this](const QUrl &, QDropEvent *event) {
        dropEvent(event);
    });
    connect(m_list, &QTreeView::activated, this, &PaneroFileChooser::activated);
    connect(m_tiles, &PaneroFolderTiles::activated, this, &PaneroFileChooser::activated);
    connect(m_list->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PaneroFileChooser::updateState);
    connect(m_viewSwitch, &PaneroViewSwitch::clicked, this, [this]() { setThumbnails(m_view == m_list); });
    if (m_quickView) {
        m_follow = new QTimer(this);
        m_follow->setSingleShot(true);
        m_follow->setInterval(FollowDelay);
        connect(m_follow, &QTimer::timeout, this, &PaneroFileChooser::showInQuickView);
        connect(m_quickView, &QToolButton::clicked, this, &PaneroFileChooser::setQuickView);
        connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, m_follow, QOverload<>::of(&QTimer::start));
        connect(m_files, &PaneroFolderList::modelReset, m_follow, QOverload<>::of(&QTimer::start));
    }
    connect(m_list->header(), &QHeaderView::sortIndicatorChanged, this, [](int column, Qt::SortOrder order) {
        KConfigGroup look(KSharedConfig::openConfig(), Group);
        look.writeEntry("Sort Column", column);
        look.writeEntry("Sort Descending", order == Qt::DescendingOrder);
    });
    // the list is filled again when the folder changes on the disk: the selection stays
    connect(m_files, &PaneroFolderList::modelAboutToBeReset, this, &PaneroFileChooser::keepSelection);
    connect(m_files, &PaneroFolderList::modelReset, this, &PaneroFileChooser::restoreSelection);
    connect(m_files, &PaneroFolderList::listed, this, &PaneroFileChooser::listed);
    connect(m_files, &PaneroFolderList::failed, this, &PaneroFileChooser::listingFailed);
    connect(m_files, &PaneroFolderList::gone, this, &PaneroFileChooser::leaveGoneFolder);
    if (m_filterBox) {
        connect(m_filterBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
            trace(QStringLiteral("filter %1").arg(m_filterBox->currentText()));
            applyFilter();
            m_places->refreshRecent();
            listed();
        });
    }
}

PaneroFileChooser::~PaneroFileChooser()
{
    qApp->removeEventFilter(this);
}

void PaneroFileChooser::trace(const QString &text) const
{
    if (tracing())
        qInfo("ui: chooser %s", qPrintable(text));
}

void PaneroFileChooser::traceGeometry() const
{
    trace(QStringLiteral("geometry list=%1 places=%2 location=%3 newfolder=%4 hidden=%5 details=%6 thumbnails=%7")
              .arg(centreOf(m_view->viewport()), centreOf(m_places), centreOf(m_path), centreOf(m_newFolder), centreOf(m_hidden),
                   centreOf(m_viewSwitch->details()), centreOf(m_viewSwitch->thumbnails()))
          + QStringLiteral(" sort=") + centreOf(m_sort)
          + (m_quickView ? QStringLiteral(" quickview=") + centreOf(m_quickView) : QString()) + QStringLiteral(" rows:") + m_places->traceRows());
}

// ================================================================ going to a folder

void PaneroFileChooser::go(const QString &folder, const QString &select)
{
    const QString clean = QDir::cleanPath(folder);
    PaneroPlacesSource *source = PaneroPlacesSource::instance();
    cancelOpening();
    if (source && !source->isReady(clean)) {
        // on a cloud drive that is not connected yet
        const QString id = PaneroPlacesSource::folderId(clean);
        m_select = select;
        openPlace(id, folderName(PaneroSlowPaths::mountRoot(clean)));
        return;
    }
    showFolder(clean, select);
}

void PaneroFileChooser::showFolder(const QString &folder, const QString &select)
{
    ++m_question;
    if (!m_stepping && (m_historyAt < 0 || m_history.at(m_historyAt) != folder)) {
        m_history = m_history.mid(0, m_historyAt + 1);
        m_history << folder;
        m_historyAt = m_history.size() - 1;
    }
    m_folder = folder;
    m_select = select;
    say(QString());
    m_files->setFolder(folder);
    // a folder that takes its time says so
    QTimer::singleShot(400, this, [this, folder]() {
        if (!m_finished && m_folder == folder && m_files->isLoading() && m_files->rowCount() == 0)
            say(i18n("Reading “%1”…", folderName(folder)));
    });
    if (m_path->isUrlEditable())
        m_path->setUrlEditable(false);
    clearPathNote();
    // on a cloud drive the path starts with the drive ("OneDrive › Scans"), not with the
    // folder Panero keeps it in
    m_path->setShowFullPath(PaneroSlowPaths::mountRoot(folder).isEmpty()
                            && KConfigGroup(KSharedConfig::openConfig(), "Look&Feel").readEntry("Navigator Full Path", true));
    m_path->setLocationUrl(QUrl::fromLocalFile(folder));
    m_places->setCurrentFolder(folder);
    m_back->setEnabled(m_historyAt > 0);
    m_forward->setEnabled(m_historyAt < m_history.size() - 1);
    m_up->setEnabled(folder != QDir::rootPath() && !PaneroSlowPaths::isCloudRoot(folder));
    trace(QStringLiteral("folder %1").arg(folder));
    updateState();
}

void PaneroFileChooser::step(int direction)
{
    const int at = m_historyAt + direction;
    if (at < 0 || at >= m_history.size())
        return;
    const QString from = m_folder;
    m_historyAt = at;
    m_stepping = true;
    // back to the folder above: the cursor on the one it came from, as in the panels
    const QString to = m_history.at(at);
    go(to, QFileInfo(from).path() == to ? QFileInfo(from).fileName() : QString());
    m_stepping = false;
}

void PaneroFileChooser::up()
{
    if (m_up->isEnabled())
        go(QFileInfo(m_folder).path(), QFileInfo(m_folder).fileName());
}

void PaneroFileChooser::openPlace(const QString &id, const QString &label)
{
    PaneroPlacesSource *source = PaneroPlacesSource::instance();
    if (!source)
        return;
    const QString select = m_select;
    cancelOpening();
    m_opening = id;
    m_places->setOpening(id);
    say(i18n("Connecting to “%1”…", label), i18n("Cancel"));
    trace(QStringLiteral("opening %1").arg(id));
    source->open(id, this, [this, id, label, select](const QString &path, const QString &error) {
        if (m_finished || m_opening != id)
            return;
        m_opening.clear();
        m_places->setOpening(QString());
        if (path.isEmpty()) {
            trace(QStringLiteral("not opened %1: %2").arg(id, error));
            say(error.isEmpty() ? i18n("“%1” could not be opened.", label) : error);
            return;
        }
        showFolder(QDir::cleanPath(path), select);
    });
}

void PaneroFileChooser::cancelOpening()
{
    if (m_opening.isEmpty())
        return;
    const QString id = m_opening;
    m_opening.clear();
    if (PaneroPlacesSource *source = PaneroPlacesSource::instance())
        source->cancel(id);
    m_places->setOpening(QString());
    trace(QStringLiteral("opening canceled %1").arg(id));
    // back to the folder that was shown
    if (m_folder.isEmpty())
        showFolder(QDir::homePath(), QString());
    else
        listed();
}

void PaneroFileChooser::listed()
{
    if (m_finished || !m_opening.isEmpty() || m_files->isLoading())
        return;
    if (!m_select.isEmpty()) {
        const QModelIndex index = m_files->indexOf(m_select);
        m_select.clear();
        if (index.isValid()) {
            m_view->setCurrentIndex(index);
            m_view->scrollTo(index, QAbstractItemView::PositionAtCenter);
        }
    }
    if (m_files->rowCount() > 0)
        say(QString());
    else if (m_files->unreadableNames() && !m_files->hasEntries())
        say(i18np("One file is not shown: its name is written in an old way (not UTF-8).",
                  "%1 files are not shown: their names are written in an old way (not UTF-8).", m_files->unreadableNames()));
    else if (m_request.kind == Kind::Folder)
        say(i18n("No folders in “%1”", folderName(m_folder)));
    else
        say(m_files->isFiltered() && m_files->hasEntries() ? i18n("No files of this kind in “%1”", folderName(m_folder))
                                                           : i18n("“%1” is empty", folderName(m_folder)));
    updateState();
    if (tracing()) {
        QStringList names;
        for (int row = 0; row < m_files->rowCount(); ++row)
            names << m_files->entry(m_files->index(row, 0))->name;
        names.sort();
        trace(QStringLiteral("listed %1: %2").arg(names.size()).arg(names.join(QLatin1Char('|'))));
        QTimer::singleShot(400, this, [this]() {
            if (!m_finished)
                traceGeometry();
        });
    }
}

void PaneroFileChooser::listingFailed(const QString &message)
{
    trace(QStringLiteral("not listed %1: %2").arg(m_folder, message));
    say(message);
    updateState();
}

void PaneroFileChooser::leaveGoneFolder()
{
    const QString above = QFileInfo(m_folder).path();
    if (above == m_folder)
        return;
    m_folder = above; // climbing: the next question is about the one above
    const int question = ++m_question;
    PaneroFolderList::ask(above, this, [this, above, question](const PaneroFolderList::Facts &facts) {
        if (m_finished || question != m_question)
            return;
        if (facts.dir)
            showFolder(above, QString());
        else
            leaveGoneFolder();
    });
}

void PaneroFileChooser::setShowHidden(bool show)
{
    m_hidden->setChecked(show);
    m_files->setShowHidden(show);
    m_places->setShowHidden(show);
    if (!m_folder.isEmpty())
        listed();
}

void PaneroFileChooser::say(const QString &text, const QString &button)
{
    m_messageText->setText(text);
    m_messageButton->setText(button);
    m_messageButton->setVisible(!button.isEmpty());
    m_message->setVisible(!text.isEmpty());
    placeMessage();
    if (!text.isEmpty())
        trace(QStringLiteral("says %1").arg(text));
}

void PaneroFileChooser::placeMessage()
{
    const QRect area = m_view->viewport()->geometry();
    const QSize size(qMin(area.width() - 20, 420), qMin(area.height(), m_message->heightForWidth(qMin(area.width() - 20, 420))));
    m_message->setGeometry(QRect(area.center() - QPoint(size.width() / 2, size.height() / 2 + area.height() / 8), size));
    m_message->raise();
}

void PaneroFileChooser::keepSelection()
{
    m_keptNames = selectedNames(true) + selectedNames(false);
    const PaneroFolderList::Entry *current = m_files->entry(m_list->currentIndex());
    m_keptCurrent = current ? current->name : QString();
    m_keptScroll = m_view->verticalScrollBar()->value();
}

void PaneroFileChooser::restoreSelection()
{
    if (m_keptNames.isEmpty() && m_keptCurrent.isEmpty())
        return;
    const QModelIndex current = m_files->indexOf(m_keptCurrent);
    if (current.isValid())
        m_list->selectionModel()->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
    for (const QString &name : qAsConst(m_keptNames)) {
        const QModelIndex index = m_files->indexOf(name);
        if (index.isValid())
            m_list->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    m_view->doItemsLayout();
    m_view->verticalScrollBar()->setValue(m_keptScroll);
}

// ================================================================ typing a path

void PaneroFileChooser::editPath(const QString &text)
{
    m_path->setUrlEditable(true);
    KUrlComboBox *editor = m_path->editor();
    if (!text.isEmpty())
        editor->setEditText(text);
    editor->setFocus();
    connect(editor, &QComboBox::editTextChanged, this, &PaneroFileChooser::clearPathNote, Qt::UniqueConnection);
    if (text.isEmpty() && editor->lineEdit())
        editor->lineEdit()->selectAll();
}

void PaneroFileChooser::clearPathNote()
{
    PaneroPopupParts::setProblem(m_pathNote, QString());
}

void PaneroFileChooser::typed(const QString &text)
{
    const QString path = typedPath(text);
    if (path.isEmpty()) {
        m_path->setUrlEditable(false);
        m_view->setFocus();
        return;
    }
    const auto refuse = [this, text](const QString &reason) {
        trace(QStringLiteral("typed refused: %1 (%2)").arg(reason, text));
        PaneroPopupParts::setProblem(m_pathNote, reason);
        editPath();
    };
    if (path.contains(QLatin1String(":/")) && PaneroPaths::typed(path).isEmpty()) { // (not "C:/")
        refuse(i18n("Only folders on this computer and the drives on the left can be used here."));
        return;
    }
    const QString full = QDir::cleanPath(QDir(m_folder).absoluteFilePath(path));
    PaneroPlacesSource *source = PaneroPlacesSource::instance();
    if (source && !source->isReady(full)) {
        go(full);
        return;
    }
    const int question = ++m_question;
    PaneroFolderList::ask(full, this, [=](const PaneroFolderList::Facts &facts) {
        if (m_finished || question != m_question)
            return;
        const QFileInfo target(facts.path);
        if (facts.dir) {
            go(facts.path);
            m_view->setFocus();
        } else if (m_request.kind == Kind::Save && facts.parentExists) {
            // a name, or a path to a new file: saved there
            if (target.path() != m_folder)
                showFolder(target.path(), QString());
            m_path->setUrlEditable(false);
            setName(target.fileName());
            acceptName(target.fileName());
        } else if (facts.exists && m_request.kind == Kind::Files
                   // another program's filters are what it suggests; a tool opens only its own kind
                   && (m_request.nameFilters.isEmpty() || m_files->matches(target.fileName()))) {
            trace(QStringLiteral("typed %1").arg(target.fileName()));
            finish({facts.path});
        } else if (facts.exists) {
            refuse(m_request.kind == Kind::Folder ? i18n("“%1” is a file, not a folder.", target.fileName())
                                                  : i18n("“%1” is not a file of the kind wanted here.", target.fileName()));
        } else {
            refuse(i18n("There is no “%1”.", facts.path));
        }
    });
}

void PaneroFileChooser::dragEnterEvent(QDragEnterEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    if (!urls.isEmpty() && urls.first().isLocalFile())
        event->acceptProposedAction();
}

void PaneroFileChooser::dropEvent(QDropEvent *event)
{
    // a file from a file manager's window: shown here, ready to be chosen
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty() || !urls.first().isLocalFile())
        return;
    event->setDropAction(Qt::CopyAction);
    event->accept();
    const int question = ++m_question;
    PaneroFolderList::ask(urls.first().toLocalFile(), this, [this, question](const PaneroFolderList::Facts &facts) {
        if (m_finished || question != m_question || !facts.exists)
            return;
        if (facts.dir)
            go(facts.path);
        else
            go(QFileInfo(facts.path).path(), QFileInfo(facts.path).fileName());
    });
}

// ================================================================ a new folder

void PaneroFileChooser::newFolder()
{
    PaneroPopup popup(m_window, PaneroPopup::Question, i18n("New folder in “%1”", folderName(m_folder)));
    popup.setBadgeIcon(PaneroToolIcons::icon(QStringLiteral("folder-new")));
    auto *field = new QLineEdit(&popup);
    field->setAccessibleName(i18n("Name"));
    field->setPlaceholderText(i18n("Name"));
    PaneroPopupParts::styleField(field);
    QLabel *problem = PaneroPopupParts::problemLine(&popup);
    popup.addContent(field);
    popup.addContent(problem);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *create = popup.addButton(i18n("Create"), QIcon(), 1, PaneroPopup::Primary);
    create->setEnabled(false);
    connect(field, &QLineEdit::textChanged, &popup, [&]() {
        const QString name = field->text().trimmed();
        const QString text = name.isEmpty() ? QString() : PaneroPopupParts::nameProblem(name, m_files->find(name) != nullptr, true);
        PaneroPopupParts::setProblem(problem, text);
        create->setEnabled(!name.isEmpty() && text.isEmpty());
        popup.updateSize();
    });
    popup.setInitialFocus(field);
    trace(QStringLiteral("new folder asked"));
    if (popup.run() != 1 || m_finished)
        return;
    const QString path = QDir(m_folder).filePath(field->text().trimmed());
    auto *made = new QFutureWatcher<bool>(this);
    const int question = ++m_question;
    connect(made, &QFutureWatcher<bool>::finished, this, [this, made, path, question]() {
        made->deleteLater();
        if (m_finished || question != m_question)
            return;
        trace(QStringLiteral("new folder %1 made=%2").arg(path).arg(int(made->result())));
        if (made->result()) {
            go(path); // for the file to be saved, or to be the folder chosen
            return;
        }
        PaneroPopup failed(m_window, PaneroPopup::Error, i18n("The folder could not be created"),
                           i18n("“%1” may not be changed by you, or the drive is full.", folderName(m_folder)));
        failed.addButton(i18n("OK"), QIcon(), 1, PaneroPopup::Primary);
        failed.run();
    });
    made->setFuture(QtConcurrent::run([path]() { return QDir().mkdir(path); }));
}

// ================================================================ how the files show

void PaneroFileChooser::setThumbnails(bool on)
{
    m_viewSwitch->setThumbnails(on);
    QAbstractItemView *view = on ? static_cast<QAbstractItemView *>(m_tiles) : m_list;
    if (view == m_view)
        return;
    const bool focus = m_view->hasFocus();
    m_view = view;
    // the thumbnails have one column: a cursor on "Size" would be nowhere in them
    const QModelIndex current = m_view->currentIndex().siblingAtColumn(0);
    if (current.isValid())
        m_view->selectionModel()->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
    m_views->setCurrentWidget(view);
    if (focus)
        view->setFocus();
    if (current.isValid())
        view->scrollTo(current);
    placeMessage();
    trace(QStringLiteral("view %1").arg(on ? QStringLiteral("thumbnails %1").arg(m_tiles->thumbnailSize()) : QStringLiteral("details")));
    QTimer::singleShot(0, this, &PaneroFileChooser::traceGeometry);
}

void PaneroFileChooser::zoom(int direction)
{
    // as in the panels: Details zooms into the smallest thumbnails, and those out to Details
    if (m_view == m_list) {
        if (direction < 0)
            return;
        m_tiles->setThumbnailSize(0);
        setThumbnails(true);
    } else if (!m_tiles->zoom(direction)) {
        if (direction < 0) {
            setThumbnails(false);
            m_tiles->setThumbnailSize(PaneroFolderTiles::DefaultSize); // for the button
        }
    } else {
        m_view->scrollTo(m_view->currentIndex());
        trace(QStringLiteral("view thumbnails %1").arg(m_tiles->thumbnailSize()));
    }
}

void PaneroFileChooser::fillSortMenu(QMenu *menu)
{
    menu->clear();
    const int column = m_list->header()->sortIndicatorSection();
    const Qt::SortOrder order = m_list->header()->sortIndicatorOrder();
    const auto add = [this, menu](QActionGroup *group, const QString &text, bool on, int by, Qt::SortOrder to) {
        QAction *action = menu->addAction(text);
        action->setCheckable(true);
        action->setChecked(on);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, by, to]() { m_list->sortByColumn(by, to); });
    };
    auto *columns = new QActionGroup(menu);
    add(columns, i18nc("sort by", "Name"), column == PaneroFolderList::Name, PaneroFolderList::Name, order);
    add(columns, i18nc("sort by", "Extension"), column == PaneroFolderList::Extension, PaneroFolderList::Extension, order);
    add(columns, i18nc("sort by", "Size"), column == PaneroFolderList::Size, PaneroFolderList::Size, order);
    add(columns, i18nc("sort by", "Modified"), column == PaneroFolderList::Modified, PaneroFolderList::Modified, order);
    menu->addSeparator();
    auto *orders = new QActionGroup(menu);
    add(orders, i18nc("sort order", "Ascending"), order == Qt::AscendingOrder, column, Qt::AscendingOrder);
    add(orders, i18nc("sort order", "Descending"), order == Qt::DescendingOrder, column, Qt::DescendingOrder);
}

void PaneroFileChooser::setQuickView(bool on)
{
    PaneroChooserPreview *preview = PaneroChooserPreview::instance();
    if (!preview || !m_quickView)
        return;
    m_quickView->setChecked(on);
    if (on == (m_pane && m_pane->isVisibleTo(m_split)))
        return;
    trace(QStringLiteral("quick view %1").arg(on ? QStringLiteral("on") : QStringLiteral("off")));
    if (!on) {
        if (m_pane->isAncestorOf(QApplication::focusWidget()))
            m_view->setFocus();
        preview->show(m_pane, {});
        m_pane->hide();
        return;
    }
    const QList<int> sizes = m_split->sizes();
    if (!m_pane) {
        m_pane = preview->create(m_split, [this]() { setQuickView(false); });
        m_pane->setMinimumWidth(200);
        m_split->addWidget(m_pane);
        m_split->setStretchFactor(2, 0);
    }
    m_pane->show();
    const int files = sizes.value(1);
    const int wanted = KConfigGroup(KSharedConfig::openConfig(), Group).readEntry("Quick View Width", int(QuickViewWidth));
    const int width = qBound(200, wanted, qMax(200, files / 2)); // the files keep half
    m_split->setSizes({sizes.value(0), qMax(1, files - width), width});
    showInQuickView();
}

void PaneroFileChooser::showInQuickView()
{
    if (m_finished || !m_pane || !m_pane->isVisibleTo(m_split))
        return;
    m_follow->stop();
    PaneroChooserPreview::File file;
    const QModelIndex current = m_view->currentIndex();
    if (const PaneroFolderList::Entry *entry = m_files->entry(current)) {
        file.path = m_files->path(current);
        file.dir = entry->dir;
        file.size = entry->size;
        file.modified = entry->modified;
        file.icon = entry->dir ? QStringLiteral("inode-directory")
                               : QMimeDatabase().mimeTypeForFile(entry->name, QMimeDatabase::MatchExtension).iconName();
    }
    PaneroChooserPreview::instance()->show(m_pane, file);
}

bool PaneroFileChooser::pressMnemonic(int key)
{
    if (!m_bottom)
        return false;
    const QKeySequence wanted(int(Qt::ALT) + key);
    for (QAbstractButton *button : m_bottom->findChildren<QAbstractButton *>()) {
        if (button->isVisible() && QKeySequence::mnemonic(button->text()) == wanted) {
            button->click(); // (nothing when it is greyed)
            return true;
        }
    }
    for (QLabel *label : m_bottom->findChildren<QLabel *>()) {
        if (label->isVisible() && label->buddy() && QKeySequence::mnemonic(label->text()) == wanted) {
            label->buddy()->setFocus(Qt::ShortcutFocusReason);
            return true;
        }
    }
    return false;
}

// ================================================================ choosing

QStringList PaneroFileChooser::selectedNames(bool files) const
{
    QStringList names;
    for (const QModelIndex &index : m_list->selectionModel()->selectedRows(0)) {
        const PaneroFolderList::Entry *entry = m_files->entry(index);
        if (entry && entry->dir != files)
            names << entry->name;
    }
    return names;
}

QStringList PaneroFileChooser::currentPatterns() const
{
    if (m_request.filters.isEmpty())
        return m_request.nameFilters;
    const int index = m_filterBox ? m_filterBox->currentIndex() : qBound(0, m_request.filter, m_request.filters.size() - 1);
    return m_request.filters.value(index).patterns;
}

void PaneroFileChooser::applyFilter()
{
    m_files->setPatterns(currentPatterns());
}

bool PaneroFileChooser::confirmReplace(const QString &path)
{
    const QFileInfo info(path);
    trace(QStringLiteral("replace asked %1").arg(info.fileName()));
    PaneroPopup replace(m_window, PaneroPopup::Warning, i18n("Replace “%1”?", info.fileName()),
                        i18n("A file of this name is already in “%1”. Saving replaces it.", info.dir().dirName()));
    replace.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    replace.addButton(i18n("Replace"), QIcon(), 1, PaneroPopup::Primary);
    replace.setDefaultResult(2);
    const bool yes = replace.run() == 1;
    trace(QStringLiteral("replace %1").arg(yes ? QStringLiteral("yes") : QStringLiteral("no")));
    return yes;
}

void PaneroFileChooser::setNote(const QString &text)
{
    if (!m_note || m_note->text() == text)
        return;
    PaneroPopupParts::setProblem(m_note, text);
    if (!text.isEmpty())
        trace(QStringLiteral("note %1").arg(text));
}

void PaneroFileChooser::updateState()
{
    if (m_finished)
        return;
    const QStringList files = selectedNames(true);
    m_newFolder->setEnabled(m_files->isWritable());
    const QString mayNot = i18n("You may not save files in “%1”.", folderName(m_folder));
    // files QDir has no name for are named, at least
    const int unreadable = m_files->unreadableNames();
    const QString missing = unreadable && m_files->rowCount() > 0
        ? i18np("One file is not shown: its name is written in an old way (not UTF-8).", "%1 files are not shown: their names are written in an old way (not UTF-8).", unreadable)
        : QString();
    if (m_request.kind == Kind::Folder) {
        const bool readOnly = m_request.writes && selectedNames(false).isEmpty() && !m_files->isWritable() && !m_files->hasFailed();
        m_accept->setEnabled(m_opening.isEmpty() && !m_files->hasFailed() && !readOnly);
        setNote(readOnly ? mayNot : QString());
        return;
    }
    if (m_request.kind == Kind::Save) {
        const QString typedName = m_name->text().trimmed();
        // a path typed as the name goes to another folder
        const bool here = !QDir::fromNativeSeparators(typedName).contains(QLatin1Char('/')) && PaneroPaths::typed(typedName).isEmpty();
        const bool readOnly = here && !m_files->isWritable();
        m_accept->setEnabled(m_opening.isEmpty() && !typedName.isEmpty() && !readOnly);
        setNote(readOnly ? mayNot : missing);
        // a file chosen in the list gives its name
        if (files.size() == 1 && m_view->hasFocus() && m_name->text() != files.first())
            setName(files.first());
        return;
    }
    setNote(missing);
    // a selected folder: Open goes into it
    m_accept->setEnabled(m_opening.isEmpty() && (!files.isEmpty() || selectedNames(false).size() == 1));
}

void PaneroFileChooser::activated()
{
    const PaneroFolderList::Entry *entry = m_files->entry(m_list->currentIndex());
    if (!entry)
        return;
    if (entry->dir) {
        go(QDir(m_folder).filePath(entry->name));
        return;
    }
    if (m_request.kind == Kind::Save)
        setName(entry->name);
    accept();
}

void PaneroFileChooser::accept()
{
    if (!m_accept->isEnabled())
        return;
    const QDir folder(m_folder);
    const QStringList folders = selectedNames(false);
    if (m_request.kind == Kind::Folder) {
        // the selected folders, else the folder shown
        QStringList chosen;
        for (const QString &name : folders)
            chosen << folder.filePath(name);
        if (!m_request.writes || chosen.size() != 1) {
            finish(chosen.isEmpty() ? QStringList{m_folder} : chosen);
            return;
        }
        const int question = ++m_question;
        PaneroFolderList::ask(chosen.first(), this, [this, question](const PaneroFolderList::Facts &facts) {
            if (m_finished || question != m_question)
                return;
            if (facts.dir && facts.writable)
                finish({facts.path});
            else
                setNote(i18n("You may not save files in “%1”.", folderName(facts.path)));
        });
        return;
    }
    if (m_request.kind == Kind::Save) {
        acceptName(m_nameTyped ? typedPath(m_name->text()) : m_name->text());
        return;
    }
    QStringList paths;
    for (const QString &name : selectedNames(true))
        paths << folder.filePath(name);
    if (!paths.isEmpty())
        finish(paths);
    else if (folders.size() == 1)
        go(folder.filePath(folders.first()));
}

void PaneroFileChooser::setName(const QString &name)
{
    m_nameTyped = false;
    m_name->setText(name);
}

void PaneroFileChooser::acceptName(const QString &name)
{
    if (name.isEmpty())
        return;
    const int question = ++m_question;
    PaneroFolderList::ask(QDir(m_folder).absoluteFilePath(name), this, [this, question](const PaneroFolderList::Facts &facts) {
        if (m_finished || question != m_question)
            return;
        if (facts.dir) {
            // a folder's name: go into it, the name stays to be typed
            go(facts.path);
            m_name->clear();
            return;
        }
        if (!facts.parentExists) {
            trace(QStringLiteral("no folder %1").arg(QFileInfo(facts.path).path()));
            setNote(i18n("There is no folder “%1”.", QFileInfo(facts.path).path()));
            m_name->selectAll();
            return;
        }
        if (!facts.writable) {
            setNote(i18n("You may not save files in “%1”.", folderName(QFileInfo(facts.path).path())));
            m_name->selectAll();
            return;
        }
        if (facts.exists && !confirmReplace(facts.path)) {
            m_name->setFocus();
            return;
        }
        finish({facts.path});
    });
}

void PaneroFileChooser::finish(const QStringList &paths)
{
    if (m_finished)
        return;
    cancelOpening();
    m_finished = true;
    qApp->removeEventFilter(this);
    if (m_window && m_window->centralWidget())
        m_window->centralWidget()->removeEventFilter(this);
    if (m_follow)
        m_follow->stop();
    KConfigGroup look(KSharedConfig::openConfig(), Group);
    look.writeEntry("Sidebar Width", m_split->sizes().value(0));
    look.writeEntry("Thumbnails", m_view == m_tiles);
    look.writeEntry("Thumbnail Size", m_tiles->thumbnailSize());
    if (m_quickView) {
        look.writeEntry("Quick View", m_quickView->isChecked());
        if (m_pane && m_pane->isVisible()) {
            look.writeEntry("Quick View Width", m_pane->width());
            PaneroChooserPreview::instance()->show(m_pane, {}); // it stops reading and playing
        }
    }
    if (!m_places->sectionSizes().isEmpty())
        look.writeEntry("Sidebar Sections", m_places->sectionSizes());
    if (!paths.isEmpty() && !m_request.settingsGroup.isEmpty()) {
        const QString folder = m_request.kind == Kind::Folder && paths.size() == 1 ? paths.first() : QFileInfo(paths.first()).absolutePath();
        // (the folder used last, also for a file that is still to be saved)
        KConfigGroup settings(KSharedConfig::openConfig(), m_request.settingsGroup);
        QStringList recent = settings.readEntry("Chooser Folders", QStringList());
        recent.removeAll(folder);
        recent.prepend(folder);
        while (recent.size() > RecentFolders)
            recent.removeLast();
        settings.writeEntry("Chooser Folders", recent);
    }
    look.sync();
    Result result;
    result.paths = paths;
    if (!m_request.filters.isEmpty())
        result.filter = m_filterBox ? m_filterBox->currentIndex() : qBound(0, m_request.filter, m_request.filters.size() - 1);
    for (auto it = m_choices.constBegin(); it != m_choices.constEnd(); ++it) {
        if (const auto *box = qobject_cast<QCheckBox *>(it.value()))
            result.choices.insert(it.key(), box->isChecked() ? QStringLiteral("true") : QStringLiteral("false"));
        else if (const auto *list = qobject_cast<QComboBox *>(it.value()))
            result.choices.insert(it.key(), list->currentData().toString());
    }
    trace(paths.isEmpty() ? QStringLiteral("canceled") : QStringLiteral("chosen %1: %2").arg(paths.size()).arg(paths.join(QLatin1Char('|'))));
    hide();
    if (m_window) {
        m_window->setProperty(OpenProperty, false);
        if (m_bar)
            m_window->removeToolBar(m_bar);
        QStringList names;
        for (QWidget *bar : qAsConst(m_hiddenBars)) {
            bar->show();
            names << bar->objectName();
        }
        trace(QStringLiteral("restored %1").arg(names.join(QLatin1Char(','))));
    }
    if (m_bar)
        m_bar->deleteLater();
    deleteLater();
    // after the bars are back, so what follows (a pop-up, a mode) finds the window as it was
    const auto done = m_done;
    QTimer::singleShot(0, qApp, [done, result]() {
        done(result);
    });
}

// ================================================================ keys

bool PaneroFileChooser::eventFilter(QObject *watched, QEvent *event)
{
    const bool resized = event->type() == QEvent::Resize || event->type() == QEvent::Move;
    if (resized && m_window && watched == m_window->centralWidget()) {
        setGeometry(m_window->centralWidget()->geometry());
        return false;
    }
    if (resized && watched == m_view->viewport()) {
        placeMessage();
        return false;
    }
    if (event->type() == QEvent::Wheel && watched == m_view->viewport() && static_cast<QWheelEvent *>(event)->modifiers() == Qt::ControlModifier) {
        zoom(static_cast<QWheelEvent *>(event)->angleDelta().y() > 0 ? 1 : -1);
        return true;
    }
    const bool key = event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress;
    auto *widget = qobject_cast<QWidget *>(watched);
    if (!key || !widget || (widget != this && !isAncestorOf(widget)))
        return false;
    auto *press = static_cast<QKeyEvent *>(event);
    // The tool's own shortcuts (Ctrl+P, Delete …) wait while the chooser is open.
    if (event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return false;
    }
    const Qt::KeyboardModifiers modifiers = press->modifiers() & ~Qt::KeypadModifier;
    const bool enter = press->key() == Qt::Key_Return || press->key() == Qt::Key_Enter;
    const bool inPath = m_path->isUrlEditable() && (widget == m_path->editor() || m_path->editor()->isAncestorOf(widget));
    const bool inList = widget == m_view;
    const bool inText = inPath || qobject_cast<QLineEdit *>(widget);
    const bool inPane = m_pane && (widget == m_pane || m_pane->isAncestorOf(widget));
    if (inPane) {
        // Quick View has its own keys (scrolling, Find, playing); Tab goes on, Esc goes back
        const bool tab = press->key() == Qt::Key_Tab || press->key() == Qt::Key_Backtab;
        const bool escape = press->key() == Qt::Key_Escape && !PaneroChooserPreview::instance()->wantsEscape(m_pane);
        if (tab || escape) {
            m_view->setFocus(Qt::OtherFocusReason);
            if (press->key() == Qt::Key_Tab)
                focusNextPrevChild(true);
            return true;
        }
        if (!(modifiers & (Qt::ControlModifier | Qt::AltModifier)) || (modifiers == Qt::ControlModifier && press->key() == Qt::Key_F))
            return false;
    } else if (inList && m_pane && m_pane->isVisible()) {
        if (press->key() == Qt::Key_Tab && modifiers == Qt::NoModifier) { // as from a panel into Quick View
            showInQuickView();
            PaneroChooserPreview::instance()->focusContent(m_pane);
            return true;
        }
        if (press->key() == Qt::Key_Space && modifiers == Qt::NoModifier) {
            showInQuickView();
            if (PaneroChooserPreview::instance()->isWaiting(m_pane)) {
                PaneroChooserPreview::instance()->load(m_pane);
                return true;
            }
        }
    }
    if (press->key() == Qt::Key_Escape) {
        if (inPath) {
            clearPathNote();
            m_path->setUrlEditable(false);
            m_path->setLocationUrl(QUrl::fromLocalFile(m_folder));
            m_view->setFocus();
        } else if (!m_opening.isEmpty()) {
            cancelOpening();
        } else {
            finish({});
        }
        return true;
    }
    if (inPath && enter) {
        typed(m_path->editor()->currentText());
        return true;
    }
    auto *button = qobject_cast<QAbstractButton *>(widget);
    if (enter && button && !(modifiers & Qt::ControlModifier)) {
        button->click(); // as in every dialog
        return true;
    }
    // Ctrl+Enter accepts from anywhere; Enter in a list without a current item takes the folder shown
    if (enter && ((modifiers & Qt::ControlModifier) || (inList && !m_view->currentIndex().isValid()))) {
        accept();
        return true;
    }
    if (modifiers == Qt::ControlModifier && press->key() == Qt::Key_L) {
        editPath();
        return true;
    }
    if (modifiers == Qt::ControlModifier && press->key() == Qt::Key_H) {
        m_hidden->toggle();
        return true;
    }
    if (modifiers == Qt::ControlModifier && press->key() == Qt::Key_Q) {
        if (m_quickView)
            m_quickView->click();
        return true;
    }
    if (modifiers == (Qt::AltModifier | Qt::ShiftModifier) && (press->key() == Qt::Key_D || press->key() == Qt::Key_T)) {
        setThumbnails(press->key() == Qt::Key_T);
        return true;
    }
    if (press->key() == Qt::Key_F7 || (modifiers == (Qt::ControlModifier | Qt::ShiftModifier) && press->key() == Qt::Key_N)) {
        if (m_newFolder->isEnabled())
            newFolder();
        return true;
    }
    if (press->key() == Qt::Key_F5 || (modifiers == Qt::ControlModifier && press->key() == Qt::Key_R)) {
        m_files->reload();
        return true;
    }
    if (modifiers == Qt::AltModifier && !inPath) {
        if (press->key() == Qt::Key_Left || press->key() == Qt::Key_Right) {
            step(press->key() == Qt::Key_Left ? -1 : 1);
            return true;
        }
        if (press->key() == Qt::Key_Up) {
            up();
            return true;
        }
    }
    if (modifiers == Qt::AltModifier && pressMnemonic(press->key()))
        return true;
    if (!inText && !inPane && press->key() == Qt::Key_Backspace) {
        up();
        return true;
    }
    // a path typed or pasted while the files have the keyboard goes to the path bar
    if (!inText && !inPane && (press->text() == QLatin1String("/") || press->text() == QLatin1String("~"))) {
        editPath(press->text());
        return true;
    }
    if (!inText && !inPane && press->matches(QKeySequence::Paste)) {
        const QString text = QApplication::clipboard()->text().trimmed();
        if (looksLikePath(text))
            editPath(text);
        return true;
    }
    return false;
}
