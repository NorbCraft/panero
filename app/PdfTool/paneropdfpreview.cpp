/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfpreview.h"

#include "paneropdfdocument.h"

namespace PaneroPdfPreview
{
PaneroPageRenderer::Result render(const QString &path, int index, int width, bool includeLayout)
{
    PaneroPageRenderer::Result r;
    PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
    const auto document = PaneroPdfDocument::open(path, QByteArray(), &status);
    if (!document) {
        const bool locked = status == PaneroPdfDocument::Status::NeedsPassword || status == PaneroPdfDocument::Status::WrongPassword;
        r.error = locked ? QStringLiteral("locked") : QStringLiteral("open");
        return r;
    }
    r.pageCount = document->pageCount();
    r.title = document->title();
    if (r.pageCount <= 0) {
        r.error = QStringLiteral("empty");
        return r;
    }
    if (includeLayout) {
        r.pageSizes.reserve(r.pageCount);
        for (int i = 0; i < r.pageCount; ++i) {
            const QSizeF size = document->pageSize(i);
            r.pageSizes.append(size.width() > 0 && size.height() > 0 ? size : QSizeF(595, 842));
        }
    }
    r.pageIndex = qBound(0, index, r.pageCount - 1);
    const QSizeF points = document->pageSize(r.pageIndex);
    if (points.width() <= 0 || points.height() <= 0) {
        r.error = QStringLiteral("page");
        return r;
    }
    // each page bounded, also unusually tall PDFs and HiDPI output
    const double dpi = qMin(600.0, 72.0 * qMin(qMin(width, 2048) / points.width(), 3072.0 / points.height()));
    r.page = document->render(r.pageIndex, dpi);
    if (r.page.isNull())
        r.error = QStringLiteral("render");
    return r;
}
}
