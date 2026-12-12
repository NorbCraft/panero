/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPAGERENDERER_H
#define PANEROPAGERENDERER_H

#include <QImage>
#include <QSizeF>
#include <QString>
#include <QVector>

/**
 * The pages of a document for Quick View (TOOLS-SPEC §1.4), offered by a tool
 * plugin (PaneroToolPlugin::pageRenderer()), so the program itself does not
 * link the document library: Panero PDF renders the PDF pages Quick View
 * shows. Thread-safe: Quick View calls it on workers.
 */
class PaneroPageRenderer
{
public:
    struct Result {
        QImage page;
        QVector<QSizeF> pageSizes; ///< in points, with includeLayout
        int pageCount = 0;
        int pageIndex = 0; ///< the page rendered (the one asked for, within the document)
        QString title;
        QString error; ///< empty, or "open", "locked", "empty", "page", "render"
    };

    virtual ~PaneroPageRenderer() = default;
    /// Page @p index (0-based) of @p path within @p width pixels (and 3072 high);
    /// with @p includeLayout all page sizes too.
    virtual Result renderPage(const QString &path, int index, int width, bool includeLayout) const = 0;
};

#endif // PANEROPAGERENDERER_H
