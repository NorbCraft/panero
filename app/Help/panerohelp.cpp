/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerohelp.h"

#include "paneroguide.h"

#include "paneroreportproblem.h"
#include "paneroshortcutsdialog.h"
#include "panerosettingstransfer.h"
#include "panerowhatsnew.h"
#include "../icon.h"

#include <QAction>
#include <QFileInfo>
#include <QStandardPaths>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KConfigWidgets/KStandardAction>
#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>
#include <KXmlGui/KXMLGUIFactory>
#include <KXmlGui/KXmlGuiWindow>

namespace PaneroHelp
{
namespace
{
const char ShortcutsAction[] = "panero keyboard shortcuts";

/**
 * KHelpMenu's "Panero Handbook" (help_contents, created by createGUI) also
 * claims F1. While the overview has F1, the handbook keeps its menu entry
 * without a key (also as its default, so the shortcut editor shows "None").
 */
void releaseF1(KActionCollection *actions)
{
    QAction *mine = actions->action(QLatin1String(ShortcutsAction));
    QAction *handbook = actions->action(QLatin1String(KStandardAction::name(KStandardAction::HelpContents)));
    if (!mine || !handbook || handbook == mine)
        return;
    const QList<QKeySequence> taken = mine->shortcuts();
    QList<QKeySequence> keys = handbook->shortcuts();
    QList<QKeySequence> defaults = actions->defaultShortcuts(handbook);
    bool changed = false;
    for (const QKeySequence &key : taken) {
        if (keys.removeAll(key) > 0)
            changed = true;
        defaults.removeAll(key);
    }
    if (!changed)
        return;
    handbook->setProperty("defaultShortcuts", QVariant::fromValue(defaults));
    handbook->setShortcuts(keys);
}

/**
 * KHelpMenu's "Panero Handbook" opened Krusader's DocBook handbook through KDE's help
 * viewer, which does nothing on GNOME-based desktops (X4). It becomes "User Guide" and
 * opens USER-GUIDE.md (UX-9, D-045 B17).
 */
void redirectHandbook(KActionCollection *actions, QWidget *window)
{
    QAction *handbook = actions->action(QLatin1String(KStandardAction::name(KStandardAction::HelpContents)));
    if (!handbook || handbook->property("paneroGuide").toBool())
        return;
    handbook->setProperty("paneroGuide", true);
    handbook->setText(i18n("&User Guide"));
    handbook->setToolTip(i18n("Open Panero's user guide in the browser"));
    handbook->setIcon(Icon(QStringLiteral("help-contents")));
    QObject::disconnect(handbook, &QAction::triggered, nullptr, nullptr);
    QObject::connect(handbook, &QAction::triggered, window, []() {
        PaneroGuide::open();
    });
}
} // namespace

void setupActions(KXmlGuiWindow *window)
{
    KActionCollection *actions = window->actionCollection();

    auto *shortcuts = new QAction(Icon(QStringLiteral("help-keyboard-shortcuts"), QIcon::fromTheme(QStringLiteral("configure-shortcuts"))),
                                  i18n("&Keyboard Shortcuts"), window);
    shortcuts->setToolTip(i18n("Show every keyboard shortcut"));
    actions->addAction(QLatin1String(ShortcutsAction), shortcuts);
    actions->setDefaultShortcut(shortcuts, QKeySequence(Qt::Key_F1));
    QObject::connect(shortcuts, &QAction::triggered, window, [window]() {
        PaneroShortcutsDialog::showFor(window);
    });

    auto *whatsNew = new QAction(Icon(QStringLiteral("help-hint")), i18n("&What's New"), window);
    whatsNew->setToolTip(i18n("What changed in this version of Panero"));
    actions->addAction(QStringLiteral("panero whats new"), whatsNew);
    QObject::connect(whatsNew, &QAction::triggered, window, [window]() {
        PaneroWhatsNew::showAll(window);
    });

    auto *report = new QAction(Icon(QStringLiteral("tools-report-bug")), i18n("&Report a Problem…"), window);
    report->setToolTip(i18n("System details and recent messages to copy into a problem report"));
    actions->addAction(QStringLiteral("panero report problem"), report);
    QObject::connect(report, &QAction::triggered, window, [window]() {
        PaneroReportProblem::show(window);
    });

    auto *exportSettings = new QAction(Icon(QStringLiteral("document-export")), i18n("E&xport Settings…"), window);
    exportSettings->setToolTip(i18n("Save Panero's settings, toolbar, shortcuts, bookmarks and user actions in one file"));
    actions->addAction(QStringLiteral("panero export settings"), exportSettings);
    QObject::connect(exportSettings, &QAction::triggered, window, [window]() {
        PaneroSettingsTransfer::exportSettings(window);
    });

    if (PaneroSettingsTransfer::importSupported()) {
        auto *importSettings = new QAction(Icon(QStringLiteral("document-import")), i18n("&Import Settings…"), window);
        importSettings->setToolTip(i18n("Replace Panero's settings with an exported file (Panero restarts)"));
        actions->addAction(QStringLiteral("panero import settings"), importSettings);
        QObject::connect(importSettings, &QAction::triggered, window, [window]() {
            PaneroSettingsTransfer::importSettings(window);
        });
    }

    // the handbook action appears when the GUI is built (after this); user shortcuts
    // from the KXMLGUI file are applied by then
    if (KXMLGUIFactory *factory = window->guiFactory()) {
        QObject::connect(factory, &KXMLGUIFactory::clientAdded, window, [actions, window](KXMLGUIClient *) {
            releaseF1(actions);
            redirectHandbook(actions, window);
            for (QAction *action : actions->actions()) { // KDE's own commands ("Configure Toolbars...")
                if (action->text().endsWith(QLatin1String("...")))
                    action->setText(action->text().chopped(3) + QChar(0x2026));
            }
        });
        QObject::connect(factory, &KXMLGUIFactory::shortcutsSaved, window, [actions]() {
            releaseF1(actions);
        });
    }
}

bool isNewProfile()
{
    const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/panerorc");
    if (!QFileInfo::exists(file))
        return true;
    const KConfigGroup top(KSharedConfig::openConfig(), QString());
    return top.readEntry("First Time", true);
}

void afterStart(QWidget *mainWindow, bool newProfile)
{
    const bool imported = PaneroSettingsTransfer::reportImportResult(mainWindow);
    PaneroWhatsNew::checkAfterStart(mainWindow, newProfile, imported);
}
} // namespace PaneroHelp
