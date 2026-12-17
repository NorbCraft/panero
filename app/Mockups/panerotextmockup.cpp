/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotextmockup.h"

#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolheader.h"
#include "../ToolKit/panerotoolicons.h"

#include <KActionCollection>
#include <KXMLGUIClient>
#include <KLocalizedString>
#include <KParts/ReadWritePart>
#include <KPluginFactory>
#include <KPluginMetaData>

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

#include <cstdio>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QIcon icon(const char *name)
{
    return PaneroToolIcons::icon(QString::fromLatin1(name));
}

QString typeName(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("md"))
        return QStringLiteral("Markdown");
    if (suffix == QLatin1String("cpp") || suffix == QLatin1String("h"))
        return QStringLiteral("C++");
    if (suffix == QLatin1String("conf") || suffix.isEmpty())
        return QStringLiteral("Configuration");
    return i18n("Plain text");
}

class MockWindow : public QMainWindow
{
public:
    MockWindow(const QString &variant, const QStringList &files)
        : m_variant(variant)
        , m_files(files)
    {
        setWindowTitle(QFileInfo(files.value(0)).fileName());
        auto *central = new QWidget(this);
        auto *column = new QVBoxLayout(central);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(0);

        if (variant == QLatin1String("tabs")) {
            m_tabs = new QTabBar(central);
            m_tabs->setDocumentMode(true);
            m_tabs->setExpanding(false);
            m_tabs->setTabsClosable(true);
            m_tabs->setDrawBase(false);
            const QColor accent = palette().color(QPalette::Highlight);
            m_tabs->setStyleSheet(QStringLiteral("QTabBar { background: palette(window); }"
                                                 "QTabBar::tab { padding: 7px 14px; margin: 0 2px; border: none; color: palette(window-text);"
                                                 " border-bottom: 2px solid transparent; }"
                                                 "QTabBar::tab:selected { border-bottom: 2px solid %1; font-weight: 600; }"
                                                 "QTabBar::tab:!selected { color: palette(mid); }")
                                      .arg(accent.name()));
            for (const QString &file : files)
                m_tabs->addTab(QFileInfo(file).fileName());
            // one tab changed and not saved: the dot (as the status line says)
            if (m_tabs->count() > 1)
                m_tabs->setTabText(1, m_tabs->tabText(1) + QStringLiteral("  ●"));
            column->addWidget(m_tabs);
        }

        m_notice = new PaneroPanelNotice(central);
        column->addWidget(m_notice);

        m_part = loadPart(central);
        if (!m_part) {
            std::fprintf(stderr, "panero: katepart not found\n");
            return;
        }
        QWidget *editor = m_part->widget();

        const bool markdown = variant.startsWith(QLatin1String("md"));
        if (markdown) {
            m_preview = new QTextBrowser(central);
            m_preview->setOpenLinks(false);
            m_preview->setFrameShape(QFrame::NoFrame);
            m_preview->document()->setDocumentMargin(28);
            QFile source(files.value(0));
            if (source.open(QIODevice::ReadOnly))
                m_preview->setMarkdown(QString::fromUtf8(source.readAll()));
        }
        if (variant == QLatin1String("md-side")) {
            auto *split = new QSplitter(Qt::Horizontal, central);
            split->setHandleWidth(1);
            split->addWidget(editor);
            split->addWidget(m_preview);
            split->setSizes({590, 590});
            column->addWidget(split, 1);
        } else if (variant == QLatin1String("md-switch")) {
            m_stack = new QStackedWidget(central);
            m_stack->addWidget(editor);
            m_stack->addWidget(m_preview);
            m_stack->setCurrentWidget(m_preview);
            column->addWidget(m_stack, 1);
        } else {
            column->addWidget(editor, 1);
        }
        setCentralWidget(central);

        buildHeader(markdown);
        m_status = new PaneroStatusLine(this);
        setStatusBar(m_status);
        m_status->nameLabel()->setText(QFileInfo(files.value(0)).fileName());

        if (variant == QLatin1String("readonly")) {
            m_part->setReadWrite(false);
            m_notice->setType(PaneroPanelNotice::Warning);
            m_notice->setText(i18n("You can read this file but not change it: it belongs to the administrator."));
            m_notice->addButton(i18n("Edit as Administrator…"), []() {});
            m_notice->show();
        }
        m_part->openUrl(QUrl::fromLocalFile(files.value(0)));
        configureEditor();
        updateStatus();
        if (variant == QLatin1String("find"))
            QTimer::singleShot(600, this, [this]() {
                openReplace();
            });
        QTimer::singleShot(1500, this, [this]() {
            if (tracing())
                std::fprintf(stderr, "ui: text mockup ready variant=%s\n", qPrintable(m_variant));
        });
    }

private:
    KParts::ReadWritePart *loadPart(QWidget *parent)
    {
        const KPluginMetaData data = KPluginMetaData::findPluginById(QStringLiteral("kf5/parts"), QStringLiteral("katepart"));
        const auto result = KPluginFactory::instantiatePlugin<KParts::ReadWritePart>(data, parent);
        return result.plugin;
    }

    void buildHeader(bool markdown)
    {
        using Group = PaneroToolHeader::Group;
        auto *header = new PaneroToolHeader(i18n("Text"), QStringLiteral("Text Mockup Header"), this);
        QStringList order = {QStringLiteral("open"), QStringLiteral("undo"), QStringLiteral("redo"), QStringLiteral("space"),
                             QStringLiteral("find")};
        if (markdown)
            order << QStringLiteral("preview");
        order << QStringLiteral("view") << QStringLiteral("save") << QStringLiteral("print") << QStringLiteral("info");
        header->setDefaultOrder(order);
        addToolBar(Qt::TopToolBarArea, header);

        QAction *open = header->addCommand(QStringLiteral("open"), Group::Navigate, icon("document-open"), i18n("Open…"));
        open->setIconText(i18n("Open"));
        header->addCommand(QStringLiteral("undo"), Group::Act, icon("edit-undo"), i18n("Undo"));
        header->addCommand(QStringLiteral("redo"), Group::Act, icon("edit-redo"), i18n("Redo"))->setEnabled(false);
        header->addSpaceCommand();
        QAction *find = header->addCommand(QStringLiteral("find"), Group::View, icon("edit-find"), i18n("Find and Replace"));
        connect(find, &QAction::triggered, this, [this]() {
            openReplace();
        });
        if (m_variant == QLatin1String("md-side")) {
            QAction *preview = header->addCommand(QStringLiteral("preview"), Group::View, icon("view-split-left-right"), i18n("Preview Beside"));
            preview->setCheckable(true);
            preview->setChecked(true);
        } else if (m_variant == QLatin1String("md-switch")) {
            auto *segments = new PaneroSegmented(header);
            segments->addOption(i18n("Text"));
            segments->addOption(i18n("Preview"));
            segments->setCurrent(1);
            connect(segments, &PaneroSegmented::currentChanged, this, [this](int index) {
                if (m_stack)
                    m_stack->setCurrentIndex(index);
            });
            header->addWidgetCommand(QStringLiteral("preview"), Group::View, icon("view-preview"), i18n("Text or Preview"), segments);
        }
        auto *viewButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, header);
        auto *viewMenu = new QMenu(viewButton);
        for (const QString &entry : {i18n("Word Wrap"), i18n("Line Numbers"), i18n("Show Spaces and Tabs"), i18n("Larger Text"), i18n("Smaller Text")})
            viewMenu->addAction(entry);
        auto *viewAction = new QAction(icon("view-list-details"), i18n("View"), viewButton);
        viewAction->setMenu(viewMenu);
        viewButton->setDefaultAction(viewAction);
        viewButton->setPopupMode(QToolButton::InstantPopup);
        viewButton->follow(header);
        header->addWidgetCommand(QStringLiteral("view"), Group::View, viewAction->icon(), i18n("View"), viewButton);

        // Save is the primary action, in the accent colour (TOOLS-SPEC §1.1)
        auto *save = new QAction(paneroUniformIcon(icon("document-save")), i18n("Save"), this);
        save->setEnabled(m_variant != QLatin1String("readonly"));
        auto *saveButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, header);
        saveButton->setDefaultAction(save);
        saveButton->follow(header);
        header->addWidgetCommand(QStringLiteral("save"), Group::Output, save->icon(), i18n("Save"), saveButton);
        header->addCommand(QStringLiteral("print"), Group::Output, icon("document-print"), i18n("Print…"));
        header->addCommand(QStringLiteral("info"), Group::Details, icon("dialog-information"), i18n("Info"));
        header->restoreCommands();
    }

    void configureEditor()
    {
        if (tracing()) {
            QStringList names;
            for (KXMLGUIClient *client : clients())
                for (QAction *action : client->actionCollection()->actions())
                    names << action->objectName();
            std::fprintf(stderr, "ui: text mockup kate actions %s\n", qPrintable(names.join(QLatin1Char(','))));
        }
        const auto turnOn = [this](const char *name) {
            if (QAction *action = kateAction(name))
                if (action->isCheckable() && !action->isChecked())
                    action->trigger();
        };
        turnOn("view_line_numbers");
        if (m_variant != QLatin1String("tabs") && m_variant != QLatin1String("readonly"))
            turnOn("view_dynamic_word_wrap");
        // Panero's status line replaces Kate's own
        const QList<QWidget *> children = m_part->widget()->findChildren<QWidget *>();
        for (QWidget *child : children)
            if (QString::fromLatin1(child->metaObject()->className()) == QLatin1String("KateStatusBar"))
                child->hide();
    }

    // Kate's actions are the document's and its view's (a child client of the part)
    QList<KXMLGUIClient *> clients() const
    {
        QList<KXMLGUIClient *> list{m_part};
        list << m_part->childClients();
        return list;
    }

    QAction *kateAction(const char *name) const
    {
        for (KXMLGUIClient *client : clients())
            if (QAction *action = client->actionCollection()->action(QString::fromLatin1(name)))
                return action;
        return nullptr;
    }

    void openReplace()
    {
        if (QAction *replace = kateAction("edit_replace"))
            replace->trigger();
        QTimer::singleShot(300, this, [this]() {
            const QList<QLineEdit *> fields = m_part->widget()->findChildren<QLineEdit *>();
            int filled = 0;
            for (QLineEdit *field : fields) {
                if (!field->isVisible())
                    continue;
                field->setText(filled == 0 ? QStringLiteral("count") : QStringLiteral("total"));
                if (++filled == 2)
                    break;
            }
        });
    }

    void updateStatus()
    {
        const QString file = m_files.value(0);
        QStringList facts;
        facts << i18n("Line %1, Column %2", 1, 1) << QStringLiteral("UTF-8") << QStringLiteral("LF") << typeName(file);
        if (m_variant == QLatin1String("tabs"))
            facts << i18n("notes.txt is changed, not saved");
        if (m_variant == QLatin1String("readonly"))
            facts << i18n("read only");
        m_status->factsLabel()->setText(facts.join(QStringLiteral(" · ")));
    }

    QString m_variant;
    QStringList m_files;
    KParts::ReadWritePart *m_part = nullptr;
    QTabBar *m_tabs = nullptr;
    PaneroPanelNotice *m_notice = nullptr;
    QTextBrowser *m_preview = nullptr;
    QStackedWidget *m_stack = nullptr;
    PaneroStatusLine *m_status = nullptr;
};
} // namespace

namespace PaneroTextMockup
{
int run(const QString &variant, const QStringList &files)
{
    if (files.isEmpty()) {
        std::fprintf(stderr, "panero: --mockup-text needs a file\n");
        return 2;
    }
    MockWindow window(variant, files);
    window.resize(1180, 760);
    window.move(0, 0);
    window.show();
    return qApp->exec();
}
} // namespace PaneroTextMockup
