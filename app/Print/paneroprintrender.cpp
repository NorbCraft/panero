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
void text(QPainter &painter, double dotsPerMm, const QPointF &atMm, double sizeMm, const QString &line, bool bold = false)
{
    painter.save();
    painter.resetTransform();
    QFont font = painter.font();
    font.setPixelSize(std::max(1, int(std::lround(sizeMm * dotsPerMm))));
    font.setBold(bold);
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawText(QPointF(atMm.x() * dotsPerMm, atMm.y() * dotsPerMm), line);
    painter.restore();
}

bool paintAll(QPainter &painter, const PaneroPrintLayout &layout, const PaneroPrintRender::Images &images, double dotsPerMm,
              const std::function<bool()> &newPage)
{
    for (int sheet = 0; sheet < layout.sheets; ++sheet) {
        if (sheet > 0 && !newPage())
            return false;
        painter.save();
        painter.scale(dotsPerMm, dotsPerMm);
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
    const QRectF c = item.crop();
    const QRect source = QRectF(c.x() * photo.width(), c.y() * photo.height(), c.width() * photo.width(), c.height() * photo.height())
                             .toAlignedRect()
                             .intersected(photo.rect());
    const QRectF area = item.imageRectMm();
    // Never more pixels than the photo has (no enlarging), at most @p ppi.
    const double use = std::min(ppi, item.ppi() > 0 ? item.ppi() : ppi);
    const QSize target(std::max(1, int(std::lround(area.width() / mmPerInch * use))),
                       std::max(1, int(std::lround(area.height() / mmPerInch * use))));
    QImage part = photo.copy(source).scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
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
        const QRectF area = item->imageRectMm();
        if (images.cut) {
            painter.drawImage(area, image);
        } else {
            const QRectF c = item->crop();
            painter.drawImage(area, image, QRectF(c.x() * image.width(), c.y() * image.height(), c.width() * image.width(),
                                                  c.height() * image.height()));
        }
        painter.restore();
    }
    painter.restore();
}

Images prepare(const PaneroPrintLayout &layout, const Progress &progress, QString *error, bool wholeFrame)
{
    Images images;
    images.cut = true;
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
        images.byItem.insert(item.id, cut(photo.image, item, PaneroPrintLayout::outputPpi, wholeFrame));
        ++done;
    }
    return images;
}

QString writePdf(const PaneroPrintLayout &layout, const QString &file, const Progress &progress)
{
    QString error;
    const Images images = prepare(layout, progress, &error);
    if (images.byItem.isEmpty())
        return error.isEmpty() ? i18n("Cancelled.") : error;
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return i18n("Could not write %1: %2", file, out.errorString());
    {
        QPdfWriter pdf(&out);
        pdf.setCreator(QStringLiteral("Panero"));
        pdf.setTitle(QFileInfo(file).completeBaseName());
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

QString writeImages(const PaneroPrintLayout &layout, const QString &folder, bool sheets, const Progress &progress, QStringList *written)
{
    QString error;
    const Images images = prepare(layout, progress, &error, !sheets);
    if (images.byItem.isEmpty())
        return error.isEmpty() ? i18n("Cancelled.") : error;
    if (!sheets) {
        for (const auto &item : layout.items) {
            if (!images.byItem.contains(item.id))
                continue;
            // The size a photo lab knows ("10x15"), or the real one for other sizes.
            const bool lab = QStringList{QStringLiteral("9x13"), QStringLiteral("10x15"), QStringLiteral("13x18"), QStringLiteral("15x20")}
                                 .contains(item.sizeKey);
            const QString base = QFileInfo(item.path).completeBaseName() + QLatin1Char('_')
                + (lab ? item.sizeKey : PaneroPrintSizes::fileTag(item.frameMm()));
            const QString path = freeName(folder, base, QStringLiteral("jpg"));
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
        const QString base = i18nc("@info file name of a printed sheet, %1 its number", "Sheet %1", sheet + 1) + QLatin1Char('_')
            + PaneroPrintSizes::fileTag(paper);
        const QString path = freeName(folder, base, QStringLiteral("jpg"));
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
    printer->setPageLayout(pageLayout(layout));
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
    const bool ok = paintAll(painter, layout, images, dotsPerMm, [printer]() {
        return printer->newPage();
    });
    painter.end();
    return ok ? QString() : i18n("Printing stopped.");
}

void paintTestSheet(QPainter &painter, const PaneroPrintLayout &layout, double dotsPerMm)
{
    const QRectF area = layout.printableMm();
    painter.save();
    painter.scale(dotsPerMm, dotsPerMm);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Qt::black, 0.2));
    const QPointF origin = area.topLeft() + QPointF(10, 30);
    // Horizontal ruler: 10 cm with mm ticks.
    for (int mm = 0; mm <= 100; ++mm) {
        const double h = mm % 10 == 0 ? 5 : (mm % 5 == 0 ? 3.5 : 2);
        painter.drawLine(QPointF(origin.x() + mm, origin.y()), QPointF(origin.x() + mm, origin.y() - h));
    }
    painter.drawLine(origin, origin + QPointF(100, 0));
    // Vertical ruler: 10 cm.
    const QPointF vertical = origin + QPointF(0, 15);
    for (int mm = 0; mm <= 100; ++mm) {
        const double w = mm % 10 == 0 ? 5 : (mm % 5 == 0 ? 3.5 : 2);
        painter.drawLine(QPointF(vertical.x(), vertical.y() + mm), QPointF(vertical.x() - w, vertical.y() + mm));
    }
    painter.drawLine(vertical, vertical + QPointF(0, 100));
    // A 10 × 15 cm frame where it fits.
    const QRectF frame(QPointF(origin.x() + 15, vertical.y()), QSizeF(100, 150));
    if (area.contains(frame))
        painter.drawRect(frame);
    painter.restore();
    for (int cm = 0; cm <= 10; ++cm)
        text(painter, dotsPerMm, QPointF(origin.x() + cm * 10 - 1, origin.y() - 6.5), 2.5, QString::number(cm));
    text(painter, dotsPerMm, area.topLeft() + QPointF(10, 10), 5, i18n("Panero print test"), true);
    text(painter, dotsPerMm, area.topLeft() + QPointF(10, 17), 3.2,
         i18n("Each ruler should measure exactly 10 cm, the frame 10 × 15 cm."));
    if (area.contains(frame)) {
        text(painter, dotsPerMm, frame.topLeft() + QPointF(5, 10), 3.5, i18n("10 × 15 cm"), true);
        text(painter, dotsPerMm, frame.topLeft() + QPointF(5, 18), 3,
             i18n("If the sizes are smaller, turn off scaling"));
        text(painter, dotsPerMm, frame.topLeft() + QPointF(5, 23), 3, i18n("(\"Fit to page\") in the printer's settings."));
    }
}
}
