/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfcombine.h"

#include "paneropdfdocument.h"
#include "paneropdfnewfiles.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerosavepopup.h"

#include <KLocalizedString>

#include <QApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMainWindow>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

namespace
{
int s_running = 0;

void trace(const QString &text)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: pdf combine %s", qPrintable(text));
}

/// The window the Save popup belongs to: the active one (the file manager), else a visible main window.
QMainWindow *hostWindow()
{
    if (auto *active = qobject_cast<QMainWindow *>(QApplication::activeWindow()))
        return active;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        auto *window = qobject_cast<QMainWindow *>(widget);
        if (window && window->isVisible())
            return window;
    }
    return nullptr;
}

struct Checked {
    int pages = 0;
    bool firstOnly = false; ///< a later PDF has bookmarks or attached files: qpdf keeps the first's
    QStringList refused; ///< "name: why"
};

void finished()
{
    --s_running;
}
}

int PaneroPdfCombine::running()
{
    return s_running;
}

void PaneroPdfCombine::combine(const QStringList &paths, PaneroToolHost *host)
{
    if (paths.size() < 2)
        return;
    trace(QStringLiteral("check %1").arg(paths.size()));
    ++s_running;
    auto *watcher = new QFutureWatcher<Checked>(qApp);
    QObject::connect(watcher, &QFutureWatcher<Checked>::finished, qApp, [watcher, paths, host]() {
        const Checked checked = watcher->result();
        watcher->deleteLater();
        QPointer<QMainWindow> window = hostWindow();
        if (!window) {
            finished();
            return;
        }
        if (!checked.refused.isEmpty()) {
            trace(QStringLiteral("refused %1").arg(checked.refused.join(QLatin1Char('|'))));
            PaneroPopup popup(window, PaneroPopup::Warning, i18n("These PDFs cannot be combined"),
                              i18n("Panero can combine PDFs it can read without a password. Nothing was written."));
            popup.setItems(checked.refused);
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
            finished();
            return;
        }
        const QFileInfo first(paths.first());
        PaneroSavePopup::Request request;
        request.title = i18np("Combine 1 PDF", "Combine %1 PDFs", paths.size());
        request.action = i18n("Combine");
        request.name = i18nc("@item file name: the first PDF's name", "%1 combined", first.completeBaseName());
        request.suffix = QStringLiteral("pdf");
        request.what = i18np("1 page", "%1 pages", checked.pages);
        if (checked.firstOnly)
            request.what = i18nc("@info pages", "%1, with the bookmarks and attached files of the first PDF only", request.what);
        trace(QStringLiteral("what %1").arg(request.what));
        request.fileFolder = first.absolutePath();
        request.settingsGroup = QStringLiteral("PDF");
        const int pages = checked.pages;
        PaneroSavePopup::ask(window, request, [paths, pages, host](const PaneroSavePopup::Result &result) {
            if (result.files.isEmpty()) {
                finished();
                return;
            }
            // The first PDF is qpdf's primary input (its document information stays);
            // every file gets its range "1-z", so no file name is taken for a range.
            PaneroPdfNewFiles::Output output;
            output.arguments << paths.first() << QStringLiteral("--pages");
            for (const QString &path : paths)
                output.arguments << path << QStringLiteral("1-z");
            output.arguments << QStringLiteral("--") << QStringLiteral("out");
            output.pages = pages;
            output.target = result.files.first();
            auto *job = new PaneroPdfNewFiles({output}, result.keepExisting, host, i18np("Combining 1 PDF", "Combining %1 PDFs", paths.size()), qApp);
            QObject::connect(job, &PaneroPdfNewFiles::finished, qApp, [](const QStringList &written, const QString &error) {
                finished();
                if (!error.isEmpty()) {
                    trace(QStringLiteral("error"));
                    if (QMainWindow *window = hostWindow()) {
                        PaneroPopup popup(window, PaneroPopup::Error, i18n("The PDFs were not combined"), error);
                        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
                        popup.run();
                    }
                    return;
                }
                trace(written.isEmpty() ? QStringLiteral("stopped") : QStringLiteral("written %1").arg(written.join(QLatin1Char('|'))));
            });
            job->start();
        });
    });
    watcher->setFuture(QtConcurrent::run([paths]() {
        Checked checked;
        for (const QString &path : paths) {
            PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
            const auto document = PaneroPdfDocument::open(path, QByteArray(), &status);
            const QString name = QFileInfo(path).fileName();
            if (status == PaneroPdfDocument::Status::NeedsPassword || status == PaneroPdfDocument::Status::WrongPassword)
                checked.refused << i18nc("@item a file and why", "%1: protected with a password", name);
            else if (!document || status != PaneroPdfDocument::Status::Ok)
                checked.refused << i18nc("@item a file and why", "%1: %2", name, PaneroPdfDocument::problem(path));
            else {
                checked.pages += document->pageCount();
                checked.firstOnly = checked.firstOnly || (path != paths.first() && (!document->outline().isEmpty() || document->hasAttachments()));
            }
        }
        return checked;
    }));
}
