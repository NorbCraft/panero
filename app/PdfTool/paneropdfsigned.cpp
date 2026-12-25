/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfsigned.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerosavepopup.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QFutureWatcher>
#include <QIcon>
#include <QMainWindow>
#include <QPointer>
#include <QSet>
#include <QtConcurrent/QtConcurrentRun>

namespace
{
QSet<QString> s_known;

void askNow(QMainWindow *window, const QString &path, QObject *context, const std::function<void(const PaneroPdfSigned::Answer &)> &done)
{
    PaneroPdfSigned::Answer answer;
    const QFileInfo file(path);
    QPointer<QObject> there(context);
    QPointer<QMainWindow> self(window);
    PaneroPopup popup(window, PaneroPopup::Warning, i18n("“%1” is digitally signed", file.fileName()),
                      i18n("Changing it makes the signature invalid. A copy leaves the signed PDF as it is."));
    popup.setObjectName(QStringLiteral("pdfSignedPopup"));
    popup.addButton(i18n("Cancel"), QIcon(), 3, PaneroPopup::Cancel);
    popup.addButton(i18n("Change This PDF"), QIcon(), 2, PaneroPopup::Secondary);
    popup.addButton(i18n("Save a Copy…"), QIcon(), 1, PaneroPopup::Primary);
    const int chosen = popup.run();
    if (!there)
        return;
    if (chosen == 2) {
        PaneroPdfSigned::known(path);
        answer.save = true;
    }
    if (chosen != 1 || !self) {
        done(answer);
        return;
    }
    PaneroSavePopup::Request request;
    request.title = i18n("Save a Copy");
    request.name = i18nc("@item file name: a changed copy of the PDF of this name", "%1 copy", file.completeBaseName());
    request.suffix = QStringLiteral("pdf");
    request.what = i18n("A copy with your changes");
    request.fileFolder = file.absolutePath();
    request.startFolder = file.absolutePath();
    request.settingsGroup = QStringLiteral("PDF");
    PaneroSavePopup::ask(self, request, [there, done](const PaneroSavePopup::Result &result) {
        if (!there)
            return;
        PaneroPdfSigned::Answer copy;
        copy.save = !result.files.isEmpty();
        copy.copy = result.files.value(0);
        copy.keepExisting = result.keepExisting;
        copy.replaced = result.replaced;
        done(copy);
    });
}
}

namespace PaneroPdfSigned
{
void ask(QMainWindow *window, const QString &path, const std::shared_ptr<PaneroPdfDocument> &document, QObject *context,
         const std::function<void(const Answer &)> &done)
{
    Answer goOn;
    goOn.save = true;
    if (!document || !window || s_known.contains(path)) {
        done(goOn);
        return;
    }
    auto *watcher = new QFutureWatcher<bool>(context);
    QPointer<QMainWindow> shown(window);
    QObject::connect(watcher, &QFutureWatcher<bool>::finished, context, [watcher, shown, path, context, done, goOn]() {
        const bool is = watcher->result();
        watcher->deleteLater();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: pdf signed %d", is ? 1 : 0);
        if (is && shown)
            askNow(shown, path, context, done);
        else
            done(goOn);
    });
    watcher->setFuture(QtConcurrent::run([document]() {
        return document->isDigitallySigned();
    }));
}

void known(const QString &path)
{
    s_known.insert(path);
}
}
