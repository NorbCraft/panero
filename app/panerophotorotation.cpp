/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophotorotation.h"
#include "ImageViewer/paneroimagerotate.h"
#include "ImageViewer/paneroimageviewer.h"

#include "Dialogs/paneromessage.h"
#include "JobMan/paneroundo.h"

#include <KLocalizedString>
#include <QCoreApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QWidget>
#include <QtConcurrentRun>

namespace
{
struct Outcome {
    QList<PaneroImageSave::Source> turned;
    QStringList refused; ///< "name: why"
};
}

void PaneroPhotoRotation::rotate(const QStringList &paths, int quarterTurns, QWidget *parent)
{
    if (paths.isEmpty())
        return;
    QPointer<QWidget> owner(parent);
    auto *watcher = new QFutureWatcher<Outcome>(qApp);
    QObject::connect(watcher, &QFutureWatcher<Outcome>::finished, qApp, [watcher, quarterTurns, owner]() {
        const Outcome outcome = watcher->result();
        watcher->deleteLater();
        for (const auto &source : outcome.turned)
            PaneroImageViewer::photoChanged(source.path);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: panel rotated %d photos, %d left unchanged", int(outcome.turned.size()), int(outcome.refused.size()));
        if (!outcome.turned.isEmpty()) {
            const auto turned = outcome.turned;
            const QString text = turned.size() == 1 ? i18nc("@action undo", "Und&o: Rotate %1", QFileInfo(turned.first().path).fileName())
                                                    : i18nc("@action undo", "Und&o: Rotate %1 Photos", turned.size());
            PaneroUndo::self()->recordCommand(text, [turned, quarterTurns]() {
                for (const auto &after : turned)
                    PaneroImageViewer::undoRotation(after, quarterTurns);
            });
        }
        if (!outcome.refused.isEmpty())
            PaneroMessage::errorList(owner, i18np("This photo was not rotated:", "These photos were not rotated:", outcome.refused.size()),
                                     outcome.refused, i18n("Rotate"));
    });
    watcher->setFuture(QtConcurrent::run([paths, quarterTurns]() {
        Outcome outcome;
        for (const QString &path : paths) {
            const QString name = QFileInfo(path).fileName();
            const auto source = PaneroImageSave::inspect(path, false);
            if (source.path.isEmpty()) {
                outcome.refused << i18nc("file name: reason", "%1: it is in a network or cloud folder; open it in Photos", name);
                continue;
            }
            // inspect() has planned it (PaneroImageRotate::plan()).
            if (!source.rotateInPlace) {
                outcome.refused << i18nc("file name: reason", "%1: %2", name, source.rotateReason);
                continue;
            }
            const auto result = PaneroImageRotate::rotate(source, quarterTurns);
            if (!result.error.isEmpty())
                outcome.refused << i18nc("file name: reason", "%1: %2", name, result.error);
            else
                outcome.turned << result.after;
        }
        return outcome;
    }));
}
