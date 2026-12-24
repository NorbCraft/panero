/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintrender.h"

#include "../ImageViewer/paneroeditrecipe.h"
#include "../ImageViewer/paneroimagedecoder.h"
#include "../ImageViewer/paneroimagemetadata.h"
#include "../ImageViewer/paneroimagesaver.h"

#include <KLocalizedString>

#include <QColorSpace>
#include <QDir>
#include <QFileInfo>
#include <QImageWriter>
#include <QPainter>
#include <QPdfWriter>
#include <QPrintEngine>
#include <QPrinter>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace
{
constexpr double mmPerInch = 25.4;

void toSrgb(QImage &image)
{
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb))
        image.convertToColorSpace(QColorSpace::SRgb);
}

QPageLayout pageLayout(const PaneroPrintLayout &layout)
{
    return QPageLayout(layout.paper.pageSize(), layout.landscapePaper ? QPageLayout::Landscape : QPageLayout::Portrait,
                       QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
}

/// Thin corner marks outside each frame, where the cut goes.
void paintGuides(QPainter &painter, const QRectF &frame)
{
    constexpr double gap = 1, length = 3;
    painter.save();
    painter.setPen(QPen(QColor(150, 150, 150), 0.1));
    const double l = frame.left(), r = frame.right(), t = frame.top(), b = frame.bottom();
    const QLineF lines[] = {
        {l, t - gap, l, t - gap - length}, {l - gap, t, l - gap - length, t},
        {r, t - gap, r, t - gap - length}, {r + gap, t, r + gap + length, t},
        {l, b + gap, l, b + gap + length}, {l - gap, b, l - gap - length, b},
        {r, b + gap, r, b + gap + length}, {r + gap, b, r + gap + length, b},
    };
    painter.drawLines(lines, 8);
    painter.restore();
}

/// Paints in mm with text at a size in mm (fonts do not follow the scale
/// the same way on every device).
/// Paints every sheet. With @p turnedOnWidthMm (a landscape sheet on a
/// portrait page of that width) each sheet is turned a quarter clockwise:
/// its left edge lies on the page's top, its top on the page's right.
bool paintAll(QPainter &painter, const PaneroPrintLayout &layout, const PaneroPrintRender::Images &images, double dotsPerMm,
              const std::function<bool()> &newPage, double turnedOnWidthMm = 0)
{
    for (int sheet = 0; sheet < layout.sheets; ++sheet) {
        if (sheet > 0 && !newPage())
            return false;
        painter.save();
        painter.scale(dotsPerMm, dotsPerMm);
        if (turnedOnWidthMm > 0) {
            painter.translate(turnedOnWidthMm, 0);
            painter.rotate(90);
        }
        PaneroPrintRender::paintSheet(painter, layout, sheet, images);
        painter.restore();
    }
    return true;
}
}

namespace PaneroPrintRender
{
Photo load(const QString &path, const QSize &bounds)
{
    Photo photo;
    PaneroImageFrame frame = PaneroImageDecoder::decode(path, bounds, true);
    if (frame.status != PaneroImageFrame::Status::Ready || frame.image.isNull()) {
        photo.error = frame.error.isEmpty() ? i18n("%1 could not be read.", QFileInfo(path).fileName()) : frame.error;
        return photo;
    }
    QImage image = frame.image;
    toSrgb(image);
    const QSize full = frame.originalSize.isEmpty() ? image.size() : frame.originalSize;
    PaneroEditRecipe recipe;
    if (PaneroImageSave::isRaw(path) && PaneroImageMetadata::readRecipe(path + QStringLiteral(".xmp"), recipe)) {
        // The print has its own size: the edit's Resize and DPI are left out.
        recipe.resizeWidth = 0;
        recipe.dpi = 0;
        const double scale = double(full.width()) / image.width();
        QImage edited = bounds.isEmpty() ? PaneroImageOps::render(image, recipe) : PaneroImageOps::apply(image, recipe);
        if (!edited.isNull()) {
            image = edited;
            photo.edited = true;
            photo.pixels = QSize(int(std::lround(image.width() * scale)), int(std::lround(image.height() * scale)));
        }
    }
    if (photo.pixels.isEmpty())
        photo.pixels = full;
    if (image.hasAlphaChannel()) {
        // Transparent parts print as white paper.
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        flat.setColorSpace(image.colorSpace());
        QPainter p(&flat);
        p.drawImage(0, 0, image);
        p.end();
        image = flat;
    } else if (image.format() != QImage::Format_RGB32) {
        image = image.convertToFormat(QImage::Format_RGB32);
    }
    photo.image = image;
    return photo;
}

QImage cut(const QImage &photo, const PaneroPrintItem &item, double ppi, bool wholeFrame)
{
    if (photo.isNull())
        return QImage();
    const QRectF area = item.imageRectMm();
    // Never more pixels than the photo has (no enlarging), at most @p ppi.
    const double use = std::min(ppi, item.ppi() > 0 ? item.ppi() : ppi);
    const QSize target(std::max(1, int(std::lround(area.width() / mmPerInch * use))),
                       std::max(1, int(std::lround(area.height() / mmPerInch * use))));
    // The print crop as Edit makes it (D-053): turns, flips, the angle and
    // the frame, then one smooth scaling to the print size.
    QImage part = PaneroImageOps::geometry(photo, item.recipe());
    if (part.isNull())
        return QImage();
    part = part.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (part.format() != QImage::Format_RGB32)
        part = part.convertToFormat(QImage::Format_RGB32);
    part.setColorSpace(QColorSpace::SRgb);
    if (!wholeFrame || !item.fit) {
        const int dpm = int(std::lround(use / 0.0254));
        part.setDotsPerMeterX(dpm);
        part.setDotsPerMeterY(dpm);
        return part;
    }
    const QSizeF frame = item.frameMm();
    const QSize canvas(std::max(1, int(std::lround(frame.width() / mmPerInch * use))),
                       std::max(1, int(std::lround(frame.height() / mmPerInch * use))));
    QImage whole(canvas, QImage::Format_RGB32);
    whole.fill(Qt::white);
    whole.setColorSpace(QColorSpace::SRgb);
    const int dpm = int(std::lround(use / 0.0254));
    whole.setDotsPerMeterX(dpm);
    whole.setDotsPerMeterY(dpm);
    QPainter p(&whole);
    p.drawImage(QPointF((canvas.width() - part.width()) / 2.0, (canvas.height() - part.height()) / 2.0), part);
    p.end();
    return whole;
}

void paintSheet(QPainter &painter, const PaneroPrintLayout &layout, int sheet, const Images &images)
{
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::Antialiasing);
    if (layout.cutGuides)
        for (const auto &p : layout.placements)
            if (p.sheet == sheet)
                paintGuides(painter, layout.rectMm(p));
    for (const auto &p : layout.placements) {
        if (p.sheet != sheet)
            continue;
        const PaneroPrintItem *item = layout.item(p.item);
        if (!item)
            continue;
        const QImage image = images.byItem.value(p.item);
        if (image.isNull())
            continue;
        const QRectF rect = layout.rectMm(p);
        painter.save();
        painter.translate(rect.topLeft());
        if (p.turned) {
            // Turned a quarter clockwise: the frame's width runs down the paper.
            painter.translate(rect.width(), 0);
            painter.rotate(90);
        }
        painter.drawImage(item->imageRectMm(), image);
        painter.restore();
    }
    painter.restore();
}

Images prepare(const PaneroPrintLayout &layout, const Progress &progress, QString *error, bool wholeFrame, double ppi)
{
    Images images;
    int done = 0;
    for (const auto &item : layout.items) {
        bool used = false;
        for (const auto &p : layout.placements)
            used = used || p.item == item.id;
        if (!used)
            continue;
        if (progress && !progress(done, layout.items.size()))
            return Images();
        const Photo photo = load(item.path, QSize());
        if (photo.image.isNull()) {
            if (error)
                *error = photo.error;
            return Images();
        }
        images.byItem.insert(item.id, cut(photo.image, item, ppi, wholeFrame));
        ++done;
    }
    return images;
}

QString writePdf(const PaneroPrintLayout &layout, const QString &file, const Progress &progress, double ppi, const QString &title)
{
    QString error;
    const Images images = prepare(layout, progress, &error, false, ppi);
    if (images.byItem.isEmpty())
        return error.isEmpty() ? i18n("Cancelled.") : error;
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return i18n("Could not write %1: %2", file, out.errorString());
    {
        QPdfWriter pdf(&out);
        pdf.setCreator(QStringLiteral("Panero"));
        pdf.setTitle(title.isEmpty() ? QFileInfo(file).completeBaseName() : title);
        pdf.setResolution(int(PaneroPrintLayout::outputPpi));
        pdf.setPageLayout(pageLayout(layout));
        QPainter painter;
        if (!painter.begin(&pdf))
            return i18n("Could not write %1.", file);
        const double dotsPerMm = pdf.resolution() / mmPerInch;
        paintAll(painter, layout, images, dotsPerMm, [&pdf]() {
            return pdf.newPage();
        });
        painter.end();
    }
    if (!out.commit())
        return i18n("Could not write %1: %2", file, out.errorString());
    return QString();
}

QString freeName(const QString &folder, const QString &baseName, const QString &suffix)
{
    const QDir dir(folder);
    QString name = baseName + QLatin1Char('.') + suffix;
    for (int n = 2; dir.exists(name); ++n)
        name = QStringLiteral("%1 (%2).%3").arg(baseName).arg(n).arg(suffix);
    return dir.filePath(name);
}

namespace
{
QString saveJpeg(const QImage &image, const QString &path)
{
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return i18n("Could not write %1: %2", path, out.errorString());
    QImageWriter writer(&out, "jpeg");
    writer.setQuality(95);
    if (!writer.write(image)) {
        out.cancelWriting();
        return i18n("Could not write %1: %2", path, writer.errorString());
    }
    if (!out.commit())
        return i18n("Could not write %1: %2", path, out.errorString());
    return QString();
}
}

QStringList plannedNames(const QString &folder, const QString &name, const QString &suffix, int count)
{
    const QDir dir(folder);
    QStringList files;
    if (count == 1)
        files << dir.filePath(name + QLatin1Char('.') + suffix);
    for (int n = 1; count > 1 && n <= count; ++n)
        files << dir.filePath(QStringLiteral("%1 %2.%3").arg(name).arg(n).arg(suffix));
    return files;
}

int imageCount(const PaneroPrintLayout &layout, bool sheets)
{
    return sheets ? layout.sheets : int(layout.items.size());
}

QString writeImages(const PaneroPrintLayout &layout, const QStringList &files, bool sheets, bool keepExisting, const Progress &progress,
                    QStringList *written)
{
    if (files.size() < imageCount(layout, sheets))
        return i18n("Not enough file names for the photos.");
    // The chosen name, or a free one beside it when an existing file stays.
    const auto target = [keepExisting](const QString &file) {
        const QFileInfo info(file);
        return keepExisting ? freeName(info.absolutePath(), info.completeBaseName(), info.suffix()) : file;
    };
    QString error;
    const Images images = prepare(layout, progress, &error, !sheets);
    if (images.byItem.isEmpty())
        return error.isEmpty() ? i18n("Cancelled.") : error;
    if (!sheets) {
        for (int index = 0; index < layout.items.size(); ++index) {
            const PaneroPrintItem &item = layout.items.at(index);
            if (!images.byItem.contains(item.id))
                continue;
            const QString path = target(files.at(index));
            error = saveJpeg(images.byItem.value(item.id), path);
            if (!error.isEmpty())
                return error;
            if (written)
                written->append(path);
        }
        return QString();
    }
    const double dotsPerMm = PaneroPrintLayout::outputPpi / mmPerInch;
    const QSizeF paper = layout.paperMm();
    const QSize size(int(std::lround(paper.width() * dotsPerMm)), int(std::lround(paper.height() * dotsPerMm)));
    for (int sheet = 0; sheet < layout.sheets; ++sheet) {
        QImage page(size, QImage::Format_RGB32);
        page.fill(Qt::white);
        page.setColorSpace(QColorSpace::SRgb);
        const int dpm = int(std::lround(PaneroPrintLayout::outputPpi / 0.0254));
        page.setDotsPerMeterX(dpm);
        page.setDotsPerMeterY(dpm);
        QPainter painter(&page);
        painter.scale(dotsPerMm, dotsPerMm);
        paintSheet(painter, layout, sheet, images);
        painter.end();
        const QString path = target(files.at(sheet));
        error = saveJpeg(page, path);
        if (!error.isEmpty())
            return error;
        if (written)
            written->append(path);
    }
    return QString();
}

void setUpPrinter(QPrinter *printer, const PaneroPrintLayout &layout)
{
    printer->setFullPage(true);
    // D-058 L1: printers always get an upright page; print() turns a
    // landscape sheet onto it. Drivers (HP's among them) turn or place
    // landscape pages wrongly.
    printer->setPageLayout(QPageLayout(layout.paper.pageSize(), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter));
    printer->setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // Qt's CUPS options (qcups_p.h, PPK_CupsOptions): key, value pairs. The
    // page is sent at the paper's size; CUPS must not fit it to the
    // printable area, or 10 × 15 cm would come out smaller.
    const auto key = QPrintEngine::PrintEnginePropertyKey(0xfe00);
    if (printer->outputFormat() == QPrinter::NativeFormat && printer->printEngine()) {
        QStringList options = printer->printEngine()->property(key).toStringList();
        const auto set = [&options](const QString &name, const QString &value) {
            const int at = options.indexOf(name);
            if (at >= 0 && at % 2 == 0 && at + 1 < options.size())
                options[at + 1] = value;
            else
                options << name << value;
        };
        set(QStringLiteral("print-scaling"), QStringLiteral("none"));
        set(QStringLiteral("fit-to-page"), QStringLiteral("false"));
        printer->printEngine()->setProperty(key, options);
    }
#endif
}

QString print(QPrinter *printer, const PaneroPrintLayout &layout, const Progress &progress)
{
    QString error;
    const Images images = prepare(layout, progress, &error);
    if (images.byItem.isEmpty())
        return error.isEmpty() ? i18n("Cancelled.") : error;
    QPainter painter;
    if (!painter.begin(printer))
        return i18n("The printer could not be started.");
    const double dotsPerMm = printer->resolution() / mmPerInch;
    const bool ok = paintAll(
        painter, layout, images, dotsPerMm,
        [printer]() {
            return printer->newPage();
        },
        layout.landscapePaper ? std::min(layout.paper.mm.width(), layout.paper.mm.height()) : 0);
    painter.end();
    return ok ? QString() : i18n("Printing stopped.");
}
}
