/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotextdocument.h"
#include "panerotextremote.h"

#include "../Dialogs/paneropopup.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/paneromarkdownview.h"
#include "../ToolKit/panerorecentfiles.h"
#include "../ToolKit/panerosavepopup.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolheader.h"
#include "../ToolKit/panerotoolicons.h"
#include "../ToolKit/panerotrashcopy.h"
#include "../ToolKit/panerounsaved.h"
#include "../Tools/panerotoolhost.h"

#include <KAcceleratorManager>
#include <KActionCollection>
#include <KConfigGroup>
#include <KDirWatch>
#include <KFormat>
#include <KLocalizedString>
#include <KSelectAction>
#include <KSharedConfig>
#include <KTextEditor/ConfigInterface>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/MovingInterface>
#include <KTextEditor/View>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeDatabase>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <limits>

namespace
{
constexpr int RecentLimit = 50;
/// A larger file is shown line by line, to read; the editor opens it only on request, read
/// only (TOOLS-SPEC §8.1, limits). From a cloud drive, a server or a phone it is asked for first.
constexpr qint64 LargeFile = 50 * 1024 * 1024;
/// Up to here a file's content is compared when only its date changed, and a file that was
/// not changed here is read again by itself when another program changes it.
constexpr qint64 ComparedFile = 8 * 1024 * 1024;
PaneroToolHost *s_host = nullptr;
std::function<void(const QString &)> s_opener;
/// The files whose version from before went to the Trash in this session: later saves add none.
QSet<QString> s_kept;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

KConfigGroup textSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("Text"));
}

KConfigGroup placeSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("Text Places"));
}

/// The remembered place's key: a file's path can hold characters KConfig keys cannot.
QString placeKey(const QString &path)
{
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
}

/// The name of the file at a path or an address.
QString fileName(const QString &location)
{
    return PaneroTextRemote::isRemote(location) ? QUrl(location).fileName() : QFileInfo(location).fileName();
}

/// An address without its password: what is kept in the settings and shown.
QString withoutPassword(const QString &location)
{
    return PaneroTextRemote::isRemote(location) ? QUrl(location).toString(QUrl::RemovePassword) : location;
}

QIcon icon(const char *name)
{
    return PaneroToolIcons::icon(QString::fromLatin1(name));
}

/// Panero's Undo: the version from before comes back from the Trash into the file's
/// place; the version it replaces goes to the Trash first, so nothing is lost.
void restore(const QUrl &trashed, const QString &path)
{
    QPointer<QWidget> window(QApplication::activeWindow());
    const auto done = [window, path](const QString &error) {
        if (!error.isEmpty()) {
            if (tracing())
                qInfo("ui: text undo failed %s", qPrintable(error));
            PaneroPopup popup(window, PaneroPopup::Error, i18n("The version from before could not be brought back"), error);
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
            return;
        }
        if (tracing())
            qInfo("ui: text undo restored %s", qPrintable(fileName(path)));
        // the windows that show it read it again
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (widget->metaObject()->indexOfMethod("reloadIfShowing(QString)") >= 0)
                QMetaObject::invokeMethod(widget, "reloadIfShowing", Q_ARG(QString, path));
        }
    };
    if (PaneroTextRemote::isRemote(path))
        PaneroTextRemote::restore(trashed, QUrl(path), done);
    else
        PaneroTrashCopy::restore(trashed, path, done);
}
}

/// What looking at a file found, before it goes into the editor.
struct PaneroTextDocument::Probe {
    bool exists = false;
    bool isDir = false;
    bool special = false; ///< a pipe or a device: reading it may wait for ever
    bool readable = false;
    bool binary = false;
    bool tooLarge = false; ///< on a cloud drive or the network: not fetched yet
    qint64 size = 0;
    PaneroSafeWriter::Original original;
    QByteArray hash; ///< of the content, up to ComparedFile
    PaneroTextWriter::LineEnds ends;
    QString compressed; ///< the type of a compressed text, which stays compressed
};

/// Reads the start of @p path (a NUL byte: not text, unless it says it is UTF-16) and, for
/// a text that goes into the editor, all of it: its line ends, and what it is compared
/// with later. @p whole: all of it up to that many bytes, so a file on a cloud drive is
/// fetched here, on a worker, and then read at once.
PaneroTextDocument::Probe PaneroTextDocument::probe(const QString &path, qint64 whole)
{
    Probe result;
    const QFileInfo info(path);
    result.exists = info.exists();
    result.isDir = info.isDir();
    result.special = result.exists && !result.isDir && !info.isFile();
    if (!result.exists || result.isDir || result.special)
        return result;
    result.size = info.size();
    result.original = PaneroSafeWriter::snapshot(path); // before reading: a later change is seen
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return result;
    result.readable = true;
    QByteArray bytes = file.read(64 * 1024);
    result.binary = bytes.contains('\0') && !PaneroTextWriter::isWide(bytes);
    if (whole > 0 && result.size > whole) {
        result.tooLarge = true;
        return result;
    }
    if (result.size > LargeFile || (result.binary && whole <= 0)) {
        char buffer[256 * 1024];
        while (whole > 0 && file.read(buffer, sizeof buffer) > 0) { }
        return result;
    }
    if (bytes.startsWith("\x1f\x8b") || bytes.startsWith("BZh") || bytes.startsWith("\xfd" "7zXZ") || bytes.startsWith("\x28\xb5\x2f\xfd"))
        result.compressed = QMimeDatabase().mimeTypeForFile(path).name();
    bytes += file.readAll();
    if (bytes.size() <= ComparedFile)
        result.hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
    if (!result.binary && result.compressed.isEmpty())
        result.ends = PaneroTextWriter::lineEnds(bytes);
    return result;
}

// ---- the editor's settings --------------------------------------------------

void PaneroTextDocument::prepareEditor()
{
    static bool prepared = false;
    if (prepared)
        return;
    prepared = true;
    // KTextEditor keeps its settings in the program's own file (panerorc) and copies Kate's
    // (katepartrc) there when it is first used; done here first, so the settings below
    // are not overwritten by that copy. Kate's own file is only read.
    KSharedConfig::Ptr config = KSharedConfig::openConfig();
    KConfigGroup editor(config, QStringLiteral("KTextEditor Editor"));
    if (!editor.exists()) {
        const KSharedConfig::Ptr kate = KSharedConfig::openConfig(QStringLiteral("katepartrc"));
        for (const QString &group : {QStringLiteral("Editor"), QStringLiteral("Document"), QStringLiteral("View"), QStringLiteral("Renderer")}) {
            const KConfigGroup from(kate, group);
            KConfigGroup to(config, QStringLiteral("KTextEditor ") + group);
            from.copyTo(&to);
        }
        editor.writeEntry("Panero Settings", 1); // the group exists: KTextEditor copies nothing more
    }
    // TOOLS-SPEC §8.1 X5: the recovery file (what was typed, in case Panero ends
    // unexpectedly) in Panero's data folder, readable by the user only; never beside
    // the file (no hidden files in the user's folders, nothing written to network or
    // cloud folders while typing). Off stays off.
    KConfigGroup document(config, QStringLiteral("KTextEditor Document"));
    if (document.readEntry("Swap File Mode", 1) != 0) {
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/text-recovery");
        QDir().mkpath(folder);
        QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        document.writeEntry("Swap File Mode", 2); // in the folder below
        document.writeEntry("Swap Directory", folder);
    }
    // Saving writes what was typed and nothing else (review 7-4): no line break added at the
    // end, no spaces taken from the lines. Who switches them on (Editor Settings) has them.
    for (const char *key : {"Newline at End of File", "Remove Spaces"}) {
        if (!document.hasKey(key))
            document.writeEntry(key, 0);
    }
    // Panero itself says when another program changed the file (checkOutside)
    document.writeEntry("Auto Reload If State Is In Version Control", false);
    config->sync();
}

// ---- building -----------------------------------------------------------------

PaneroTextDocument::PaneroTextDocument(QWidget *parent)
    : QMainWindow(parent)
{
    prepareEditor();
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("paneroTextDocument"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.norbcraft.panero.text")));
    setWindowTitle(i18n("Panero Text")); // until a file is open

    m_stack = new QStackedWidget(this);
    buildStartPage();

    m_editorPage = new QWidget(m_stack);
    auto *column = new QVBoxLayout(m_editorPage);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_bar = new PaneroPanelNotice(m_editorPage);
    m_bar->hide();
    column->addWidget(m_bar);
    m_split = new QSplitter(Qt::Horizontal, m_editorPage);
    m_split->setObjectName(QStringLiteral("textSplit"));
    m_split->setChildrenCollapsible(false);
    column->addWidget(m_split, 1);
    m_document = KTextEditor::Editor::instance()->createDocument(this);
    m_view = m_document->createView(m_split);
    m_view->setObjectName(QStringLiteral("textEditor"));
    m_view->setStatusBarEnabled(false); // Panero's status line
    m_preview = new PaneroMarkdownView(m_split);
    m_preview->setObjectName(QStringLiteral("textPreview"));
    m_preview->hide();
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 1);
    m_bytes = new PaneroBytesView(m_editorPage);
    m_bytes->hide();
    column->addWidget(m_bytes, 1);
    buildRawFind();
    column->addWidget(m_rawFind);
    connect(m_bytes, &PaneroBytesView::positionChanged, this, &PaneroTextDocument::updateStatus);
    m_stack->addWidget(m_editorPage);

    m_messagePage = new QWidget(m_stack);
    auto *messageColumn = new QVBoxLayout(m_messagePage);
    messageColumn->addStretch(1);
    m_message = new QLabel(m_messagePage);
    m_message->setObjectName(QStringLiteral("textMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setMargin(30);
    messageColumn->addWidget(m_message);
    m_messageButton = new QToolButton(m_messagePage);
    m_messageButton->setObjectName(QStringLiteral("textMessageButton"));
    messageColumn->addWidget(m_messageButton, 0, Qt::AlignHCenter);
    messageColumn->addStretch(2);
    connect(m_messageButton, &QToolButton::clicked, this, [this]() {
        if (m_messageAction)
            m_messageAction();
    });
    m_stack->addWidget(m_messagePage);
    setCentralWidget(m_stack);

    buildStatus();
    m_notice = new PaneroNotice(m_stack, this);
    KAcceleratorManager::setNoAccel(m_notice);
    buildHeader();

    // the editor's own keys that are Panero's here, or would open KDE's dialogs
    for (const char *name : {"file_save", "file_save_as", "file_save_copy_as", "file_export_html"}) {
        if (QAction *action = editorAction(name))
            action->setShortcut(QKeySequence());
    }
    // a right click: the editor's menu, with Kate's other features under More
    auto *context = new QMenu(m_view);
    connect(context, &QMenu::aboutToShow, this, [this, context]() {
        context->clear();
        m_view->defaultContextMenu(context);
    });
    m_view->setContextMenu(context);
    applyViewSettings();

    // the editor's own automatic saving, for who switched it on: not another program's change
    connect(m_document, &KTextEditor::Document::documentSavedOrUploaded, this, [this]() {
        if (m_saving || m_remote || m_raw || !m_inEditor)
            return;
        m_onDisk = PaneroSafeWriter::snapshot(m_path);
        m_onDiskHash.clear();
    });
    // read again by the editor (its own command, or its offer to raise a limit)
    connect(m_document, &KTextEditor::Document::reloaded, this, [this]() {
        if (m_readingAgain || m_remote || m_raw || !m_inEditor)
            return;
        look([this](const Probe &now) {
            if (!now.exists)
                return;
            m_editorProtects = m_editorProtects && !m_document->isReadWrite();
            takeOver(now);
            showLimits();
            updateActions();
            updateStatus();
        });
    });
    m_outsideTimer.setSingleShot(true);
    connect(&m_outsideTimer, &QTimer::timeout, this, &PaneroTextDocument::checkOutside);
    m_unsaved = new PaneroUnsaved(QStringLiteral("text"), this);
    connect(m_document, &KTextEditor::Document::modifiedChanged, this, [this]() {
        m_edited = m_edited || m_document->isModified();
        if (m_document->isModified()) {
            PaneroSafeWriter::Original file;
            file.path = m_location;
            m_unsaved->keep(file);
        } else {
            m_unsaved->clear();
        }
        updateTitle();
        updateActions();
        updateStatus();
    });
    connect(m_document, &KTextEditor::Document::readWriteChanged, this, [this]() {
        updateActions();
        updateStatus();
    });
    connect(m_document, &KTextEditor::Document::highlightingModeChanged, this, [this]() {
        updateStatus();
        updateActions();
        updatePreview();
    });
    connect(m_document, &KTextEditor::Document::textChanged, this, [this]() {
        if (m_preview->isVisible())
            m_previewTimer.start();
        updateStatus();
    });
    connect(m_document, &KTextEditor::Document::reloaded, this, [this]() {
        updateStatus();
        updatePreview();
    });
    connect(m_view, &KTextEditor::View::cursorPositionChanged, this, &PaneroTextDocument::updateStatus);
    connect(m_view, &KTextEditor::View::verticalScrollPositionChanged, this, &PaneroTextDocument::syncPreviewScroll);
    connect(m_preview, &PaneroMarkdownView::shown, this, [this]() {
        syncPreviewScroll();
        if (tracing())
            qInfo("ui: text preview shows %d lines", lineCount());
    });
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setInterval(300);
    connect(&m_previewTimer, &QTimer::timeout, this, &PaneroTextDocument::updatePreview);

    m_stack->setCurrentWidget(m_startPage);
    updateActions();
    updateStatus();
}

PaneroTextDocument::~PaneroTextDocument() = default;

int PaneroTextDocument::lineCount() const
{
    // a file ending in a line break has no line after it (the editor shows an empty one)
    const int lines = m_document->lines();
    return lines > 1 && m_document->line(lines - 1).isEmpty() ? lines - 1 : lines;
}

// ---- View settings, kept for every file -----------------------------------------------

namespace
{
struct ViewToggle {
    const char *action;
    const char *key;
    int fallback; ///< -1: the editor's own default
};
// the mini map is off until asked for: Panero Text is not an IDE (TOOLS-SPEC §8.1 X7)
const ViewToggle viewToggles[] = {
    {"view_dynamic_word_wrap", "Word Wrap", -1},       {"view_line_numbers", "Line Numbers", -1},
    {"view_non_printable_spaces", "Spaces and Tabs", -1}, {"view_folding_markers", "Code Folding", -1},
    {"view_scrollbar_minimap", "Mini Map", 0},
};
}

void PaneroTextDocument::applyViewSettings()
{
    const KConfigGroup settings = textSettings();
    for (const ViewToggle &toggle : viewToggles) {
        QAction *action = editorAction(toggle.action);
        if (!action || !action->isCheckable())
            continue;
        const int wanted = settings.hasKey(toggle.key) ? int(settings.readEntry(toggle.key, false)) : toggle.fallback;
        if (wanted >= 0 && action->isChecked() != bool(wanted))
            action->trigger();
    }
    auto *config = qobject_cast<KTextEditor::ConfigInterface *>(m_view);
    if (config && settings.hasKey("Text Size")) {
        QFont font = config->configValue(QStringLiteral("font")).value<QFont>();
        const qreal size = settings.readEntry("Text Size", font.pointSizeF());
        if (size > 0 && !qFuzzyCompare(font.pointSizeF(), size)) {
            font.setPointSizeF(size);
            config->setConfigValue(QStringLiteral("font"), font);
        }
    }
}

void PaneroTextDocument::rememberViewSetting(const char *name)
{
    KConfigGroup settings = textSettings();
    bool known = false;
    for (const ViewToggle &toggle : viewToggles) {
        if (qstrcmp(toggle.action, name) == 0) {
            const QAction *action = editorAction(name);
            settings.writeEntry(toggle.key, action && action->isChecked());
            known = true;
        }
    }
    if (!known && qstrcmp(name, "view_reset_font_sizes") == 0) {
        settings.deleteEntry("Text Size");
        known = true;
    } else if (!known && (qstrcmp(name, "view_inc_font_sizes") == 0 || qstrcmp(name, "view_dec_font_sizes") == 0)) {
        if (auto *config = qobject_cast<KTextEditor::ConfigInterface *>(m_view))
            settings.writeEntry("Text Size", config->configValue(QStringLiteral("font")).value<QFont>().pointSizeF());
        known = true;
    }
    if (!known)
        return;
    settings.sync();
    // the other files show it too, in every window
    const auto widgets = QApplication::allWidgets();
    for (QWidget *widget : widgets) {
        auto *other = qobject_cast<PaneroTextDocument *>(widget);
        if (other && other != this)
            other->applyViewSettings();
    }
    if (tracing())
        qInfo("ui: text view %s", name);
}

QAction *PaneroTextDocument::editorAction(const char *name) const
{
    return m_view ? m_view->actionCollection()->action(QString::fromLatin1(name)) : nullptr;
}

void PaneroTextDocument::buildHeader()
{
    using Group = PaneroToolHeader::Group;
    m_header = new PaneroToolHeader(i18n("Text"), QStringLiteral("Text Header"), this);
    m_header->setObjectName(QStringLiteral("textToolbar"));
    m_header->setDefaultOrder({QStringLiteral("open"), QStringLiteral("undo"), QStringLiteral("redo"), QStringLiteral("space"), QStringLiteral("find"),
                               QStringLiteral("preview"), QStringLiteral("view"), QStringLiteral("save"), QStringLiteral("save-copy"), QStringLiteral("print"),
                               QStringLiteral("info")});
    m_header->setOverflowOrder({QStringLiteral("info"), QStringLiteral("print"), QStringLiteral("save-copy"), QStringLiteral("preview"),
                                QStringLiteral("redo"), QStringLiteral("undo"), QStringLiteral("view"), QStringLiteral("find")});
    addToolBar(Qt::TopToolBarArea, m_header);

    // Open…: Panero's file chooser in this window (TOOLS-SPEC §1.5); also the start page's button
    m_open = m_header->addCommand(QStringLiteral("open"), Group::Navigate, icon("document-open"), i18n("Open…"));
    m_open->setIconText(i18n("Open"));
    m_open->setShortcut(QKeySequence::Open);
    m_open->setToolTip(i18n("Open a text file (Ctrl+O)"));
    connect(m_open, &QAction::triggered, this, &PaneroTextDocument::chooseFile);
    if (auto *openButton = m_startPage->findChild<PaneroHeaderButton *>(QStringLiteral("textOpenButton"))) {
        openButton->setDefaultAction(m_open);
        openButton->setText(i18n("Open…"));
    }

    // the editor's Undo and Redo (Ctrl+Z, Ctrl+Shift+Z in the text)
    m_undo = m_header->addCommand(QStringLiteral("undo"), Group::Act, icon("edit-undo"), i18n("Undo"));
    m_undo->setToolTip(i18n("Undo the last change (Ctrl+Z)"));
    connect(m_undo, &QAction::triggered, this, [this]() {
        if (QAction *undo = editorAction("edit_undo"))
            undo->trigger();
    });
    m_redo = m_header->addCommand(QStringLiteral("redo"), Group::Act, icon("edit-redo"), i18n("Redo"));
    m_redo->setToolTip(i18n("Redo what was undone (Ctrl+Shift+Z)"));
    connect(m_redo, &QAction::triggered, this, [this]() {
        if (QAction *redo = editorAction("edit_redo"))
            redo->trigger();
    });
    for (const char *name : {"edit_undo", "edit_redo"}) {
        if (QAction *source = editorAction(name))
            connect(source, &QAction::changed, this, &PaneroTextDocument::updateActions);
    }

    m_header->addSpaceCommand();

    // Find and Replace: the editor's search bar under the text, with Replace (Ctrl+F
    // finds, Ctrl+R replaces: the editor's own keys)
    m_find = m_header->addCommand(QStringLiteral("find"), Group::View, icon("edit-find"), i18n("Find and Replace"));
    m_find->setIconText(i18n("Find"));
    m_find->setToolTip(i18n("Find and replace in the text (Ctrl+F)"));
    connect(m_find, &QAction::triggered, this, [this]() {
        if (m_raw) {
            openRawFind();
            return;
        }
        const bool readOnly = !m_document->isReadWrite();
        if (QAction *find = editorAction(readOnly ? "edit_find" : "edit_replace"))
            find->trigger();
    });

    // Markdown: the formatted text beside the source (X2)
    m_previewAction = m_header->addCommand(QStringLiteral("preview"), Group::View, icon("view-split-left-right"), i18n("Preview"));
    m_previewAction->setCheckable(true);
    m_previewAction->setChecked(textSettings().readEntry("Show Preview", true));
    m_previewAction->setToolTip(i18n("Show the Markdown formatted beside its text"));
    connect(m_previewAction, &QAction::toggled, this, [this](bool on) {
        KConfigGroup settings = textSettings();
        settings.writeEntry("Show Preview", on);
        updatePreview();
    });

    // View ⌄: how the text is shown; Kate's other features under More (X7)
    auto *viewButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, m_header);
    viewButton->setObjectName(QStringLiteral("textViewButton"));
    viewButton->setIcon(paneroUniformIcon(icon("view-visible")));
    viewButton->setText(i18n("View"));
    viewButton->setAccessibleName(i18n("View"));
    viewButton->setPopupMode(QToolButton::InstantPopup);
    KAcceleratorManager::setNoAccel(viewButton);
    auto *viewMenu = new QMenu(viewButton);
    viewMenu->setObjectName(QStringLiteral("textViewMenu"));
    m_asBytes = new QAction(i18n("Show as Bytes"), this);
    m_asBytes->setCheckable(true);
    m_asBytes->setToolTip(i18n("The bytes the file is made of"));
    connect(m_asBytes, &QAction::triggered, this, &PaneroTextDocument::showAsBytes);
    connect(viewMenu, &QMenu::aboutToShow, this, [this, viewMenu]() {
        // the other entries are the editor's
        for (QAction *action : viewMenu->actions()) {
            if (action != m_asBytes && !action->isSeparator())
                action->setEnabled(!m_raw);
        }
        m_asBytes->setChecked(m_raw && m_bytes->mode() == PaneroBytesView::Mode::Bytes);
    });
    // Panero's names for the editor's own actions, which stay the ones that act; what
    // they show is kept for every file and window (applyViewSettings)
    const auto proxy = [this](QMenu *menu, const QString &text, const char *name) {
        QAction *source = editorAction(name);
        if (!source)
            return;
        if (source->menu()) {
            QAction *sub = menu->addMenu(source->menu());
            sub->setText(text);
            return;
        }
        auto *action = menu->addAction(text);
        action->setObjectName(QStringLiteral("text-") + QString::fromLatin1(name));
        action->setCheckable(source->isCheckable());
        action->setChecked(source->isChecked());
        action->setShortcut(source->shortcut());
        action->setShortcutContext(Qt::WidgetShortcut); // shown only: the editor's own key acts
        connect(action, &QAction::triggered, this, [this, name]() {
            QAction *editor = editorAction(name);
            if (!editor)
                return;
            editor->trigger();
            rememberViewSetting(name);
        });
        connect(source, &QAction::changed, action, [action, source]() {
            action->setChecked(source->isChecked());
            action->setEnabled(source->isEnabled());
        });
    };
    proxy(viewMenu, i18n("Word Wrap"), "view_dynamic_word_wrap");
    proxy(viewMenu, i18n("Line Numbers"), "view_line_numbers");
    proxy(viewMenu, i18n("Spaces and Tabs"), "view_non_printable_spaces");
    viewMenu->addSeparator();
    proxy(viewMenu, i18n("Larger Text"), "view_inc_font_sizes");
    proxy(viewMenu, i18n("Smaller Text"), "view_dec_font_sizes");
    proxy(viewMenu, i18n("Normal Size"), "view_reset_font_sizes");
    viewMenu->addSeparator();
    viewMenu->addAction(m_asBytes);
    viewMenu->addSeparator();
    QMenu *more = viewMenu->addMenu(i18n("More"));
    more->setObjectName(QStringLiteral("textMoreMenu"));
    proxy(more, i18n("Go to Line…"), "go_goto_line");
    proxy(more, i18n("Code Folding"), "view_folding_markers");
    proxy(more, i18n("Mini Map"), "view_scrollbar_minimap");
    proxy(more, i18n("Spelling While Typing"), "tools_toggle_automatic_spell_checking");
    proxy(more, i18n("Bookmarks"), "bookmarks");
    proxy(more, i18n("Typing Mode (Vi)"), "view_input_modes");
    proxy(more, i18n("Indentation"), "tools_indentation");
    proxy(more, i18n("Colours"), "view_schemas");
    more->addSeparator();
    proxy(more, i18n("Editor Settings…"), "set_confdlg");
    viewButton->setMenu(viewMenu);
    viewButton->follow(m_header);
    m_viewButton = viewButton;
    m_header->addWidgetCommand(QStringLiteral("view"), Group::View, icon("view-visible"), i18n("View"), viewButton);

    // Save: the accent command (Ctrl+S); on when something changed
    m_save = new QAction(paneroUniformIcon(icon("document-save")), i18n("Save"), this);
    m_save->setShortcut(QKeySequence::Save);
    m_save->setToolTip(i18n("Save the changes (Ctrl+S)"));
    connect(m_save, &QAction::triggered, this, &PaneroTextDocument::save);
    addAction(m_save);
    auto *saveButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_header);
    saveButton->setObjectName(QStringLiteral("textSaveButton"));
    saveButton->setDefaultAction(m_save);
    saveButton->follow(m_header);
    m_header->addWidgetCommand(QStringLiteral("save"), Group::Output, m_save->icon(), i18n("Save"), saveButton);
    m_header->keep(saveButton);
    if (tracing()) {
        QTimer::singleShot(1500, saveButton, [this, saveButton, viewButton]() {
            const auto centre = [](QWidget *widget) {
                if (!widget || !widget->isVisible())
                    return QStringLiteral("-");
                const QPoint point = widget->mapToGlobal(widget->rect().center());
                return QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
            };
            qInfo("ui: text header save=%s view=%s preview=%s find=%s", qPrintable(centre(saveButton)), qPrintable(centre(viewButton)),
                  qPrintable(centre(m_header->widgetFor(m_previewAction))), qPrintable(centre(m_header->widgetFor(m_find))));
        });
    }

    m_saveCopy = m_header->addCommand(QStringLiteral("save-copy"), Group::Output, icon("document-save-as"), i18n("Save a Copy…"));
    m_saveCopy->setIconText(i18n("Save a Copy"));
    m_saveCopy->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    m_saveCopy->setToolTip(i18n("Save the text under another name or in another folder (Ctrl+Shift+S); this file stays open"));
    connect(m_saveCopy, &QAction::triggered, this, &PaneroTextDocument::saveCopy);

    m_print = m_header->addCommand(QStringLiteral("print"), Group::Output, icon("document-print"), i18n("Print…"));
    m_print->setIconText(i18n("Print"));
    m_print->setToolTip(i18n("Print the text (Ctrl+P)"));
    connect(m_print, &QAction::triggered, this, [this]() {
        if (QAction *print = editorAction("file_print"))
            print->trigger();
    });

    m_info = m_header->addCommand(QStringLiteral("info"), Group::Details, icon("dialog-information"), i18n("Info"));
    m_info->setToolTip(i18n("About this file"));
    connect(m_info, &QAction::triggered, this, &PaneroTextDocument::showInfo);

    m_documentActions = {m_undo, m_redo, m_find, m_previewAction, m_save, m_saveCopy, m_print, m_info};
    m_header->restoreCommands();
}

void PaneroTextDocument::buildStartPage()
{
    m_startPage = new QWidget(m_stack);
    m_startPage->setObjectName(QStringLiteral("textStartPage"));
    auto *outer = new QVBoxLayout(m_startPage);
    outer->setContentsMargins(40, 40, 40, 40);
    outer->setSpacing(10);
    outer->addStretch(1);
    auto *title = new QLabel(i18n("Panero Text"), m_startPage);
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.6);
    big.setBold(true);
    title->setFont(big);
    title->setAlignment(Qt::AlignCenter);
    outer->addWidget(title);
    auto *openButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_startPage);
    openButton->setObjectName(QStringLiteral("textOpenButton"));
    openButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    outer->addSpacing(6);
    outer->addWidget(openButton, 0, Qt::AlignHCenter);
    outer->addSpacing(10);
    m_recentHint = new QLabel(m_startPage);
    m_recentHint->setAlignment(Qt::AlignCenter);
    m_recentHint->setWordWrap(true);
    m_recentHint->setForegroundRole(QPalette::PlaceholderText);
    outer->addWidget(m_recentHint);
    m_recent = new QListWidget(m_startPage);
    m_recent->setObjectName(QStringLiteral("textRecentFiles"));
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setMaximumWidth(560);
    m_recent->setIconSize(QSize(22, 22));
    outer->addWidget(m_recent, 0, Qt::AlignHCenter);
    auto *clear = new QPushButton(i18n("Clear the List"), m_startPage);
    clear->setObjectName(QStringLiteral("textClearRecent"));
    clear->setFlat(true);
    clear->setCursor(Qt::PointingHandCursor);
    clear->setToolTip(i18n("Forget the recent files and the places they were left at; the files stay"));
    m_clearRecent = clear;
    outer->addWidget(clear, 0, Qt::AlignHCenter);
    outer->addStretch(2);
    m_stack->addWidget(m_startPage);

    connect(clear, &QPushButton::clicked, this, [this]() {
        KConfigGroup settings = textSettings();
        settings.deleteEntry("Recent Files");
        settings.deleteEntry("Chooser Folders");
        placeSettings().deleteGroup();
        textSettings().sync();
        if (tracing())
            qInfo("ui: text recent cleared");
        fillRecent();
    });
    const auto openRecent = [this](QListWidgetItem *item) {
        const QString file = item->data(Qt::UserRole).toString();
        if (s_opener)
            s_opener(file);
        else
            openFile(file);
    };
    connect(m_recent, &QListWidget::itemActivated, this, openRecent);
    connect(m_recent, &QListWidget::itemClicked, this, openRecent);
    PaneroRecentFiles::fillWhenShown(m_startPage, [this]() { fillRecent(); });
    if (tracing()) {
        QTimer::singleShot(1500, openButton, [openButton]() {
            if (!openButton->isVisible())
                return;
            const QPoint open = openButton->mapToGlobal(openButton->rect().center());
            qInfo("ui: text start open=%d,%d", open.x(), open.y());
        });
    }
}

void PaneroTextDocument::buildStatus()
{
    m_status = new PaneroStatusLine(this);
    setStatusBar(m_status);
    // the encoding, the line endings and the file's type: menus (TOOLS-SPEC §8.1)
    const auto menuButton = [this](const QString &name, const QString &tip, const char *source) {
        auto *button = new QToolButton(m_status);
        button->setObjectName(name);
        button->setAutoRaise(true);
        button->setToolTip(tip);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setFocusPolicy(Qt::NoFocus);
        // "UTF-8 ⌄", as the zoom level in the other tools' status lines
        button->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0px; }"));
        KAcceleratorManager::setNoAccel(button);
        if (QAction *action = editorAction(source)) {
            if (action->menu())
                button->setMenu(action->menu());
            connect(action, &QAction::triggered, this, [this]() {
                QTimer::singleShot(0, this, &PaneroTextDocument::updateStatus);
            });
            if (auto *select = qobject_cast<KSelectAction *>(action))
                connect(select, &KSelectAction::textTriggered, this, [this]() {
                    QTimer::singleShot(0, this, &PaneroTextDocument::updateStatus);
                });
        }
        if (QMenu *menu = button->menu())
            connect(menu, &QMenu::triggered, this, [this]() {
                QTimer::singleShot(0, this, &PaneroTextDocument::updateStatus);
            });
        m_status->addPermanentWidget(button);
        return button;
    };
    m_encodingButton = menuButton(QStringLiteral("textEncoding"), i18n("The text's encoding: how its characters are stored"), "set_encoding");
    m_endingsButton = menuButton(QStringLiteral("textLineEndings"), i18n("How lines end: Linux and Mac (LF) or Windows (CRLF)"), "set_eol");
    m_typeButton = menuButton(QStringLiteral("textType"), i18n("The kind of text, for its colours"), "tools_highlighting");
}

void PaneroTextDocument::fillRecent()
{
    m_recent->clear();
    const QMimeDatabase mimes;
    for (const QString &file : recentFiles()) {
        if (m_recent->count() == 12)
            break;
        const QIcon itemIcon = QIcon::fromTheme(mimes.mimeTypeForFile(fileName(file), QMimeDatabase::MatchExtension).iconName(),
                                                QIcon::fromTheme(QStringLiteral("text-plain")));
        auto *item = new QListWidgetItem(itemIcon, fileName(file), m_recent);
        item->setToolTip(file);
        item->setData(Qt::UserRole, file);
    }
    showRecent();
    PaneroRecentFiles::dropGone(m_recent, [this]() { showRecent(); });
}

void PaneroTextDocument::showRecent()
{
    const int shown = m_recent->count();
    m_recent->setVisible(shown > 0);
    m_clearRecent->setVisible(shown > 0);
    m_recent->setFixedHeight(qMin(shown, 12) * (m_recent->sizeHintForRow(0) + 2) + 8);
    m_recentHint->setText(shown > 0 ? i18n("Recent files:") : i18n("Or select a text file in Panero and press F4."));
}

void PaneroTextDocument::chooseFile()
{
    if (PaneroFileChooser::isOpen(this))
        return;
    PaneroFileChooser::Request request;
    request.title = i18n("Open a Text File");
    request.action = i18n("Open");
    request.startFolder = m_path.isEmpty() || m_remote ? QString() : QFileInfo(m_path).absolutePath();
    request.settingsGroup = QStringLiteral("Text");
    QPointer<PaneroTextDocument> self(this);
    PaneroFileChooser::choose(this, request, [self](const QStringList &paths) {
        if (!self)
            return;
        if (!paths.isEmpty()) {
            // another file comes into a tab of its own (or the tab that already shows it)
            if (!self->isBlank() && s_opener)
                s_opener(paths.first());
            else
                self->openFile(paths.first());
        } else if (!self->isBlank()) {
            self->m_view->setFocus();
        }
    });
}

void PaneroTextDocument::showMessage(const QString &text, const QString &button, const std::function<void()> &action)
{
    m_message->setText(text);
    m_messageButton->setText(button);
    m_messageButton->setVisible(!button.isEmpty());
    m_messageAction = action;
    m_stack->setCurrentWidget(m_messagePage);
    updateActions();
    updateStatus();
}

// ---- opening ------------------------------------------------------------------

QStringList PaneroTextDocument::recentFiles()
{
    return textSettings().readEntry("Recent Files", QStringList());
}

bool PaneroTextDocument::isBlank() const
{
    return m_path.isEmpty() || m_stack->currentWidget() != m_editorPage;
}

QString PaneroTextDocument::resolvedPath(const QString &path)
{
    // a link opens the file it points to: that file is saved (the link stays), its
    // version from before goes to the Trash and Undo brings that file back
    if (PaneroTextRemote::isRemote(path))
        return path;
    const QFileInfo info(path);
    if (!PaneroSlowPaths::isSlowPath(path) && info.isSymLink()) { // nothing read on cloud drives here
        const QString target = info.canonicalFilePath();
        if (!target.isEmpty())
            return target;
    }
    return info.absoluteFilePath();
}

void PaneroTextDocument::openFile(const QString &given, int line, As as)
{
    const QString location = resolvedPath(given);
    if (!isBlank()) {
        // this tab's file first: its place, and its changes are not lost without asking
        if (m_document->isModified()) {
            if (s_opener) {
                s_opener(location);
                return;
            }
        }
        rememberPlace();
    }
    load(location, line, as);
}

void PaneroTextDocument::load(const QString &location, int line, As as, bool anySize)
{
    const quint64 generation = ++m_loadGeneration;
    m_inEditor = false;
    delete m_watch;
    m_watch = nullptr;
    m_location = location;
    setWindowFilePath(withoutPassword(location)); // the tab's tooltip
    setWindowTitle(fileName(location));
    if (!PaneroTextRemote::isRemote(location)) {
        delete m_remote;
        m_remote = nullptr;
        m_path = location;
        inspect(line, as, anySize);
        return;
    }
    // on a server or a phone: a working copy first
    const QUrl url(location);
    delete m_remote;
    m_remote = new PaneroTextRemote(url, this);
    m_path = m_remote->path();
    showMessage(i18n("Loading “%1”…", fileName(location)));
    m_remote->fetch(anySize ? -1 : LargeFile, [this, line, as, generation](PaneroTextRemote::Fetched fetched, const QString &error) {
        if (generation != m_loadGeneration)
            return;
        if (tracing())
            qInfo("ui: text fetched %s result=%d", qPrintable(fileName(m_location)), int(fetched));
        if (fetched == PaneroTextRemote::Fetched::Ok)
            inspect(line, as, true);
        else if (fetched == PaneroTextRemote::Fetched::Large)
            askToLoad(m_remote->size(), line, as);
        else if (fetched == PaneroTextRemote::Fetched::Cancelled)
            QTimer::singleShot(0, this, &QWidget::close);
        else
            showMessage(i18n("“%1” could not be opened.", fileName(m_location)) + QStringLiteral("\n") + error, i18n("Try Again"), [this, line, as]() {
                load(m_location, line, as);
            });
    });
}

void PaneroTextDocument::askToLoad(qint64 size, int line, As as)
{
    showMessage(i18n("“%1” is large (%2) and not on this computer.", fileName(m_location), KFormat().formatByteSize(double(size), 1)),
                i18n("Load It"), [this, line, as]() {
                    load(m_location, line, as, true);
                });
}

void PaneroTextDocument::inspect(int line, As as, bool anySize)
{
    const quint64 generation = m_loadGeneration;
    const QString path = m_path;
    QElapsedTimer timer;
    timer.start();
    const auto checked = [this, path, line, as, generation, timer](const Probe &found) {
        if (generation != m_loadGeneration)
            return;
        const QString name = fileName(m_location);
        if (!found.exists) {
            showMessage(i18n("“%1” is not there any more.", name));
            return;
        }
        if (found.isDir) {
            showMessage(i18n("“%1” is a folder.", name));
            return;
        }
        if (found.special) {
            if (tracing())
                qInfo("ui: text not a file %s", qPrintable(name));
            showMessage(i18n("“%1” is a pipe or a device, not a file that can be shown.", name));
            return;
        }
        if (!found.readable) {
            showMessage(i18n("You may not read “%1”.", name));
            return;
        }
        if (found.tooLarge) {
            askToLoad(found.size, line, as);
            return;
        }
        const bool large = found.size > LargeFile;
        if (as == As::Bytes || (as != As::Text && (found.binary || large))) {
            const bool bytes = as == As::Bytes || found.binary;
            if (tracing() && found.binary)
                qInfo("ui: text not text %s", qPrintable(name));
            showRaw(bytes ? PaneroBytesView::Mode::Bytes : PaneroBytesView::Mode::Lines, false);
            if (tracing())
                qInfo("ui: text raw %s mode=%s ms=%lld", qPrintable(name), bytes ? "bytes" : "lines", static_cast<long long>(timer.elapsed()));
            m_bar->clearActions();
            m_bar->setType(PaneroPanelNotice::Information);
            const QString size = KFormat().formatByteSize(double(found.size), 1);
            m_bar->setText(bytes ? (found.binary ? i18n("This file is not text: it is shown as bytes.") : i18n("The file's bytes."))
                                 : i18n("This file is large (%1): it is shown to read.", size));
            m_bar->addButton(!bytes ? i18n("Open in the Editor") : found.binary ? i18n("Open as Text Anyway") : i18n("Show as Text"), [this]() {
                load(m_location, 0, As::Text, true);
            });
            m_bar->show();
            return;
        }
        // the editor sets it to read only when it had to change the text to show it
        m_document->setReadWrite(true);
        if (!m_document->openUrl(QUrl::fromLocalFile(path))) {
            showMessage(i18n("“%1” could not be opened.", name));
            return;
        }
        m_editorProtects = !m_document->isReadWrite();
        takeOver(found);
        if (tracing())
            qInfo("ui: text opened %s lines=%d ms=%lld", qPrintable(name), lineCount(), static_cast<long long>(timer.elapsed()));
        loaded(line);
    };
    if (PaneroSlowPaths::isSlowPath(path)) {
        // a cloud or network file: fetched on a worker first ("Load" of Quick View, D-018)
        showMessage(i18n("Loading “%1”…", fileName(path)));
        const qint64 whole = anySize ? std::numeric_limits<qint64>::max() : LargeFile;
        auto *watcher = new QFutureWatcher<Probe>(this);
        connect(watcher, &QFutureWatcher<Probe>::finished, this, [watcher, checked]() {
            watcher->deleteLater();
            checked(watcher->result());
        });
        watcher->setFuture(QtConcurrent::run([path, whole]() {
            return probe(path, whole);
        }));
        return;
    }
    checked(probe(path, 0));
}

// ---- the file as bytes, a very large text as lines (D-069) ------------------------------

void PaneroTextDocument::showRaw(PaneroBytesView::Mode mode, bool keepText)
{
    if (!keepText)
        m_document->closeUrl();
    m_inEditor = keepText;
    m_raw = true;
    if (!m_bytes->openFile(m_path, mode)) {
        m_raw = false;
        showMessage(i18n("“%1” could not be opened.", fileName(m_location)));
        return;
    }
    m_split->hide();
    m_rawFind->hide();
    m_bytes->show();
    m_stack->setCurrentWidget(m_editorPage);
    if (!keepText)
        addRecent();
    updateTitle();
    updateActions();
    updatePreview();
    updateStatus();
    m_bytes->setFocus();
}

void PaneroTextDocument::hideRaw()
{
    m_raw = false;
    m_bytes->closeFile();
    m_bytes->hide();
    m_rawFind->hide();
    m_split->show();
}

void PaneroTextDocument::showAsBytes(bool on)
{
    if (isBlank())
        return;
    if (tracing())
        qInfo("ui: text show as bytes=%d %s", int(on), qPrintable(fileName(m_location)));
    if (on && m_raw) {
        m_bytes->setMode(PaneroBytesView::Mode::Bytes); // a large text
    } else if (on) {
        rememberPlace();
        showRaw(PaneroBytesView::Mode::Bytes, true);
        m_bar->hide();
        if (m_document->isModified())
            m_notice->showMessage(i18n("The bytes of the saved file, without the changes."));
    } else if (m_inEditor) {
        hideRaw();
        updateActions();
        updatePreview();
        updateStatus();
        m_view->setFocus();
    } else {
        load(m_location, 0, As::Text, true);
    }
}

void PaneroTextDocument::buildRawFind()
{
    m_rawFind = new QWidget(m_editorPage);
    m_rawFind->setObjectName(QStringLiteral("textRawFind"));
    auto *row = new QHBoxLayout(m_rawFind);
    row->setContentsMargins(8, 6, 8, 6);
    m_rawFindText = new QLineEdit(m_rawFind);
    m_rawFindText->setPlaceholderText(i18n("Find text, or bytes: 0x4D 5A"));
    m_rawFindText->setClearButtonEnabled(true);
    m_rawFindText->setMaximumWidth(360);
    row->addWidget(m_rawFindText, 1);
    const auto button = [this, row](const char *name, const QString &tip, const std::function<void()> &action) {
        auto *made = new QToolButton(m_rawFind);
        made->setIcon(icon(name));
        made->setToolTip(tip);
        made->setAccessibleName(tip);
        made->setAutoRaise(true);
        made->setFocusPolicy(Qt::NoFocus);
        connect(made, &QToolButton::clicked, this, action);
        row->addWidget(made);
        return made;
    };
    const auto search = [this](bool forward) {
        m_rawFindResult->setText(m_rawFindText->text().isEmpty() ? QString() : i18n("Searching…"));
        m_bytes->find(m_rawFindText->text(), forward);
    };
    button("go-up", i18n("Find the one before (Shift+Enter)"), [search]() {
        search(false);
    });
    button("go-down", i18n("Find the next (Enter)"), [search]() {
        search(true);
    });
    m_rawFindResult = new QLabel(m_rawFind);
    row->addWidget(m_rawFindResult);
    row->addStretch(1);
    button("window-close", i18n("Close (Esc)"), [this]() {
        m_rawFind->hide();
        m_bytes->setFocus();
    });
    connect(m_rawFindText, &QLineEdit::returnPressed, this, [search]() {
        search(!(QApplication::keyboardModifiers() & Qt::ShiftModifier));
    });
    const auto shortcut = [](const QKeySequence &key, QWidget *widget, const std::function<void()> &action) {
        auto *made = new QShortcut(key, widget);
        made->setContext(Qt::WidgetWithChildrenShortcut);
        connect(made, &QShortcut::activated, widget, action);
    };
    shortcut(QKeySequence(Qt::Key_Escape), m_rawFind, [this]() {
        m_rawFind->hide();
        m_bytes->setFocus();
    });
    shortcut(QKeySequence::Find, m_bytes, [this]() {
        openRawFind();
    });
    connect(m_bytes, &PaneroBytesView::found, this, [this](qint64 at) {
        m_rawFindResult->clear();
        if (tracing())
            qInfo("ui: text raw found at=%lld", static_cast<long long>(at));
    });
    connect(m_bytes, &PaneroBytesView::notFound, this, [this]() {
        m_rawFindResult->setText(i18n("Not found"));
        if (tracing())
            qInfo("ui: text raw not found");
    });
    connect(m_bytes, &PaneroBytesView::copyCut, this, [this](qint64 bytes) {
        m_notice->showMessage(i18n("Only the first %1 of the marked part were copied.", KFormat().formatByteSize(double(bytes), 0)));
        if (tracing())
            qInfo("ui: text raw copy cut at %lld", static_cast<long long>(bytes));
    });
    m_rawFind->hide();
}

void PaneroTextDocument::openRawFind()
{
    m_rawFind->show();
    m_rawFindText->setFocus();
    m_rawFindText->selectAll();
}

void PaneroTextDocument::loaded(int line)
{
    hideRaw();
    m_inEditor = true;
    m_stack->setCurrentWidget(m_editorPage);
    showLimits();

    // the place where the file was left (as the Player remembers the time)
    if (line > 0) {
        goToLine(line);
    } else {
        const QStringList place = placeSettings().readEntry(placeKey(withoutPassword(m_location)), QString()).split(QLatin1Char(','));
        if (place.size() == 2) {
            const int row = qBound(0, place.at(0).toInt() - 1, qMax(0, m_document->lines() - 1));
            const int column = qBound(0, place.at(1).toInt() - 1, m_document->lineLength(row));
            m_view->setCursorPosition(KTextEditor::Cursor(row, column));
        }
    }
    addRecent();
    updateTitle();
    updateActions();
    updatePreview();
    updateStatus();
    m_view->setFocus();
    if (tracing())
        qInfo("ui: text cursor %s line=%d", qPrintable(fileName(m_location)), m_view->cursorPosition().line() + 1);
}

void PaneroTextDocument::takeOver(const Probe &found)
{
    m_onDisk = found.original;
    m_onDiskHash = found.hash;
    m_lineEnds = found.ends;
    m_notText = found.binary;
    m_compressed = found.compressed;
    m_outside = Outside::Same;
    m_missing = false;
    m_asAdministrator = false;
    m_edited = false;
    watchFile();
}

void PaneroTextDocument::showLimits()
{
    const bool large = m_onDisk.size > LargeFile;
    const bool writable = m_outside == Outside::Missing || QFileInfo(m_path).isWritable();
    if (!m_asAdministrator)
        m_document->setReadWrite(writable && !large && !m_notText && !m_editorProtects);
    m_bar->clearActions();
    m_bar->hide();
    if (m_notText) {
        m_bar->setType(PaneroPanelNotice::Information);
        m_bar->setText(i18n("This file is not text: it opened read only, as saving it here would damage it."));
        m_bar->show();
    } else if (large) {
        m_bar->setType(PaneroPanelNotice::Information);
        m_bar->setText(i18n("This file is large (%1): it opened read only, as changing it here would be slow.",
                            KFormat().formatByteSize(double(m_onDisk.size), 1)));
        m_bar->show();
    } else if (m_editorProtects) {
        // the editor's own message says why, and offers to read the file without that limit
    } else if (!writable && !m_asAdministrator) {
        // X6: the administrator's files open read only; Save then asks for the password
        // through the system's prompt (KTextEditor's own helper, as in Kate)
        m_bar->setType(PaneroPanelNotice::Warning);
        m_bar->setText(i18n("You cannot change this file."));
#ifndef Q_OS_WIN
        m_bar->addButton(i18n("Edit as Administrator…"), [this]() {
            m_asAdministrator = true;
            m_document->setReadWrite(true);
            m_bar->hide();
            m_view->setFocus();
            m_notice->showMessage(i18n("Saving asks for the administrator's password."));
            if (tracing())
                qInfo("ui: text edit as administrator %s", qPrintable(fileName(m_location)));
        });
#endif
        m_bar->show();
    } else if (m_lineEnds.mixed()) {
        m_bar->setType(PaneroPanelNotice::Information);
        const int end = lineEnd();
        m_bar->setText(i18n("The lines of this file end in different ways. When you save it, they all end the same way: %1.",
                            end == 1 ? QStringLiteral("CRLF (Windows)") : end == 2 ? QStringLiteral("CR") : QStringLiteral("LF (Linux, Mac)")));
        m_bar->addButton(i18n("Close"), [this]() {
            m_bar->hide();
            m_view->setFocus();
        });
        m_bar->show();
        if (tracing())
            qInfo("ui: text mixed line ends %s", qPrintable(fileName(m_location)));
    }
    if (tracing() && !m_document->isReadWrite()) // the window may not be shown yet
        qInfo("ui: text read only %s large=%d", qPrintable(fileName(m_location)), int(large));
}

int PaneroTextDocument::lineEnd() const
{
    const auto *select = qobject_cast<const KSelectAction *>(editorAction("set_eol"));
    return select ? select->currentItem() : 0;
}

// ---- what other programs do to the file (review 3-3) -----------------------------------

void PaneroTextDocument::watchFile()
{
    delete m_watch;
    m_watch = nullptr;
    // a cloud or network file is looked at when the window comes to the front (event())
    if (m_remote || m_onDisk.path.isEmpty() || PaneroSlowPaths::isSlowPath(m_onDisk.path))
        return;
    m_watch = new KDirWatch(this);
    m_watch->addFile(m_onDisk.path);
    const auto soon = [this]() {
        if (!m_outsideTimer.isActive())
            m_outsideTimer.start(400);
    };
    connect(m_watch, &KDirWatch::dirty, this, soon);
    connect(m_watch, &KDirWatch::created, this, soon);
    connect(m_watch, &KDirWatch::deleted, this, soon);
}

bool PaneroTextDocument::event(QEvent *event)
{
    if ((event->type() == QEvent::WindowActivate || event->type() == QEvent::Show) && !m_outsideTimer.isActive())
        m_outsideTimer.start(200);
    return QMainWindow::event(event);
}

void PaneroTextDocument::look(const std::function<void(const Probe &)> &then)
{
    const QString path = m_path;
    if (!PaneroSlowPaths::isSlowPath(path)) {
        then(probe(path, 0));
        return;
    }
    const quint64 generation = m_loadGeneration;
    auto *watcher = new QFutureWatcher<Probe>(this);
    connect(watcher, &QFutureWatcher<Probe>::finished, this, [this, watcher, then, generation]() {
        watcher->deleteLater();
        if (generation == m_loadGeneration)
            then(watcher->result());
    });
    // only its size and date first: a file that did not change is not fetched again
    const PaneroSafeWriter::Original known = m_onDisk;
    const QByteArray hash = m_onDiskHash;
    watcher->setFuture(QtConcurrent::run([path, known, hash]() {
        if (!PaneroSafeWriter::changed(known)) {
            Probe same;
            same.exists = same.readable = true;
            same.size = known.size;
            same.original = known;
            same.hash = hash;
            return same;
        }
        return probe(path, LargeFile);
    }));
}

bool PaneroTextDocument::isAsBefore(const Probe &found) const
{
    const bool untouched = found.original.size == m_onDisk.size && found.original.modified == m_onDisk.modified;
    return found.exists && (untouched || (!found.hash.isEmpty() && found.hash == m_onDiskHash));
}

void PaneroTextDocument::checkOutside()
{
    if (m_checking || m_saving || m_remote || m_raw || !m_inEditor || isBlank() || m_onDisk.path.isEmpty())
        return;
    if (!PaneroSlowPaths::isSlowPath(m_path) && m_outside == Outside::Same && !PaneroSafeWriter::changed(m_onDisk))
        return;
    m_checking = true;
    look([this](const Probe &found) {
        m_checking = false;
        if (!m_saving && !m_raw && m_inEditor)
            outsideFound(found);
    });
}

void PaneroTextDocument::outsideFound(const Probe &found)
{
    if (isAsBefore(found)) {
        m_onDisk = found.original;
        m_missing = false;
        if (m_outside != Outside::Same) {
            m_outside = Outside::Same;
            showLimits();
        }
        return;
    }
    if (!found.exists) {
        // programs that save by renaming leave the name empty for a moment
        if (!m_missing) {
            m_missing = true;
            m_outsideTimer.start(1500);
            return;
        }
        if (m_outside == Outside::Missing)
            return;
        m_outside = Outside::Missing;
        m_document->setModified(true); // it is only in this window now
        m_bar->clearActions();
        m_bar->setType(PaneroPanelNotice::Warning);
        m_bar->setText(i18n("This file is gone: another program deleted or moved it. Save puts it back in its folder."));
        m_bar->show();
        if (tracing())
            qInfo("ui: text outside missing %s", qPrintable(fileName(m_location)));
        updateTitle();
        updateActions();
        updateStatus();
        return;
    }
    m_missing = false;
    // not touched here: the file as it is now, with the place kept
    if (!m_document->isModified() && !m_edited && found.size <= ComparedFile) {
        if (tracing())
            qInfo("ui: text outside read again %s", qPrintable(fileName(m_location)));
        readAgain(found);
        if (!m_saidReadAgain)
            m_notice->showMessage(i18n("Another program changed this file. This is the new version."));
        m_saidReadAgain = true;
        return;
    }
    if (m_outside == Outside::Changed)
        return;
    m_outside = Outside::Changed;
    m_bar->clearActions();
    m_bar->setType(PaneroPanelNotice::Warning);
    m_bar->setText(i18n("Another program changed this file. The text here is your version."));
    m_bar->addButton(i18n("Show the Other Version"), [this]() {
        if (m_document->isModified()) {
            PaneroPopup popup(this, PaneroPopup::Warning, i18n("Drop your changes to “%1”?", fileName(m_location)),
                              i18n("The other version is shown. What you typed and did not save is lost."));
            popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
            popup.addButton(i18n("Drop My Changes"), QIcon(), 1, PaneroPopup::Primary);
            QPointer<PaneroTextDocument> self(this);
            if (popup.run() != 1 || !self)
                return;
        }
        look([this](const Probe &now) {
            readAgain(now);
        });
    });
    m_bar->addButton(i18n("Keep My Version"), [this]() {
        look([this](const Probe &now) {
            if (!now.exists)
                return;
            keepMine(now);
            showLimits();
            m_notice->showMessage(i18n("Save puts your version in its place. The other one goes to the Trash."));
        });
    });
    m_bar->show();
    if (tracing())
        qInfo("ui: text outside changed %s", qPrintable(fileName(m_location)));
}

void PaneroTextDocument::keepMine(const Probe &other)
{
    m_onDisk = other.original;
    m_onDiskHash = other.hash;
    m_outside = Outside::Same;
    s_kept.remove(m_location); // saving puts that version into the Trash first
    m_document->setModified(true);
}

void PaneroTextDocument::readAgain(const Probe &found)
{
    const KTextEditor::Cursor cursor = m_view->cursorPosition();
    m_document->setModified(false); // decided: the text here goes
    if (!found.readable || found.binary || found.size > LargeFile) {
        load(m_location, cursor.line() + 1, As::Suitable);
        return;
    }
    m_document->setReadWrite(true);
    m_readingAgain = true;
    m_document->documentReload();
    m_readingAgain = false;
    m_editorProtects = !m_document->isReadWrite();
    takeOver(found);
    showLimits();
    m_view->setCursorPosition(KTextEditor::Cursor(qBound(0, cursor.line(), qMax(0, m_document->lines() - 1)), cursor.column()));
    updateTitle();
    updateActions();
    updatePreview();
    updateStatus();
}

void PaneroTextDocument::goToLine(int line)
{
    if (!m_document || line < 1)
        return;
    const int row = qBound(0, line - 1, qMax(0, m_document->lines() - 1));
    KTextEditor::Cursor top(row, 0);
    m_view->setCursorPosition(top);
    m_view->setScrollPosition(top); // the line at the top, where Quick View showed it
    if (tracing())
        qInfo("ui: text cursor %s line=%d", qPrintable(fileName(m_location)), row + 1);
}

void PaneroTextDocument::reloadIfShowing(const QString &location)
{
    if (location != m_location || isBlank())
        return;
    if (tracing())
        qInfo("ui: text reloaded %s", qPrintable(fileName(location)));
    if (m_remote || m_raw) {
        load(m_location, m_raw ? 0 : m_view->cursorPosition().line() + 1, As::Suitable);
        return;
    }
    look([this](const Probe &found) {
        readAgain(found);
    });
}

void PaneroTextDocument::addRecent()
{
    KConfigGroup settings = textSettings();
    QStringList recent = settings.readEntry("Recent Files", QStringList());
    const QString location = withoutPassword(m_location); // no passwords in the settings
    recent.removeAll(location);
    recent.prepend(location);
    while (recent.size() > RecentLimit)
        recent.removeLast();
    settings.writeEntry("Recent Files", recent);
    settings.sync();
}

void PaneroTextDocument::rememberPlace()
{
    if (isBlank() || !m_inEditor)
        return;
    const KTextEditor::Cursor cursor = m_view->cursorPosition();
    KConfigGroup places = placeSettings();
    places.writeEntry(placeKey(withoutPassword(m_location)), QStringLiteral("%1,%2").arg(cursor.line() + 1).arg(cursor.column() + 1));
    // the places of the recent files only (at most 50), so the settings do not grow
    QSet<QString> kept;
    const QStringList recent = recentFiles();
    for (const QString &file : recent)
        kept << placeKey(file);
    kept << placeKey(withoutPassword(m_location));
    const QStringList keys = places.keyList();
    for (const QString &key : keys) {
        if (!kept.contains(key))
            places.deleteEntry(key);
    }
    places.sync();
}

// ---- saving -----------------------------------------------------------------------

void PaneroTextDocument::save()
{
    if (isBlank() || !m_inEditor || !m_document->isModified() || !m_document->isReadWrite() || m_saving)
        return;
    m_saving = true;
    if (!m_remote) {
        updateStatus();
        look([this](const Probe &found) {
            if (isAsBefore(found) || !found.exists) {
                m_missing = !found.exists;
                if (m_missing)
                    m_outside = Outside::Missing; // written as a new file
                else
                    m_onDisk = found.original;
                keepBefore();
                return;
            }
            if (tracing())
                qInfo("ui: text save over another version %s", qPrintable(fileName(m_location)));
            PaneroPopup popup(this, PaneroPopup::Warning, i18n("“%1” was changed by another program", fileName(m_location)),
                              i18n("Saving puts your version in the place of that one, which goes to the Trash."));
            popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
            popup.addButton(i18n("Save Anyway"), QIcon(), 1, PaneroPopup::Primary);
            QPointer<PaneroTextDocument> self(this);
            const bool anyway = popup.run() == 1;
            if (!self)
                return;
            if (!anyway) {
                m_saving = m_closing = false;
                updateStatus();
                checkOutside();
                return;
            }
            keepMine(found);
            keepBefore();
        });
        return;
    }
    QPointer<PaneroTextDocument> self(this);
    m_remote->changedMeanwhile([self](bool changed) {
        if (changed) {
            PaneroPopup popup(self, PaneroPopup::Warning, i18n("“%1” was changed on %2 since you opened it", fileName(self->m_location), self->placeText()),
                              i18n("Saving puts your version in the place of that one."));
            popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
            popup.addButton(i18n("Save Anyway"), QIcon(), 1, PaneroPopup::Primary);
            const bool anyway = popup.run() == 1;
            if (!self)
                return;
            if (!anyway) {
                self->m_saving = self->m_closing = false;
                return;
            }
        }
        self->keepBefore();
    });
}

void PaneroTextDocument::keepBefore()
{
    // X4: the first save of a file in this session puts the version from before into
    // the Trash, so Panero's Undo brings it back; later saves add no copies
    // (a file on a server: its working copy, which still is that version)
    const QString location = m_location;
    const QString path = m_path;
    if (s_kept.contains(location) || m_outside == Outside::Missing) {
        write(QUrl());
        return;
    }
    QPointer<PaneroTextDocument> self(this);
    PaneroTrashCopy::keep({path}, [self, path, location](const QString &error) {
        if (!self)
            return;
        if (!error.isEmpty()) {
            if (tracing())
                qInfo("ui: text trash copy failed %s", qPrintable(error));
            PaneroPopup popup(self, PaneroPopup::Warning, i18n("The version from before could not be put into the Trash"),
                              i18n("Save anyway? Then Undo cannot bring it back.") + QStringLiteral("\n") + error);
            popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
            popup.addButton(i18n("Save Anyway"), QIcon(), 1, PaneroPopup::Primary);
            const bool anyway = popup.run() == 1;
            if (!self)
                return;
            if (anyway) {
                s_kept << location;
                self->write(QUrl());
            } else {
                self->m_saving = self->m_closing = false;
            }
            return;
        }
        s_kept << location;
        PaneroTrashCopy::find({path}, [self, path, location](const QHash<QString, QUrl> &items) {
            const QUrl copy = items.value(path);
            if (copy.isValid() && s_host) {
                s_host->recordUndo(i18nc("@action undo", "Und&o: Changes to %1", fileName(location)), [copy, location]() {
                    restore(copy, location);
                });
            }
            if (self)
                self->write(copy);
        });
    });
}

QByteArray PaneroTextDocument::bytesToWrite(bool *ok)
{
    // the editor's own tidying, for who switched it on (prepareEditor)
    const KConfigGroup tidying(KSharedConfig::openConfig(), "KTextEditor Document");
    const int spaces = tidying.readEntry("Remove Spaces", 0);
    const bool newline = tidying.readEntry("Newline at End of File", false);
    if ((spaces > 0 || newline) && m_document->isReadWrite()) {
        KTextEditor::Document::EditingTransaction together(m_document);
        for (int line = 0; spaces > 0 && line < m_document->lines(); ++line) {
            if (spaces < 2 && !m_document->isLineModified(line))
                continue;
            const QString text = m_document->line(line);
            int end = text.size();
            while (end > 0 && text.at(end - 1).isSpace())
                --end;
            if (end < text.size())
                m_document->removeText(KTextEditor::Range(line, end, line, text.size()));
        }
        const int last = m_document->lines() - 1;
        if (newline && last >= 0 && m_document->lineLength(last) > 0)
            m_document->insertText(m_document->documentEnd(), QStringLiteral("\n"));
    }
    const QString text = m_document->text();
    PaneroTextWriter::Format format;
    format.encoding = m_document->encoding().toLatin1();
    if (!PaneroTextWriter::canEncode(text, format.encoding)) {
        PaneroPopup popup(this, PaneroPopup::Warning, i18n("Some characters of this text do not exist in %1", m_document->encoding()),
                          i18n("In UTF-8 all of them are kept. Saved in %1, those characters become question marks.", m_document->encoding()));
        popup.addButton(i18n("Cancel"), QIcon(), 3, PaneroPopup::Cancel);
        popup.addButton(i18n("Save Anyway"), QIcon(), 2, PaneroPopup::Secondary);
        popup.addButton(i18n("Save as UTF-8"), QIcon(), 1, PaneroPopup::Primary);
        QPointer<PaneroTextDocument> self(this);
        const int answer = popup.run();
        if (!self || answer == 3) {
            *ok = false;
            return QByteArray();
        }
        if (answer == 1) {
            m_document->setEncoding(QStringLiteral("UTF-8"));
            format.encoding = QByteArrayLiteral("UTF-8");
        }
    }
    const QAction *mark = editorAction("add_bom");
    format.byteOrderMark = mark && mark->isChecked();
    const int end = lineEnd();
    format.lineEnd = end == 1 ? QByteArrayLiteral("\r\n") : end == 2 ? QByteArrayLiteral("\r") : QByteArrayLiteral("\n");
    format.mimeType = m_compressed;
    const QByteArray bytes = PaneroTextWriter::encode(text, format, ok);
    if (!*ok)
        showNotSaved(i18n("The encoding %1 is not known here.", m_document->encoding()), false);
    return bytes;
}

void PaneroTextDocument::write(const QUrl &copy)
{
    if (m_asAdministrator) {
        // the system asks for the password and writes the file (KTextEditor's helper)
        if (!m_document->documentSave()) {
            // KTextEditor said why
            m_saving = m_closing = false;
            if (tracing())
                qInfo("ui: text save failed %s", qPrintable(fileName(m_location)));
            return;
        }
        const Probe now = probe(m_path, 0);
        m_onDisk = now.original;
        m_onDiskHash = now.hash;
        m_outside = Outside::Same;
        showSaved(copy);
        return;
    }
    QPointer<PaneroTextDocument> self(this);
    bool ok = false;
    const QByteArray bytes = bytesToWrite(&ok);
    if (!self)
        return;
    if (!ok) {
        m_saving = m_closing = false;
        updateStatus();
        return;
    }
    auto *moving = qobject_cast<KTextEditor::MovingInterface *>(m_document);
    const qint64 revision = moving ? moving->revision() : 0;
    const PaneroSafeWriter::Original original = m_onDisk;
    const QString path = m_outside == Outside::Missing ? m_path : QString();
    // on a worker: the drive may be slow, and the disk is waited for
    auto *watcher = new QFutureWatcher<PaneroTextWriter::Written>(this);
    connect(watcher, &QFutureWatcher<PaneroTextWriter::Written>::finished, this, [this, watcher, copy, revision, bytes]() {
        watcher->deleteLater();
        const PaneroTextWriter::Written written = watcher->result();
        switch (written.outcome) {
        case PaneroTextWriter::Written::Changed:
            m_saving = false;
            save(); // asks
            return;
        case PaneroTextWriter::Written::Failed:
        case PaneroTextWriter::Written::Damaged:
            showNotSaved(written.error, written.outcome == PaneroTextWriter::Written::Damaged);
            return;
        case PaneroTextWriter::Written::Done:
            break;
        }
        m_onDisk = written.now;
        m_onDiskHash = bytes.size() <= ComparedFile ? QCryptographicHash::hash(bytes, QCryptographicHash::Sha1) : QByteArray();
        m_lineEnds = PaneroTextWriter::LineEnds();
        const bool again = m_outside != Outside::Same;
        m_outside = Outside::Same;
        m_missing = false;
        markSaved(revision);
        if (again)
            watchFile();
        showLimits();
        if (m_remote)
            sendToPlace(copy);
        else
            showSaved(copy);
    });
    watcher->setFuture(QtConcurrent::run([bytes, original, path]() {
        return path.isEmpty() ? PaneroTextWriter::replace(bytes, original) : PaneroTextWriter::create(bytes, path);
    }));
}

void PaneroTextDocument::markSaved(qint64 revision)
{
    // KTextEditor has no call for "somebody else saved it": its private slots do what its own
    // saving does. A name that is gone in a later version only loses what it did (the
    // recovery after a crash is tested in gui-text-test.sh).
    // - the mark of the file's content, by which a recovery file knows its file:
    QMetaObject::invokeMethod(m_document, "slotModOnHdDirty", Q_ARG(QString, m_onDisk.path));
    QMetaObject::invokeMethod(m_document, "slotDelayedHandleModOnHd");
    // - typing goes on in a new undo step, so Undo stops at the saved text:
    for (QObject *child : m_document->children()) {
        if (qstrcmp(child->metaObject()->className(), "KateUndoManager") == 0)
            QMetaObject::invokeMethod(child, "undoCancel");
    }
    auto *moving = qobject_cast<KTextEditor::MovingInterface *>(m_document);
    if (!moving || moving->revision() == revision) // else: typed on while it was written
        m_document->setModified(false);
}

void PaneroTextDocument::showNotSaved(const QString &error, bool damaged)
{
    m_saving = m_closing = false;
    if (tracing())
        qInfo("ui: text save failed %s: %s", qPrintable(fileName(m_location)), qPrintable(error));
    updateStatus();
    PaneroPopup popup(this, PaneroPopup::Error, i18n("“%1” could not be saved", fileName(m_location)),
                      error + QStringLiteral("\n")
                          + (damaged ? i18n("Only a part of it was written, so the file is damaged. The whole text is still in this window: save a copy of it.")
                                     : i18n("The file is as it was, and your changes are still in this window.")));
    popup.addButton(i18n("Close"), QIcon(), 3, PaneroPopup::Cancel);
    popup.addButton(i18n("Try Again"), QIcon(), 2, PaneroPopup::Secondary);
    popup.addButton(i18n("Save a Copy…"), QIcon(), 1, PaneroPopup::Primary);
    QPointer<PaneroTextDocument> self(this);
    const int answer = popup.run();
    if (!self)
        return;
    if (answer == 1)
        saveCopy();
    else if (answer == 2)
        save();
}

void PaneroTextDocument::saveCopy()
{
    if (isBlank() || !m_inEditor || m_raw)
        return;
    const QFileInfo file(fileName(m_location));
    const bool plain = file.completeBaseName().isEmpty() || file.suffix().isEmpty(); // ".bashrc", "README"
    PaneroSavePopup::Request request;
    request.title = i18n("Save a Copy");
    request.name = plain ? file.fileName() : file.completeBaseName();
    request.suffix = plain ? QString() : file.suffix();
    request.fileFolder = m_remote ? QString() : QFileInfo(m_path).absolutePath();
    request.settingsGroup = QStringLiteral("Text");
    QPointer<PaneroTextDocument> self(this);
    PaneroSavePopup::ask(this, request, [self](const PaneroSavePopup::Result &result) {
        if (!self || result.files.isEmpty())
            return;
        bool ok = false;
        const QByteArray bytes = self->bytesToWrite(&ok);
        if (!self || !ok)
            return;
        const QString path = result.files.first();
        const bool replaces = !result.replaced.isEmpty();
        const bool keep = result.keepExisting;
        if (replaces && QFileInfo(path).canonicalFilePath() == self->m_onDisk.path) {
            self->save(); // its own name: that is Save
            return;
        }
        const auto writeIt = [self, bytes, path, replaces, keep]() {
            auto *watcher = new QFutureWatcher<PaneroTextWriter::Written>(self);
            connect(watcher, &QFutureWatcher<PaneroTextWriter::Written>::finished, self, [self, watcher, path]() {
                watcher->deleteLater();
                self->copySaved(path, watcher->result());
            });
            watcher->setFuture(QtConcurrent::run([bytes, path, replaces, keep]() {
                if (replaces)
                    return PaneroTextWriter::replace(bytes, PaneroSafeWriter::snapshot(path));
                const QFileInfo wanted(path);
                const bool plainName = wanted.completeBaseName().isEmpty() || wanted.suffix().isEmpty();
                const QString free = !keep ? path
                    : plainName            ? PaneroSavePopup::freeName(wanted.absolutePath(), wanted.fileName(), QString())
                                           : PaneroSavePopup::freeName(wanted.absolutePath(), wanted.completeBaseName(), wanted.suffix());
                return PaneroTextWriter::create(bytes, free);
            }));
        };
        if (!replaces) {
            writeIt();
            return;
        }
        // the file it replaces: a copy goes to the Trash first, the file stays until the new one is complete
        PaneroTrashCopy::keep({path}, [self, writeIt, path](const QString &error) {
            if (!self)
                return;
            if (error.isEmpty()) {
                writeIt();
                return;
            }
            PaneroTextWriter::Written failed;
            failed.outcome = PaneroTextWriter::Written::Failed;
            failed.error = i18n("The file with this name could not be copied to the Trash first.") + QLatin1Char('\n') + error;
            self->copySaved(path, failed);
        });
    });
}

void PaneroTextDocument::copySaved(const QString &path, const PaneroTextWriter::Written &written)
{
    if (written.outcome == PaneroTextWriter::Written::Done) {
        const QString place = written.now.path;
        if (tracing())
            qInfo("ui: text copy saved %s", qPrintable(place));
        m_notice->showMessage(i18n("Saved a copy: “%1”.", QFileInfo(place).fileName()), i18n("Open"), [place]() {
            if (s_opener)
                s_opener(place);
        });
        return;
    }
    if (tracing())
        qInfo("ui: text copy failed %s: %s", qPrintable(path), qPrintable(written.error));
    PaneroPopup popup(this, PaneroPopup::Error, i18n("The copy “%1” could not be saved", QFileInfo(path).fileName()),
                      written.outcome == PaneroTextWriter::Written::Changed ? i18n("Another program changed the file with this name meanwhile.")
                                                                             : written.error);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(i18n("Choose Another Place…"), QIcon(), 1, PaneroPopup::Primary);
    QPointer<PaneroTextDocument> self(this);
    if (popup.run() == 1 && self)
        saveCopy();
}

void PaneroTextDocument::sendToPlace(const QUrl &copy)
{
    updateStatus();
    QPointer<PaneroTextDocument> self(this);
    m_remote->send([self, copy](const QString &error) {
        if (error.isEmpty()) {
            self->showSaved(copy);
            return;
        }
        if (tracing())
            qInfo("ui: text send failed %s: %s", qPrintable(fileName(self->m_location)), qPrintable(error));
        self->m_saving = self->m_closing = false;
        self->m_document->setModified(true); // still only here
        PaneroPopup popup(self, PaneroPopup::Error, i18n("“%1” could not be saved on %2", fileName(self->m_location), self->placeText()),
                          error + QStringLiteral("\n") + i18n("Your changes are still in this window. Try Save again."));
        popup.addButton(i18n("Close"), QIcon(), 1, PaneroPopup::Primary);
        popup.run();
    });
}

/// The file is in its place: only now is it called saved.
void PaneroTextDocument::showSaved(const QUrl &copy)
{
    m_saving = false;
    if (tracing())
        qInfo("ui: text saved %s kept=%d", qPrintable(fileName(m_location)), int(s_kept.contains(m_location)));
    const QString location = m_location;
    if (copy.isValid())
        m_notice->showMessage(i18n("Saved. The version from before is in the Trash."), i18n("Undo"), [copy, location]() {
            restore(copy, location);
        });
    else if (!m_notice->isVisible())
        m_notice->showMessage(m_remote ? i18n("Saved on %1.", placeText()) : i18n("Saved."));
    updateTitle();
    updateActions();
    updateStatus();
    if (m_closing)
        QTimer::singleShot(0, this, &QWidget::close);
}

QString PaneroTextDocument::placeText() const
{
    const QUrl url(m_location);
    if (!url.host().isEmpty())
        return url.host();
    return url.scheme() == QLatin1String("mtp") || url.scheme() == QLatin1String("afc") || url.scheme() == QLatin1String("gphoto2")
        ? i18n("the phone")
        : i18n("the server");
}

void PaneroTextDocument::closeEvent(QCloseEvent *event)
{
    if (m_saving) { // closes when the file is in its place
        m_closing = true;
        event->ignore();
        return;
    }
    if (!isBlank() && m_inEditor && m_document->isModified()) {
        PaneroPopup popup(this, PaneroPopup::Question, i18n("Save the changes to “%1”?", fileName(m_location)),
                          i18n("Without saving, the changes are lost."));
        popup.addButton(i18n("Cancel"), QIcon(), 3, PaneroPopup::Cancel);
        popup.addButton(i18n("&Don't Save"), QIcon(), 2, PaneroPopup::Secondary);
        popup.addButton(i18n("&Save"), QIcon(), 1, PaneroPopup::Primary);
        const int answer = popup.run();
        if (tracing())
            qInfo("ui: text close asked %s answer=%d", qPrintable(fileName(m_location)), answer);
        if (answer == 1) {
            // closes once it is saved (the first save puts the version from before into the Trash first)
            m_closing = true;
            event->ignore();
            save();
            return;
        }
        if (answer != 2) {
            event->ignore();
            return;
        }
        m_document->setModified(false);
    }
    rememberPlace();
    // a clean close: KTextEditor removes the recovery file
    if (!m_path.isEmpty())
        m_document->closeUrl();
    QMainWindow::closeEvent(event);
}

// ---- showing --------------------------------------------------------------------

bool PaneroTextDocument::isMarkdown() const
{
    if (m_path.isEmpty())
        return false;
    const QString suffix = QFileInfo(m_path).suffix().toLower();
    return suffix == QLatin1String("md") || suffix == QLatin1String("markdown") || suffix == QLatin1String("mdown") || suffix == QLatin1String("mkd")
        || m_document->highlightingMode() == QLatin1String("Markdown");
}

void PaneroTextDocument::updateTitle()
{
    if (m_path.isEmpty())
        return;
    // a changed file's tab has a dot (X1)
    setWindowTitle(fileName(m_location) + (m_document->isModified() ? QStringLiteral(" •") : QString()));
}

void PaneroTextDocument::updateActions()
{
    const bool open = !isBlank();
    for (QAction *action : qAsConst(m_documentActions))
        action->setEnabled(open);
    m_viewButton->setEnabled(open);
    // Preview is a Markdown command: other files and the start page do not show it
    m_previewAction->setVisible(open && !m_raw && isMarkdown());
    if (!open)
        return;
    if (m_raw) { // to look at: Find, View and Info only
        for (QAction *action : {m_undo, m_redo, m_save, m_saveCopy, m_print})
            action->setEnabled(false);
        return;
    }
    const QAction *undo = editorAction("edit_undo");
    const QAction *redo = editorAction("edit_redo");
    m_undo->setEnabled(undo && undo->isEnabled() && m_document->isReadWrite());
    m_redo->setEnabled(redo && redo->isEnabled() && m_document->isReadWrite());
    m_save->setEnabled(m_document->isModified() && m_document->isReadWrite());
    m_saveCopy->setEnabled(m_inEditor);
    m_previewAction->setEnabled(isMarkdown());
}

void PaneroTextDocument::updateStatus()
{
    const bool open = !isBlank();
    for (QToolButton *button : {m_encodingButton, m_endingsButton, m_typeButton})
        button->setVisible(open && !m_raw);
    if (!open) {
        m_status->nameLabel()->setText(m_path.isEmpty() ? QString() : fileName(m_location));
        m_status->factsLabel()->clear();
        return;
    }
    m_status->nameLabel()->setText(fileName(m_location));
    if (m_raw) {
        const qint64 size = m_bytes->size();
        QStringList facts{KFormat().formatByteSize(double(size), 1)};
        if (size > 0)
            facts << i18nc("a place in a file: its offset, and how far that is", "At 0x%1 (%2%)", QString::number(m_bytes->position(), 16).toUpper(),
                           int(m_bytes->position() * 100 / size));
        facts << i18n("Read only");
        m_status->factsLabel()->setText(facts.join(QStringLiteral("  ·  ")));
        return;
    }
    const KTextEditor::Cursor cursor = m_view->cursorPosition();
    QStringList facts;
    facts << i18n("Line %1, Column %2", cursor.line() + 1, m_view->cursorPositionVirtual().column() + 1);
    facts << i18np("1 line", "%1 lines", lineCount());
    if (m_saving && (m_remote || PaneroSlowPaths::isSlowPath(m_path)))
        facts << i18n("Saving…");
    else if (!m_document->isReadWrite())
        facts << i18n("Read only");
    else if (m_document->isModified())
        facts << i18n("Changed, not saved");
    m_status->factsLabel()->setText(facts.join(QStringLiteral("  ·  ")));
    const QString menu = QStringLiteral(" ⌄");
    m_encodingButton->setText(m_document->encoding() + menu);
    // the names editors use for line endings (Kate's menu says UNIX, Windows/DOS, Macintosh)
    QString endings = i18n("Line Endings");
    if (auto *select = qobject_cast<KSelectAction *>(editorAction("set_eol"))) {
        const int which = select->currentItem();
        endings = which == 1 ? QStringLiteral("CRLF") : which == 2 ? QStringLiteral("CR") : which == 0 ? QStringLiteral("LF") : endings;
    }
    m_endingsButton->setText(endings + menu);
    const QString mode = m_document->highlightingMode();
    m_typeButton->setText((mode.isEmpty() || mode == QLatin1String("None") ? i18n("Plain text") : mode) + menu);
}

void PaneroTextDocument::updatePreview()
{
    // a very long Markdown file is not formatted while typing (as Quick View, 512 KB)
    const bool show = !isBlank() && !m_raw && isMarkdown() && m_previewAction->isChecked() && m_document->totalCharacters() <= 512 * 1024;
    if (show != m_preview->isVisible()) {
        m_preview->setVisible(show);
        if (show)
            m_split->setSizes({m_split->width() / 2, m_split->width() / 2});
        if (tracing())
            qInfo("ui: text preview %s", show ? "on" : "off");
    }
    if (!show)
        return;
    m_preview->showMarkdown(m_document->text(), QFileInfo(m_path).absolutePath());
}

void PaneroTextDocument::syncPreviewScroll()
{
    // both scroll together: the preview at the same share of its height as the text
    if (!m_preview->isVisible() || m_document->lines() < 2)
        return;
    const int first = m_view->firstDisplayedLine();
    const int shown = qMax(1, m_view->lastDisplayedLine() - first);
    const int lines = qMax(1, m_document->lines() - shown);
    QScrollBar *bar = m_preview->verticalScrollBar();
    bar->setValue(qRound(double(bar->maximum()) * qBound(0, first, lines) / lines));
}

void PaneroTextDocument::showInfo()
{
    if (isBlank())
        return;
    const QFileInfo info(m_path);
    const QString text = m_document->text();
    int words = 0;
    bool inWord = false;
    for (const QChar c : text) {
        const bool letter = c.isLetterOrNumber();
        if (letter && !inWord)
            ++words;
        inWord = letter;
    }
    QStringList lines;
    lines << i18n("Folder: %1", m_remote ? QUrl(m_location).adjusted(QUrl::RemoveFilename | QUrl::RemovePassword).toString()
                                        : QDir::toNativeSeparators(info.absolutePath()));
    lines << i18n("Size: %1", KFormat().formatByteSize(double(info.size()), 1));
    lines << i18n("Changed: %1", QLocale().toString(m_remote && m_remote->changed().isValid() ? m_remote->changed() : info.lastModified(), QLocale::ShortFormat));
    if (!m_raw)
        lines << i18np("1 line", "%1 lines", lineCount()) + QStringLiteral(", ") + i18np("1 word", "%1 words", words) + QStringLiteral(", ")
            + i18np("1 character", "%1 characters", text.size());
    if (!m_raw)
        lines << i18n("Encoding: %1", m_document->encoding()) << i18n("Kind: %1", m_typeButton->text());
    PaneroPopup popup(this, PaneroPopup::Information, info.fileName(), lines.join(QLatin1Char('\n')));
    popup.addButton(i18n("Close"), QIcon(), 1, PaneroPopup::Primary);
    popup.run();
}

void PaneroTextDocument::setHost(PaneroToolHost *host)
{
    s_host = host;
}

void PaneroTextDocument::setOpener(const std::function<void(const QString &)> &opener)
{
    s_opener = opener;
}
