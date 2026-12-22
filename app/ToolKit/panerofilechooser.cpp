/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofilechooser.h"
#include "paneropinnedfolders.h"
#include "paneroslowpaths.h"

#include "paneromodebar.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include "../Dialogs/paneropopup.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QMap>
#include <QEvent>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace
{
constexpr int RecentFolders = 5;
const char OpenProperty[] = "paneroFileChooserOpen";

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QString centreOf(const QWidget *widget)
{
    const QPoint centre = widget->mapToGlobal(widget->rect().center());
    return QStringLiteral("%1,%2").arg(centre.x()).arg(centre.y());
}

QString expandHome(const QString &text)
{
    if (text == QLatin1String("~"))
        return QDir::homePath();
    if (text.startsWith(QLatin1String("~/")))
        return QDir::homePath() + text.mid(1);
    return text;
}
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

PaneroFileChooser::PaneroFileChooser(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done)
    : QWidget(window) // over the central widget, not in it: a stack's page switch would cover it
    , m_window(window)
    , m_request(request)
    , m_done(done)
{
    setObjectName(QStringLiteral("paneroFileChooser"));
    setAutoFillBackground(true);
    window->setProperty(OpenProperty, true);

    // The mode bar replaces the tool's bars while the chooser is open.
    for (QToolBar *bar : window->findChildren<QToolBar *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (bar->isVisible()) {
            m_hiddenBars.append(bar);
            bar->hide();
        }
    }
    m_bar = new PaneroModeBar(request.title, QStringLiteral("fileChooserBar"), window);
    auto *cancel = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    cancel->setToolTip(i18n("Choose nothing (Esc)"));
    m_bar->addStretch();
    m_bar->addTitle()->setText(request.title);
    m_bar->addStretch();
    // Cancel beside the main button, as in every mode (D-066)
    m_bar->addButton(cancel, Qt::ToolButtonTextBesideIcon);
    m_accept = new QAction(request.action.isEmpty() ? i18n("Open") : request.action, this);
    m_bar->addPrimary(m_accept);
    m_bar->show();
    connect(cancel, &QAction::triggered, this, [this]() {
        finish({});
    });
    connect(m_accept, &QAction::triggered, this, &PaneroFileChooser::accept);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    m_places = new QListWidget(this);
    m_places->setObjectName(QStringLiteral("fileChooserPlaces"));
    m_places->setAccessibleName(i18n("Places"));
    m_places->setFrameShape(QFrame::NoFrame);
    m_places->setFixedWidth(210);
    m_places->setIconSize(QSize(20, 20));
    m_places->setSpacing(1);
    m_places->setBackgroundRole(QPalette::Window);
    paneroThinScrollBars(m_places);
    row->addWidget(m_places);

    auto *right = new QVBoxLayout;
    right->setContentsMargins(10, 8, 10, 8);
    right->setSpacing(6);
    auto *pathRow = new QHBoxLayout;
    pathRow->setSpacing(6);
    m_up = new QToolButton(this);
    m_up->setIcon(PaneroToolIcons::icon(QStringLiteral("go-up")));
    m_up->setAutoRaise(true);
    m_up->setToolTip(i18n("The folder above (Backspace)"));
    m_folderLabel = new QLabel(this);
    m_folderLabel->setObjectName(QStringLiteral("fileChooserFolder"));
    QFont bold = m_folderLabel->font();
    bold.setBold(true);
    m_folderLabel->setFont(bold);
    m_location = new QLineEdit(this);
    m_location->setObjectName(QStringLiteral("fileChooserLocation"));
    m_location->setPlaceholderText(i18n("Type a path (Ctrl+L)"));
    m_location->setClearButtonEnabled(true);
    m_location->setFixedWidth(280);
    m_location->setAccessibleName(i18n("Location"));
    pathRow->addWidget(m_up);
    pathRow->addWidget(m_folderLabel, 1);
    pathRow->addWidget(m_location);
    right->addLayout(pathRow);

    m_model = new QFileSystemModel(this);
    m_model->setReadOnly(true);
    if (request.kind == Kind::Folder) {
        m_model->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
    } else {
        m_model->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
        m_model->setNameFilterDisables(false); // other files are not shown at all
    }
    m_list = new QTreeView(this);
    m_list->setObjectName(QStringLiteral("fileChooserList"));
    m_list->setAccessibleName(i18n("Files"));
    m_list->setModel(m_model);
    m_list->setRootIsDecorated(false);
    m_list->setItemsExpandable(false);
    m_list->setUniformRowHeights(true);
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(0, Qt::AscendingOrder);
    m_list->setSelectionMode(request.multiple ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setColumnHidden(2, true); // the type: the files are all of one kind
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    paneroThinScrollBars(m_list);
    right->addWidget(m_list, 1);
    row->addLayout(right, 1);

    // Save: the name; a choice of filters beside it (or alone, right, when opening)
    if (request.kind == Kind::Save || request.filters.size() > 1) {
        auto *bottom = new QHBoxLayout;
        bottom->setSpacing(8);
        if (request.kind == Kind::Save) {
            auto *label = new QLabel(i18n("Name:"), this);
            m_name = new QLineEdit(this);
            m_name->setObjectName(QStringLiteral("fileChooserName"));
            m_name->setAccessibleName(i18n("Name"));
            m_name->setText(request.name);
            label->setBuddy(m_name);
            bottom->addWidget(label);
            bottom->addWidget(m_name, 1);
            connect(m_name, &QLineEdit::textChanged, this, &PaneroFileChooser::updateState);
            connect(m_name, &QLineEdit::returnPressed, this, &PaneroFileChooser::accept);
        } else {
            bottom->addStretch(1);
        }
        if (request.filters.size() > 1) {
            m_filterBox = new QComboBox(this);
            m_filterBox->setObjectName(QStringLiteral("fileChooserFilter"));
            m_filterBox->setAccessibleName(i18n("Kind of file"));
            for (const Filter &filter : request.filters)
                m_filterBox->addItem(filter.name);
            m_filterBox->setCurrentIndex(qBound(0, request.filter, request.filters.size() - 1));
            bottom->addWidget(m_filterBox);
            connect(m_filterBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
                trace(QStringLiteral("filter %1").arg(m_filterBox->currentText()));
                applyFilter();
            });
        }
        right->addLayout(bottom);
    }
    if (request.kind != Kind::Folder)
        applyFilter();

    if (tracing()) {
        // what the list shows, for the window tests (the model fills in batches after loading)
        connect(m_model, &QFileSystemModel::directoryLoaded, this, [this](const QString &path) {
            QTimer::singleShot(250, this, [this, path]() {
                if (m_finished || QDir::cleanPath(path) != m_folder)
                    return;
                const QModelIndex root = m_model->index(m_folder);
                QStringList names;
                for (int row = 0; row < m_model->rowCount(root); ++row)
                    names << m_model->fileName(m_model->index(row, 0, root));
                names.sort();
                trace(QStringLiteral("listed %1: %2").arg(names.size()).arg(names.join(QLatin1Char('|'))));
            });
        });
    }
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        go(item->data(Qt::UserRole).toString());
    });
    connect(m_up, &QToolButton::clicked, this, [this]() {
        QDir parent(m_folder);
        if (parent.cdUp())
            go(parent.absolutePath());
    });
    connect(m_list, &QTreeView::activated, this, &PaneroFileChooser::activated);
    connect(m_list->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PaneroFileChooser::updateState);
    connect(m_location, &QLineEdit::returnPressed, this, [this]() {
        const QString typed = expandHome(m_location->text().trimmed());
        const QFileInfo info(QDir(m_folder).absoluteFilePath(typed));
        if (info.isDir()) {
            m_location->clear();
            go(info.absoluteFilePath());
            m_list->setFocus();
        } else if (m_request.kind == Kind::Save && !typed.isEmpty() && QFileInfo(info.absolutePath()).isDir()) {
            // a name, or a path to a new file: saved there
            m_location->clear();
            go(info.absolutePath());
            m_name->setText(info.fileName());
            accept();
        } else if (info.isFile() && m_request.kind == Kind::Files && (currentPatterns().isEmpty() || QDir::match(currentPatterns(), info.fileName()))) {
            trace(QStringLiteral("typed %1").arg(info.fileName()));
            finish({info.absoluteFilePath()});
        } else {
            m_location->selectAll();
        }
    });

    // the start: the given folder, else the one used last, else Documents
    QString start = request.startFolder;
    const QStringList recent = KConfigGroup(KSharedConfig::openConfig(), request.settingsGroup).readEntry("Chooser Folders", QStringList());
    if (start.isEmpty() || !QFileInfo(start).isDir())
        start = recent.value(0);
    if (start.isEmpty() || !QFileInfo(start).isDir())
        start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!QFileInfo(start).isDir())
        start = QDir::homePath();
    fillPlaces();

    setGeometry(window->centralWidget()->geometry());
    window->centralWidget()->installEventFilter(this);
    qApp->installEventFilter(this);
    raise();
    show();
    go(start);
    if (m_name) {
        // the name is typed first; the extension stays (as other Save dialogs do)
        m_name->setFocus();
        const int dot = request.name.lastIndexOf(QLatin1Char('.'));
        m_name->setSelection(0, dot > 0 ? dot : request.name.size());
    } else {
        m_list->setFocus();
    }
    trace(QStringLiteral("open title=%1 folder=%2").arg(request.title, start));
    if (tracing()) {
        QTimer::singleShot(400, this, [this]() {
            if (!m_finished)
                trace(QStringLiteral("geometry list=%1 places=%2 location=%3").arg(centreOf(m_list->viewport()), centreOf(m_places), centreOf(m_location)));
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

void PaneroFileChooser::fillPlaces()
{
    const auto add = [this](const QString &icon, const QString &label, const QString &path) {
        // a cloud or network folder is not looked at (each look is a request, D-018)
        if (path.isEmpty() || (!PaneroSlowPaths::isSlowPath(path) && !QFileInfo(path).isDir()))
            return;
        for (int i = 0; i < m_places->count(); ++i) {
            if (m_places->item(i)->data(Qt::UserRole).toString() == path)
                return;
        }
        auto *item = new QListWidgetItem(PaneroToolIcons::icon(icon), label, m_places);
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
    };
    const auto location = [](QStandardPaths::StandardLocation where) {
        return QStandardPaths::writableLocation(where);
    };
    if (!m_request.startFolder.isEmpty())
        add(QStringLiteral("folder-open"), QFileInfo(m_request.startFolder).fileName(), m_request.startFolder);
    // the sidebar's pinned folders, the same places as in Panero's window (Q8 of the
    // owner's test of 0.11.0~dev.1); folders on this computer only
    const QMap<QString, QString> icons = {{QDir::homePath(), QStringLiteral("go-home")},
                                          {location(QStandardPaths::DocumentsLocation), QStringLiteral("folder-documents")},
                                          {location(QStandardPaths::DownloadLocation), QStringLiteral("folder-download")},
                                          {location(QStandardPaths::DesktopLocation), QStringLiteral("user-desktop")},
                                          {location(QStandardPaths::PicturesLocation), QStringLiteral("folder-pictures")},
                                          {location(QStandardPaths::MusicLocation), QStringLiteral("folder-music")},
                                          {location(QStandardPaths::MoviesLocation), QStringLiteral("folder-videos")}};
    for (const auto &pin : PaneroPinnedFolders::pinned()) {
        if (!pin.first.isLocalFile())
            continue;
        const QString path = QDir::cleanPath(pin.first.toLocalFile());
        const QString label = pin.second.isEmpty() ? QFileInfo(path).fileName() : pin.second;
        add(icons.value(path, QStringLiteral("folder")), label, path);
    }
    // the folders used last
    const QStringList recent = KConfigGroup(KSharedConfig::openConfig(), m_request.settingsGroup).readEntry("Chooser Folders", QStringList());
    for (const QString &folder : recent)
        add(QStringLiteral("folder-recent"), QFileInfo(folder).fileName(), folder);
    // drives (USB sticks, other disks)
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes()) {
        const QString root = volume.rootPath();
        if (!volume.isValid() || !volume.isReady())
            continue;
        if (!root.startsWith(QLatin1String("/media/")) && !root.startsWith(QLatin1String("/run/media/")) && !root.startsWith(QLatin1String("/mnt/")))
            continue;
        add(QStringLiteral("drive-removable-media"), volume.displayName(), root);
    }
    QStringList labels;
    for (int i = 0; i < m_places->count(); ++i)
        labels << m_places->item(i)->text();
    trace(QStringLiteral("places %1").arg(labels.join(QLatin1Char('|'))));
}

void PaneroFileChooser::go(const QString &folder)
{
    const QString clean = QDir::cleanPath(folder);
    if (!QFileInfo(clean).isDir())
        return;
    m_folder = clean;
    m_model->setRootPath(clean);
    m_list->setRootIndex(m_model->index(clean));
    m_list->clearSelection();
    m_folderLabel->setText(clean == QDir::homePath() ? i18n("Home") : QFileInfo(clean).fileName().isEmpty() ? clean : QFileInfo(clean).fileName());
    m_folderLabel->setToolTip(clean);
    m_up->setEnabled(clean != QDir::rootPath());
    for (int i = 0; i < m_places->count(); ++i) {
        QListWidgetItem *item = m_places->item(i);
        item->setSelected(item->data(Qt::UserRole).toString() == clean);
    }
    trace(QStringLiteral("folder %1").arg(clean));
    updateState();
}

QStringList PaneroFileChooser::selectedPaths() const
{
    QStringList paths;
    for (const QModelIndex &index : m_list->selectionModel()->selectedRows(0))
        paths.append(m_model->filePath(index));
    return paths;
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
    const QStringList patterns = currentPatterns();
    m_model->setNameFilters(patterns.isEmpty() ? QStringList{QStringLiteral("*")} : patterns);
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

void PaneroFileChooser::updateState()
{
    if (m_request.kind == Kind::Folder) {
        m_accept->setEnabled(true);
        return;
    }
    if (m_request.kind == Kind::Save) {
        m_accept->setEnabled(!m_name->text().trimmed().isEmpty());
        // a file chosen in the list gives its name
        const QStringList selected = selectedPaths();
        if (selected.size() == 1 && QFileInfo(selected.first()).isFile() && m_list->hasFocus())
            m_name->setText(QFileInfo(selected.first()).fileName());
        return;
    }
    bool file = false;
    for (const QString &path : selectedPaths())
        file = file || QFileInfo(path).isFile();
    m_accept->setEnabled(file);
}

void PaneroFileChooser::activated()
{
    const QModelIndex index = m_list->currentIndex();
    if (!index.isValid())
        return;
    const QString path = m_model->filePath(index);
    if (QFileInfo(path).isDir()) {
        go(path);
    } else if (m_request.kind == Kind::Save) {
        m_name->setText(QFileInfo(path).fileName());
        accept();
    } else {
        accept();
    }
}

void PaneroFileChooser::accept()
{
    if (m_request.kind == Kind::Folder) {
        // a selected folder, else the folder shown
        const QStringList selected = selectedPaths();
        finish({selected.size() == 1 && QFileInfo(selected.first()).isDir() ? selected.first() : m_folder});
        return;
    }
    if (m_request.kind == Kind::Save) {
        const QString name = expandHome(m_name->text().trimmed());
        if (name.isEmpty())
            return;
        const QFileInfo target(QDir(m_folder).absoluteFilePath(name));
        if (target.isDir()) {
            // a folder's name: go into it, the name stays to be typed
            go(target.absoluteFilePath());
            m_name->clear();
            return;
        }
        if (!QFileInfo(target.absolutePath()).isDir()) {
            trace(QStringLiteral("no folder %1").arg(target.absolutePath()));
            m_name->selectAll();
            return;
        }
        if (target.exists() && !confirmReplace(target.absoluteFilePath())) {
            m_name->setFocus();
            return;
        }
        finish({target.absoluteFilePath()});
        return;
    }
    QStringList files;
    for (const QString &path : selectedPaths()) {
        if (QFileInfo(path).isFile())
            files.append(path);
    }
    if (!files.isEmpty())
        finish(files);
}

void PaneroFileChooser::finish(const QStringList &paths)
{
    if (m_finished)
        return;
    m_finished = true;
    qApp->removeEventFilter(this);
    if (m_window && m_window->centralWidget())
        m_window->centralWidget()->removeEventFilter(this);
    if (!paths.isEmpty() && !m_request.settingsGroup.isEmpty()) {
        const QString folder = m_request.kind == Kind::Folder ? paths.first() : QFileInfo(paths.first()).absolutePath();
        // (the folder used last, also for a file that is still to be saved)
        KConfigGroup settings(KSharedConfig::openConfig(), m_request.settingsGroup);
        QStringList recent = settings.readEntry("Chooser Folders", QStringList());
        recent.removeAll(folder);
        recent.prepend(folder);
        while (recent.size() > RecentFolders)
            recent.removeLast();
        settings.writeEntry("Chooser Folders", recent);
        settings.sync();
    }
    Result result;
    result.paths = paths;
    if (!m_request.filters.isEmpty())
        result.filter = m_filterBox ? m_filterBox->currentIndex() : qBound(0, m_request.filter, m_request.filters.size() - 1);
    trace(paths.isEmpty() ? QStringLiteral("canceled") : QStringLiteral("chosen %1: %2").arg(paths.size()).arg(paths.join(QLatin1Char('|'))));
    hide();
    if (m_window) {
        m_window->setProperty(OpenProperty, false);
        m_window->removeToolBar(m_bar);
        QStringList names;
        for (QWidget *bar : qAsConst(m_hiddenBars)) {
            bar->show();
            names << bar->objectName();
        }
        trace(QStringLiteral("restored %1").arg(names.join(QLatin1Char(','))));
    }
    m_bar->deleteLater();
    deleteLater();
    // after the bars are back, so what follows (a pop-up, a mode) finds the window as it was
    const auto done = m_done;
    QTimer::singleShot(0, qApp, [done, result]() {
        done(result);
    });
}

bool PaneroFileChooser::eventFilter(QObject *watched, QEvent *event)
{
    if (m_window && watched == m_window->centralWidget() && (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
        setGeometry(m_window->centralWidget()->geometry());
        return false;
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
    if (press->key() == Qt::Key_Escape) {
        if (widget == m_location && !m_location->text().isEmpty()) {
            m_location->clear();
            m_list->setFocus();
        } else {
            finish({});
        }
        return true;
    }
    const bool enter = press->key() == Qt::Key_Return || press->key() == Qt::Key_Enter;
    // Ctrl+Enter accepts from anywhere; Enter in a list without a current item takes the folder shown
    if (enter && ((press->modifiers() & Qt::ControlModifier) || (widget == m_list && !m_list->currentIndex().isValid()))) {
        if (m_accept->isEnabled())
            accept();
        return true;
    }
    if (press->key() == Qt::Key_L && press->modifiers() == Qt::ControlModifier) {
        m_location->setFocus();
        m_location->selectAll();
        return true;
    }
    if (press->key() == Qt::Key_Backspace && widget == m_list) {
        m_up->click();
        return true;
    }
    return false;
}
