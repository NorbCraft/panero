/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfphotopage.h"
#include "../ToolKit/paneroimagefile.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>

namespace PaneroPdfPhotoPage
{
namespace
{
const char *const Suffixes[] = {"jpg", "jpeg", "jpe", "jfif", "png", "webp", "tif", "tiff", "bmp", "dib", "gif"};
}

QStringList nameFilters()
{
    QStringList filters;
    for (const char *suffix : Suffixes) {
        const QString text = QString::fromLatin1(suffix);
        filters << QStringLiteral("*.") + text << QStringLiteral("*.") + text.toUpper();
    }
    return filters;
}

bool isPhoto(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    for (const char *known : Suffixes) {
        if (suffix == QLatin1String(known))
            return true;
    }
    return false;
}

QString write(const QString &photo, QSizeF pageSize, const QString &output, double marginMm, int ppi)
{
    const QString name = QFileInfo(photo).fileName();
    QImageReader reader(photo);
    paneroPrepareReader(reader, photo);
    reader.setAutoTransform(true); // as the camera held it
    QImage image = reader.read();
    if (image.isNull())
        return i18n("“%1” is not a photo Panero can read.", name);
    if (pageSize.isEmpty())
        pageSize = QPageSize(QPageSize::A4).size(QPageSize::Point);
    const bool landscape = image.width() > image.height();
    if (landscape != (pageSize.width() > pageSize.height()))
        pageSize.transpose();

    QPdfWriter writer(output);
    writer.setCreator(QStringLiteral("Panero"));
    writer.setTitle(QFileInfo(photo).completeBaseName());
    writer.setResolution(ppi);
    // the page is portrait or landscape by its own size; no margins of the writer's own
    writer.setPageLayout(QPageLayout(QPageSize(pageSize, QPageSize::Point, QString(), QPageSize::ExactMatch), QPageLayout::Portrait, QMarginsF()));

    // in the writer's pixels: the page, the margin, the box for the photo
    const QSizeF page(pageSize.width() * ppi / 72.0, pageSize.height() * ppi / 72.0);
    const double margin = marginMm / 25.4 * ppi;
    const QSizeF box(qMax(1.0, page.width() - 2 * margin), qMax(1.0, page.height() - 2 * margin));
    QSizeF fitted = QSizeF(image.size()).scaled(box, Qt::KeepAspectRatio);
    // never enlarged: a small photo keeps its pixels (shown bigger on the page)
    if (fitted.width() < image.width()) {
        image = image.scaled(fitted.toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    // transparent parts on white, so the photo is stored without an alpha channel
    if (image.hasAlphaChannel()) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        QPainter painter(&flat);
        painter.drawImage(0, 0, image);
        painter.end();
        image = flat;
    }
    QPainter painter;
    if (!painter.begin(&writer))
        return i18n("The page for “%1” could not be written.", name);
    const QRectF target((page.width() - fitted.width()) / 2, (page.height() - fitted.height()) / 2, fitted.width(), fitted.height());
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, image);
    if (!painter.end())
        return i18n("The page for “%1” could not be written.", name);
    return QString();
}
}
