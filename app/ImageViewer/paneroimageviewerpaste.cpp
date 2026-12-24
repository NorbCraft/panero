/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Paste Edit to Marked Photos (PH-9, TOOLS-SPEC §4.3): Photos offers it and
// hands the photos over; the program asks once and does the work
// (PaneroPhotoEditPaste), so it goes on when the window closes.

#include "paneroimageviewer.h"
#include "panerostrip.h"
#include "panerotoolchrome.h"

#include <KLocalizedString>
#include <QAction>
#include <QApplication>
#include <QFileInfo>
#include <QTimer>

void PaneroImageViewer::updatePasteMarked()
{
    m_pasteMarked->setEnabled(!m_saving && m_previousEditSize.isValid() && !pasteTargets().isEmpty());
}

QStringList PaneroImageViewer::pasteTargets() const
{
    // in the strip's order; the photo the edit was made on has it already
    QStringList paths;
    for (const QString &path : m_session->paths()) {
        if (m_session->marks().contains(path) && !m_previousEditPaths.contains(path))
            paths.append(path);
    }
    return paths;
}

void PaneroImageViewer::pasteToMarked()
{
    if (m_saving || !m_previousEditSize.isValid())
        return;
    if (pasteTargets().isEmpty()) {
        m_notice->showMessage(i18n("Mark the photos to paste the edit to first."));
        return;
    }
    if (m_editing) {
        // Edit closes first: the photo being edited may be one of them. With
        // changes it asks; after a save, the edit just saved is the one pasted.
        if (!confirmLeave([this]() {
                endEdit();
                // after the save's own handling
                QTimer::singleShot(0, this, &PaneroImageViewer::pasteToMarked);
            }))
            return;
        endEdit();
    }
    const QStringList paths = pasteTargets();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: paste edit of %s to %d marked photos", qPrintable(m_previousEditName), int(paths.size()));
    // the markup belongs to the photo it was drawn on (PH-5)
    PaneroEditRecipe edit = m_previousEdit;
    edit.markup.clear();
    Q_EMIT pasteEditRequested(paths, edit, m_previousEditSize, m_previousEditName, m_saveOptions);
}

void PaneroImageViewer::refreshPhotoList()
{
    m_strip->setKeys(m_session->paths());
    applyRatingFilter();
    m_strip->setMarks(m_session->marks());
    m_strip->setCurrentRow(m_session->current());
    updateFileActions();
    updateStatus();
}

void PaneroImageViewer::photoCopied(const QString &original, const QString &copy)
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        auto *viewer = qobject_cast<PaneroImageViewer *>(window);
        if (!viewer)
            continue;
        const int row = viewer->m_session->paths().indexOf(original);
        if (row < 0 || viewer->m_session->paths().contains(copy))
            continue;
        viewer->m_session->insertAfter(row, copy);
        viewer->refreshPhotoList();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: pasted copy added %s", qPrintable(QFileInfo(copy).fileName()));
    }
}

void PaneroImageViewer::photoRemoved(const QString &path)
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        auto *viewer = qobject_cast<PaneroImageViewer *>(window);
        // a photo the viewer is deleting itself finishes that way
        if (!viewer || !viewer->m_session->paths().contains(path))
            continue;
        // being edited: it stays shown with its changes; Save says that it is gone
        if (viewer->m_editing && viewer->m_session->currentPath() == path)
            continue;
        if (!viewer->m_session->beginDelete(path))
            continue;
        viewer->finishDelete(path, true, false);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: photo left out %s", qPrintable(QFileInfo(path).fileName()));
    }
}

void PaneroImageViewer::showMessage(const QString &text)
{
    m_notice->showMessage(text);
}
