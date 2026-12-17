/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Convert & Resize (PH-3, TOOLS-SPEC §4.2): a mode of Photos. The window
// shows the panel (PaneroConvertMode) and asks where the new files go (the
// kit's Save popup); the program does the work (PaneroPhotoConvert), so it
// goes on when the window closes.

#include "paneroimageviewer.h"
#include "paneroconvertmode.h"
#include "paneroimageinfo.h"
#include "panerosavepopup.h"
#include "panerostrip.h"
#include "panerotoolchrome.h"
#include "panerotoolheader.h"
#include "panerotoolicons.h"

#include <KLocalizedString>
#include <QAction>
#include <QFileInfo>
#include <QPointer>

void PaneroImageViewer::setupConvert()
{
    m_convertAction = m_toolbar->addCommand(QStringLiteral("convert"), PaneroToolHeader::Group::Change,
                                            PaneroToolIcons::icon(QStringLiteral("transform-scale")),
                                            i18nc("@action menu text; && is one &", "Convert && Resize"));
    m_convertAction->setToolTip(i18n("Convert & Resize the marked photos, or this one: another format, a smaller size"));
    connect(m_convertAction, &QAction::triggered, this, &PaneroImageViewer::beginConvert);
}

bool PaneroImageViewer::converting() const
{
    return m_convertMode && m_convertMode->active();
}

QStringList PaneroImageViewer::convertTargets() const
{
    // the marked photos in the strip's order, or the one shown
    QStringList paths;
    for (const QString &path : m_session->paths()) {
        if (m_session->marks().contains(path))
            paths.append(path);
    }
    if (paths.isEmpty() && m_session->current() >= 0)
        paths.append(m_session->currentPath());
    return paths;
}

void PaneroImageViewer::beginConvert()
{
    if (m_editing || m_printing || m_saving || m_session->current() < 0 || converting())
        return;
    stopSlideshow();
    endSimilar();
    if (!m_convertMode) {
        m_convertMode = new PaneroConvertMode(this);
        connect(m_convertMode, &PaneroConvertMode::leaveRequested, this, &PaneroImageViewer::endConvert);
        connect(m_convertMode, &PaneroConvertMode::convertRequested, this, &PaneroImageViewer::askConvert);
    }
    // the panel and the bars, as Edit and Print
    setImmersive(false);
    m_infoBeforeConvert = m_infoPane->isVisible();
    m_infoPane->hide();
    m_toolbar->hide();
    // the marks choose the photos
    m_strip->show();
    m_convertMode->begin(convertTargets(), m_session->currentPath());
    updateFileActions();
}

void PaneroImageViewer::endConvert()
{
    if (!converting())
        return;
    m_convertMode->end();
    m_toolbar->show();
    if (m_infoBeforeConvert)
        m_infoPane->show();
    updateStrip();
    updateFileActions();
    if (isFullScreen())
        setImmersive(true);
}

void PaneroImageViewer::askConvert()
{
    const QStringList paths = convertTargets();
    if (paths.isEmpty())
        return;
    const auto settings = m_convertMode->settings();
    PaneroSavePopup::Request request;
    request.title = paths.size() == 1 ? i18n("Convert %1", QFileInfo(paths.first()).fileName())
                                      : i18np("Convert %1 Photo", "Convert %1 Photos", paths.size());
    request.action = i18n("Convert");
    request.name = i18nc("@item the folder for converted photos", "Converted");
    request.count = int(paths.size());
    request.what = i18np("%1 photo", "%1 photos", paths.size());
    const QString folder = QFileInfo(paths.first()).absolutePath();
    if (QFileInfo(folder).isWritable())
        request.fileFolder = folder;
    // next to the photos first (TOOLS-SPEC §4.2), not where the last ones went
    request.startFolder = request.fileFolder;
    request.settingsGroup = QStringLiteral("Image Viewer Convert");
    request.folder = true;
    QPointer<PaneroImageViewer> self(this);
    PaneroSavePopup::ask(this, request, [self, paths, settings](const PaneroSavePopup::Result &result) {
        if (!self || result.files.isEmpty())
            return;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: convert into %s photos=%d", qPrintable(result.files.first()), int(paths.size()));
        self->endConvert();
        self->m_notice->showMessage(i18np("Converting %1 photo; Activity shows how far it is.",
                                          "Converting %1 photos; Activity shows how far they are.", paths.size()));
        Q_EMIT self->convertRequested(paths, settings, result.files.first());
    });
}
