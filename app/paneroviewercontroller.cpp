/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroviewercontroller.h"

#include "FileSystem/filesystem.h"
#include "FileSystem/paneroslowpaths.h"
#include "ImageViewer/paneroimageviewer.h"
#include "ToolKit/panerofilesession.h"
#include "JobMan/jobman.h"
#include "JobMan/krjob.h"
#include "JobMan/paneroundo.h"
#include "Panel/PanelView/krview.h"
#include "Panel/PanelView/krviewitem.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "krglobal.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "panerophotoeditpaste.h"

#include <KLocalizedString>
#include <KStartupInfo>
#include <KWindowSystem>
#include <QAction>
#include <QGuiApplication>
#include <QWindow>
#include <QCoreApplication>
#include <QFileInfo>

PaneroViewerController *PaneroViewerController::open(const QStringList &paths, int start, ListPanel *source,
                                                     const QString &activationToken)
{
    auto *controller = new PaneroViewerController(paths, start, source);
    PaneroImageViewer *window = controller->m_window;
    window->showViewer();
    // The window comes to the front and takes the focus (H8). A launch from
    // another process passes its token, so focus-stealing prevention lets
    // the window through as the answer to the user's click.
    if (!activationToken.isEmpty()) {
        if (QGuiApplication::platformName() == QLatin1String("wayland"))
            KWindowSystem::setCurrentXdgActivationToken(activationToken);
        else if (QGuiApplication::platformName() == QLatin1String("xcb"))
            KStartupInfo::setNewStartupId(window->windowHandle(), activationToken.toUtf8());
    }
    window->raise();
    window->activateWindow();
    return controller;
}

PaneroViewerController::PaneroViewerController(const QStringList &paths, int start, ListPanel *source)
{
    m_session = new PaneroFileSession(paths, start, this);
    m_window = new PaneroImageViewer(m_session);
    // The window deletes itself when closed and takes the controller with it.
    setParent(m_window);
    connect(m_window, &PaneroImageViewer::deleteRequested, this, &PaneroViewerController::deletePhoto);
    connect(m_window, &PaneroImageViewer::trashManyRequested, this, &PaneroViewerController::deletePhotos);
    // Panero (D-046): Undo of a trash brings the photo back into the viewer
    connect(PaneroUndo::self(), &PaneroUndo::undone, m_window, &PaneroImageViewer::restoreTrashed);
    // Panero's one Undo (Ctrl+Z), from the panel and from Open With alike;
    // a photo turned in the viewer is one of its steps.
    auto *undo = PaneroUndo::self();
    auto *undoAction = new QAction(QIcon::fromTheme(QStringLiteral("edit-undo")), undo->undoText(), m_window);
    undoAction->setShortcut(QKeySequence::Undo);
    undoAction->setEnabled(undo->isUndoAvailable());
    connect(undoAction, &QAction::triggered, undo, &PaneroUndo::undo);
    connect(undo, &PaneroUndo::undoAvailable, undoAction, &QAction::setEnabled);
    connect(undo, &PaneroUndo::undoTextChanged, undoAction, &QAction::setText);
    m_window->setUndoAction(undoAction);
    connect(m_window, &PaneroImageViewer::photoRotated, this, [](const QString &path, int turns, const PaneroImageSave::Source &after) {
        PaneroUndo::self()->recordCommand(i18nc("@action undo", "Und&o: Rotate %1", QFileInfo(path).fileName()),
                                          [after, turns]() { PaneroImageViewer::undoRotation(after, turns); });
    });
    // Paste Edit to Marked Photos (PH-9): the program asks and does the work
    connect(m_window, &PaneroImageViewer::pasteEditRequested, this,
            [this](const QStringList &paths, const PaneroEditRecipe &recipe, const QSize &recipeSize, const QString &fromName,
                   const PaneroImageSave::Options &saved) {
                PaneroPhotoEditPaste::start(m_window, paths, recipe, recipeSize, fromName, saved);
            });
    if (source)
        connectPanel(source);
    else
        connectStandalone();
}

void PaneroViewerController::connectPanel(ListPanel *source)
{
    m_source = source;
    // the files Print saved (the window stays; Panero comes forward)
    connect(m_window, &PaneroImageViewer::showInManager, this,
            [](const QString &path, const QSet<QString> &marks) { reveal(path, marks, Where::NewTab); });
    m_folder = source->virtualPath();
    syncMarksFromPanel();
    connect(source->view->op(), &KrViewOperator::selectionChanged, this, &PaneroViewerController::syncMarksFromPanel);
    connect(m_window, &PaneroImageViewer::markChanged, this, &PaneroViewerController::markInPanel);
    connect(m_window, &PaneroImageViewer::finished, this, &PaneroViewerController::returnToPanel);
}

void PaneroViewerController::reveal(const QString &path, const QSet<QString> &marks, Where where)
{
    if (!MAIN_VIEW)
        return;
    const QUrl photo = QUrl::fromLocalFile(path);
    const QUrl folder = QUrl::fromLocalFile(QFileInfo(path).path());
    // The tabs that are open stay as they are (owner, 0.12.0~dev.1): the folder shows in a
    // tab that has it already, or in a new one.
    if (where == Where::NewTab) {
        PanelManager *manager = LEFT_MNG->isHidden() ? RIGHT_MNG : LEFT_MNG;
        int tab = manager->findTab(folder);
        if (tab < 0 && manager == LEFT_MNG && !RIGHT_MNG->isHidden() && (tab = RIGHT_MNG->findTab(folder)) >= 0)
            manager = RIGHT_MNG;
        if (tab >= 0)
            manager->setActiveTab(tab);
        else
            manager->slotNewTab(folder);
        manager->currentPanel()->gui->slotFocusOnMe();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: reveal tab=%s\n", tab >= 0 ? "open" : "new");
    }
    ListPanel *panel = MAIN_VIEW->activePanel()->gui;
    if (panel->isLocked() && !panel->virtualPath().matches(folder, QUrl::StripTrailingSlash)) {
        panel->manager()->newTab(folder);
        panel = MAIN_VIEW->activePanel()->gui;
    }

    const auto selectPhoto = [panel, photo, marks]() {
        for (const QString &marked : marks) {
            if (KrViewItem *item = panel->view->findItemByUrl(QUrl::fromLocalFile(marked)))
                item->setSelected(true);
        }
        if (KrViewItem *item = panel->view->findItemByUrl(photo))
            panel->view->setCurrentKrViewItem(item);
        panel->slotFocusOnMe();
        panel->view->widget()->setFocus();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: reveal folder=%s current=%s selected=%d side=%s\n", qPrintable(panel->virtualPath().toLocalFile()),
                    qPrintable(panel->view->getCurrentItem()), int(panel->view->numSelected()), panel->manager()->isLeft() ? "left" : "right");
    };
    if (panel->virtualPath().matches(folder, QUrl::StripTrailingSlash)) {
        selectPhoto();
    } else {
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = QObject::connect(panel, &ListPanel::pathChanged, panel, [panel, folder, selectPhoto, connection](const QUrl &current) {
            if (current.matches(folder, QUrl::StripTrailingSlash)) {
                QObject::disconnect(*connection);
                QTimer::singleShot(0, panel, selectPhoto);
            }
        });
        panel->func->openUrl(folder, photo.fileName());
    }
    krMainWindow->show();
    krMainWindow->raise();
    krMainWindow->activateWindow();
}

void PaneroViewerController::connectStandalone()
{
    m_window->enableShowInManager();
    connect(m_window, &PaneroImageViewer::showInManager, this, &PaneroViewerController::showInManager);
}

void PaneroViewerController::syncMarksFromPanel()
{
    if (!m_source || !m_source->virtualPath().matches(m_folder, QUrl::StripTrailingSlash))
        return;
    QSet<QString> marks;
    for (const QUrl &selected : m_source->view->selectedUrls())
        marks.insert(selected.toLocalFile());
    m_window->setMarkedPhotos(marks);
}

void PaneroViewerController::markInPanel(const QString &path, bool marked)
{
    if (!m_source)
        return;
    if (KrViewItem *item = m_source->view->findItemByUrl(QUrl::fromLocalFile(path)))
        item->setSelected(marked);
}

void PaneroViewerController::deletePhoto(const QString &path)
{
    const QUrl target = QUrl::fromLocalFile(path);
    const bool trash = !PaneroSlowPaths::isSlowPath(path);
    // The confirmation runs a nested event loop; the window may close meanwhile.
    const QPointer<PaneroViewerController> alive(this);
    const bool confirmed = ListPanelFunc::confirmImageDeletion(m_window, path, trash);
    if (!alive)
        return;
    if (!confirmed) {
        m_window->finishDelete(path, false);
        return;
    }
    // A single photo, independent of the panel's marks and cursor.
    ListPanelFunc *owner = m_source ? m_source->func : (MAIN_VIEW ? MAIN_VIEW->activePanel()->gui->func : nullptr);
    KrJob *job = owner ? owner->files()->createDeleteJob({target}, trash) : KrJob::createDeleteJob({target}, trash);
    const QPointer<PaneroImageViewer> window(m_window);
    connect(job, &KrJob::terminated, this, [window, path](KrJob *finishedJob) {
        KJob *result = finishedJob->kioJob();
        if (window)
            window->finishDelete(path, result && !result->error());
    });
    Q_EMIT jobStarted(job);
    krJobMan->manageJob(job);
}

void PaneroViewerController::deletePhotos(const QStringList &paths)
{
    // local photos only reach here (Similar Photos reads local folders)
    QList<QUrl> targets;
    for (const QString &path : paths)
        targets.append(QUrl::fromLocalFile(path));
    const QPointer<PaneroViewerController> alive(this);
    const bool confirmed = ListPanelFunc::confirmImageDeletion(m_window, paths, true);
    if (!alive || !confirmed)
        return;
    ListPanelFunc *owner = m_source ? m_source->func : (MAIN_VIEW ? MAIN_VIEW->activePanel()->gui->func : nullptr);
    KrJob *job = owner ? owner->files()->createDeleteJob(targets, true) : KrJob::createDeleteJob(targets, true);
    const QPointer<PaneroImageViewer> window(m_window);
    connect(job, &KrJob::terminated, this, [window, paths](KrJob *) {
        if (window)
            window->finishTrashMany(paths);
    });
    Q_EMIT jobStarted(job);
    krJobMan->manageJob(job);
}

void PaneroViewerController::returnToPanel()
{
    if (QCoreApplication::closingDown() || !MAIN_VIEW)
        return;
    ListPanel *target = m_source ? m_source.data() : MAIN_VIEW->activePanel()->gui;
    auto *manager = static_cast<PanelManager *>(target->manager());
    for (int i = 0; i < manager->tabCount(); ++i) {
        if (manager->tabAt(i) == target) {
            MAIN_VIEW->slotSetActiveManager(manager);
            manager->setActiveTab(i);
            break;
        }
    }

    const QStringList &paths = m_session->paths();
    if (paths.isEmpty()) {
        Q_EMIT target->signalStatus(i18n("No photos remain in the viewer."));
    } else if (!target->virtualPath().matches(m_folder, QUrl::StripTrailingSlash)) {
        target->func->openUrl(m_folder, QUrl::fromLocalFile(m_session->currentPath()).fileName());
    } else {
        // The closest remaining photo in the viewer's order.
        for (const QString &path : m_session->byDistanceFrom(m_session->current())) {
            if (KrViewItem *item = target->view->findItemByUrl(QUrl::fromLocalFile(path))) {
                target->view->setCurrentKrViewItem(item);
                break;
            }
        }
    }
    target->slotFocusOnMe();
    target->view->widget()->setFocus();
    // Closing the viewer (Esc or a double-click) goes back to Panero.
    if (krMainWindow) {
        krMainWindow->raise();
        krMainWindow->activateWindow();
    }
}
