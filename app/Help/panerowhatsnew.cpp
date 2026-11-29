/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowhatsnew.h"

#include "panerowhatsnewnotes.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QPointer>
#include <QPushButton>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>

namespace PaneroWhatsNew
{
namespace
{
const char ConfigGroup[] = "Panero";
const char LastSeenKey[] = "Last Version Seen";

QPointer<QDialog> s_dialog;

void showMarkdown(QWidget *parent, const QString &markdown)
{
    if (s_dialog) {
        s_dialog->close();
        s_dialog = nullptr;
    }
    auto *dialog = new QDialog(parent);
    dialog->setObjectName(QStringLiteral("PaneroWhatsNew"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18n("What's New in Panero"));
    auto *layout = new QVBoxLayout(dialog);
    auto *browser = new QTextBrowser(dialog);
    browser->setObjectName(QStringLiteral("PaneroWhatsNewText"));
    browser->setOpenExternalLinks(true);
    browser->setFrameShape(QFrame::NoFrame);
    browser->document()->setDocumentMargin(12);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    browser->setMarkdown(markdown);
#else
    browser->setPlainText(markdown);
#endif
    layout->addWidget(browser);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    layout->addWidget(buttons);
    buttons->button(QDialogButtonBox::Close)->setDefault(true);
    dialog->resize(620, 560);
    s_dialog = dialog;
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}
} // namespace

QString currentVersion()
{
    return PaneroWhatsNewNotes::normalizedVersion(QCoreApplication::applicationVersion());
}

QString notes()
{
    QFile file(QStringLiteral(":/panero-whatsnew.md"));
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

void showAll(QWidget *parent)
{
    const QVector<PaneroWhatsNewNotes::Section> sections =
        PaneroWhatsNewNotes::newestFirst(PaneroWhatsNewNotes::parseSections(notes()));
    showMarkdown(parent, PaneroWhatsNewNotes::toMarkdown(sections));
}

void checkAfterStart(QWidget *mainWindow, bool newProfile, bool skip)
{
    KConfigGroup group(KSharedConfig::openConfig(), ConfigGroup);
    const QString lastSeen = group.readEntry(LastSeenKey, QString());
    const QString current = currentVersion();
    if (current.isEmpty())
        return;
    // PANERO_NO_WHATS_NEW: screenshots and other automated runs (like PANERO_NO_FIRST_START_ASSISTANT)
    const bool show = !skip && !qEnvironmentVariableIsSet("PANERO_NO_WHATS_NEW")
        && PaneroWhatsNewNotes::shouldShowAfterStart(newProfile, lastSeen, current);
    if (lastSeen != current) {
        // remembered at once: the notes are shown once, also if Panero closes early
        group.writeEntry(LastSeenKey, current);
        group.sync();
    }
    if (!show)
        return;
    const QVector<PaneroWhatsNewNotes::Section> sections =
        PaneroWhatsNewNotes::sectionsSince(PaneroWhatsNewNotes::parseSections(notes()), lastSeen);
    if (sections.isEmpty())
        return; // nothing written down for this update
    const QString markdown = PaneroWhatsNewNotes::toMarkdown(sections);
    QPointer<QWidget> window(mainWindow);
    // after the window is on screen, without blocking it (no modal dialog at start)
    QTimer::singleShot(1200, mainWindow, [window, markdown]() {
        if (window && window->isVisible())
            showMarkdown(window, markdown);
    });
}
} // namespace PaneroWhatsNew
