/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Similar Photos (PH-8, TOOLS-SPEC §4.3): a mode of Photos. The panel
// (PaneroSimilarMode) finds the groups and suggests the sharpest; "Keep the
// Best" marks the others here (and in the panel's marks); the marked photos
// go to the Trash in one step, which Undo brings back.

#include "paneroimageviewer.h"
#include "paneroimageinfo.h"
#include "paneroimagesimilarmode.h"
#include "panerophotostrip.h"
#include "panerostrip.h"
#include "panerotoolchrome.h"
#include "panerotoolheader.h"
#include "../Tools/paneromediaview.h"

#include <KLocalizedString>
#include <QAction>
#include <QDockWidget>
#include <QFileInfo>
#include <QPointer>

void PaneroImageViewer::setupSimilar()
{
    m_similarAction = new QAction(i18n("Find Similar Photos"), this);
    m_similarAction->setToolTip(i18n("Group the photos taken within seconds of each other and keep the sharpest"));
    connect(m_similarAction, &QAction::triggered, this, &PaneroImageViewer::beginSimilar);
}

bool PaneroImageViewer::similarActive() const
{
    return m_similarMode && m_similarMode->active();
}

void PaneroImageViewer::beginSimilar()
{
    if (m_editing || m_printing || m_saving || m_session->count() < 2 || similarActive())
        return;
    stopSlideshow();
    if (m_videoView && m_videoOpen)
        m_videoView->setPaused(true);
    if (!m_similarMode) {
        m_similarMode = new PaneroSimilarMode(this);
        connect(m_similarMode, &PaneroSimilarMode::leaveRequested, this, &PaneroImageViewer::endSimilar);
        connect(m_similarMode, &PaneroSimilarMode::showRequested, this, [this](const QString &path) {
            const int row = m_session->paths().indexOf(path);
            if (row >= 0)
                openPhoto(row);
        });
        connect(m_similarMode, &PaneroSimilarMode::markRequested, this, [this](const QStringList &mark, const QStringList &unmark) {
            setMarked(mark, true);
            setMarked(unmark, false);
        });
        connect(m_similarMode, &PaneroSimilarMode::trashRequested, this, &PaneroImageViewer::trashMarked);
    }
    setImmersive(false);
    m_infoBeforeSimilar = m_infoPane->isVisible();
    m_infoPane->hide();
    m_toolbar->hide();
    m_strip->show();
    // the folder's videos (PH-1) are not compared
    QStringList photos;
    for (const QString &path : m_session->paths()) {
        if (!isVideoName(path))
            photos.append(path);
    }
    m_similarMode->begin(photos);
    m_similarMode->setMarks(m_session->marks());
    updateFileActions();
}

void PaneroImageViewer::endSimilar()
{
    if (!similarActive())
        return;
    m_similarMode->end();
    m_toolbar->show();
    if (m_infoBeforeSimilar)
        m_infoPane->show();
    updateStrip();
    updateFileActions();
    if (isFullScreen())
        setImmersive(true);
}

void PaneroImageViewer::setMarked(const QStringList &paths, bool marked)
{
    for (const QString &path : paths) {
        const int row = m_session->paths().indexOf(path);
        if (row >= 0 && m_session->isMarked(row) != marked)
            toggleMark(row);
    }
}

void PaneroImageViewer::trashMarked()
{
    if (m_editing || m_saving || m_session->deletePending())
        return;
    QStringList paths;
    for (const QString &path : m_session->paths()) {
        if (m_session->marks().contains(path))
            paths.append(path);
    }
    if (paths.isEmpty())
        return;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: trash marked photos=%d", int(paths.size()));
    Q_EMIT trashManyRequested(paths);
}

void PaneroImageViewer::finishTrashMany(const QStringList &paths)
{
    // one at a time through the session, as single deletions; gone ones only
    QPointer<PaneroImageViewer> self(this);
    QStringList gone;
    for (const QString &path : paths) {
        if (!self)
            return;
        if (QFileInfo::exists(path) || !m_session->beginDelete(path))
            continue;
        gone.append(path);
        finishDelete(path, true);
    }
    if (!self)
        return;
    if (similarActive())
        m_similarMode->removePhotos(gone);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: trash marked done removed=%d", int(gone.size()));
    if (!gone.isEmpty())
        m_notice->showMessage(i18np("1 photo moved to the Trash; Undo (Ctrl+Z) brings it back.",
                                    "%1 photos moved to the Trash; Undo (Ctrl+Z) brings them back.", gone.size()));
}
