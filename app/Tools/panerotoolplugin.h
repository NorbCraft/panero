/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLPLUGIN_H
#define PANEROTOOLPLUGIN_H

#include <QString>
#include <QStringList>
#include <QtPlugin>

class PaneroMediaProvider;
class PaneroPageRenderer;
class PaneroToolHost;

/**
 * A Panero tool loaded on first use (D-055, dev/ARCHITECTURE.md section 7): Panero PDF,
 * Panero Player and later Panero Text are Qt plugins (panero_pdf, panero_player, …) in
 * Panero's private plugin folder, under tools/. PaneroTools loads one the first time it
 * is asked to open something in it, so the main program's start time and memory do not
 * grow with the tools.
 *
 * The plugin's root object is a QObject that implements this interface. It must emit a
 * signal `idle()` when its last window closes: a Panero started only for the tool
 * (`panero --tool pdf`) then ends.
 */
class PaneroToolPlugin
{
public:
    virtual ~PaneroToolPlugin() = default;

    /// Opens @p paths in a window of the tool; with no paths, its start page.
    /// @p position is where to start: a page ("12") or a time ("90.5" seconds); empty
    /// for the beginning. Returns false when nothing could be opened.
    virtual bool open(const QStringList &paths, const QString &position) = 0;

    /// The tool's open windows; 0 when it is idle.
    virtual int windowCount() const = 0;

    /// Panero's Undo and Activity (panerotoolhost.h), given right after loading; it
    /// lives as long as the program.
    virtual void setHost(PaneroToolHost *host) = 0;
    /// The pages of the tool's documents for Quick View (paneropagerenderer.h), or
    /// none; it lives as long as the plugin, which stays loaded.
    virtual const PaneroPageRenderer *pageRenderer() const
    {
        return nullptr;
    }
    /// Video and audio for Quick View and Photos (Panero Player), or none.
    virtual const PaneroMediaProvider *mediaProvider() const
    {
        return nullptr;
    }
};

#define PaneroToolPlugin_iid "io.github.norbcraft.panero.ToolPlugin/4"
Q_DECLARE_INTERFACE(PaneroToolPlugin, PaneroToolPlugin_iid)

#endif // PANEROTOOLPLUGIN_H
