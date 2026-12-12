/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPREVIEW_H
#define PANEROPDFPREVIEW_H

#include "../Tools/paneropagerenderer.h"

/**
 * The PDF pages Quick View shows (TOOLS-SPEC §1.4), rendered by Panero PDF's
 * engine: the program asks the plugin (PaneroToolPlugin::pageRenderer()) and
 * no longer links Poppler itself. Runs on any thread; unit-tested.
 */
namespace PaneroPdfPreview
{
/// Page @p index of @p path within @p width pixels (and 3072 high, at most
/// 600 dpi); with @p includeLayout every page's size in points.
PaneroPageRenderer::Result render(const QString &path, int index, int width, bool includeLayout);

/// The renderer the plugin hands to Quick View.
class Renderer : public PaneroPageRenderer
{
public:
    Result renderPage(const QString &path, int index, int width, bool includeLayout) const override
    {
        return render(path, index, width, includeLayout);
    }
};
}

#endif // PANEROPDFPREVIEW_H
