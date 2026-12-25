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
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QPainter>
#include <QPdfWriter>
#include <QPrintEngine>
#include <QPrinter>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <iterator>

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

/// Black and white, for a printer told to print so.
void toGrey(QImage &image)
{
    const int dpmX = image.dotsPerMeterX(), dpmY = image.dotsPerMeterY();
    image = image.convertToFormat(QImage::Format_Grayscale8).convertToFormat(QImage::Format_RGB32);
    image.setDotsPerMeterX(dpmX);
    image.setDotsPerMeterY(dpmY);
}

/// The photos of the sheet that is painted. Each is read when its sheet comes and dropped when the
/// next sheet does not show it, so a hundred photos need no more memory than a few (review 6-10),
/// and Stop is heard before every photo.
class SheetPhotos
{
public:
    SheetPhotos(const PaneroPrintLayout &layout, const PaneroPrintRender::Progress &progress, double ppi, bool grey)
        : m_layout(layout)
        , m_progress(progress)
        , m_ppi(ppi)
        , m_grey(grey)
    {
    }

    /// False: stopped, or a photo cannot be read (error()).
    bool load(int sheet)
    {
        QSet<int> shown;
        for (const auto &p : m_layout.placements)
            if (p.sheet == sheet)
                shown.insert(p.item);
        for (auto it = m_images.byItem.begin(); it != m_images.byItem.end();)
            it = shown.contains(it.key()) ? std::next(it) : m_images.byItem.erase(it);
        for (const auto &item : m_layout.items) {
            if (!shown.contains(item.id) || m_images.byItem.contains(item.id))
                continue;
            if (!goOn())
                return false;
            const PaneroPrintRender::Photo photo = PaneroPrintRender::load(item.path, QSize());
            if (photo.image.isNull()) {
                m_error = PaneroPrintRender::unreadable(item.path, photo.error);
                return false;
            }
            QImage image = PaneroPrintRender::cut(photo.image, item, m_ppi);
            if (m_grey)
                toGrey(image);
            m_images.byItem.insert(item.id, image);
            m_done.insert(item.id);
        }
        return goOn();
    }
    const PaneroPrintRender::Images &images() const { return m_images; }
    QString error() const { return m_error; }

private:
    bool goOn()
    {
        if (!m_progress || m_progress(m_done.size(), m_layout.items.size()))
            return true;
        m_error = i18n("Cancelled.");
        return false;
    }
    const PaneroPrintLayout &m_layout;
    const PaneroPrintRender::Progress &m_progress;
    double m_ppi;
    bool m_grey;
    PaneroPrintRender::Images m_images;
    QSet<int> m_done;
    QString m_error;
};

/// A photo that is gone is said before the first page, not after a hundred.
QString missingPhoto(const PaneroPrintLayout &layout)
{
    for (const auto &item : layout.items) {
        const QFileInfo file(item.path);
        if (!file.isFile() || !file.isReadable())
            return PaneroPrintRender::unreadable(item.path, file.exists() ? i18n("Panero may not read it.") : i18n("The file is not there."));
    }
    return QString();
}

/// Paints every sheet; returns an error text or empty. With @p turnedOnWidthMm (a landscape
/// sheet on a portrait page of that width) each sheet is turned a quarter clockwise:
/// its left edge lies on the page's top, its top on the page's right.
QString paintAll(QPainter &painter, const PaneroPrintLayout &layout, SheetPhotos &photos, double dotsPerMm, const std::function<bool()> &newPage,
                 double turnedOnWidthMm = 0)
{
    for (int sheet = 0; sheet < layout.sheets; ++sheet) {
        if (!photos.load(sheet))
            return photos.error();
        if (sheet > 0 && !newPage())
            return i18n("The next page could not be started.");
        painter.save();
        painter.scale(dotsPerMm, dotsPerMm);
        if (turnedOnWidthMm > 0) {
            painter.translate(turnedOnWidthMm, 0);
            painter.rotate(90);
        }
        PaneroPrintRender::paintSheet(painter, layout, sheet, photos.images());
        painter.restore();
    }
    return QString();
}

/// How wide the upright page is on which a landscape sheet lies turned; 0 for an upright sheet.
double turnedWidth(const PaneroPrintLayout &layout)
{
    return layout.landscapePaper ? std::min(layout.paper.mm.width(), layout.paper.mm.height()) : 0;
}

QString writePages(QIODevice *out, const PaneroPrintLayout &layout, const PaneroPrintRender::Progress &progress, double ppi, const QString &title,
                   bool upright, bool grey)
{
    const QString missing = missingPhoto(layout);
    if (!missing.isEmpty())
        return missing;
    QPdfWriter pdf(out);
    pdf.setCreator(QStringLiteral("Panero"));
    pdf.setTitle(title);
    pdf.setResolution(int(PaneroPrintLayout::outputPpi));
    pdf.setPageLayout(upright ? QPageLayout(layout.paper.pageSize(), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter)
                              : pageLayout(layout));
    QPainter painter;
    if (!painter.begin(&pdf))
        return i18n("The pages could not be written.");
    SheetPhotos photos(layout, progress, ppi, grey);
    const QString error = paintAll(painter, layout, photos, pdf.resolution() / mmPerInch, [&pdf]() { return pdf.newPage(); },
                                   upright ? turnedWidth(layout) : 0);
    painter.end();
    return error;
}
}

namespace PaneroPrintRender
{
Photo load(const QString &path, const QSize &bounds)
{
    Photo photo;
    PaneroImageFrame frame = PaneroImageDecoder::decode(path, bounds, true);
    if (frame.status != PaneroImageFrame::Status::Ready || frame.image.isNull()) {
        photo.error = frame.error;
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

QString unreadable(const QString &path, const QString &reason)
{
    const QString text = i18n("“%1” could not be read. Nothing was printed or saved.", QFileInfo(path).fileName());
    return reason.isEmpty() ? text : text + QLatin1Char('\n') + reason;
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
                *error = unreadable(item.path, photo.error);
            return Images();
        }
        images.byItem.insert(item.id, cut(photo.image, item, ppi, wholeFrame));
        ++done;
    }
    return images;
}

QString writePdf(const PaneroPrintLayout &layout, const QString &file, const Progress &progress, double ppi, const QString &title)
{
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return i18n("Could not write %1: %2", file, out.errorString());
    const QString error = writePages(&out, layout, progress, ppi, title.isEmpty() ? QFileInfo(file).completeBaseName() : title, false, false);
    if (!error.isEmpty())
        return error; // (what was written goes with the QSaveFile)
    if (!out.commit())
        return i18n("Could not write %1: %2", file, out.errorString());
    return QString();
}

QString writeForPrinter(const PaneroPrintLayout &layout, const QString &file, const Progress &progress, const QString &title, bool grey)
{
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return i18n("Could not write %1: %2", file, out.errorString());
    const QString error = writePages(&out, layout, progress, PaneroPrintLayout::outputPpi, title, true, grey);
    if (error.isEmpty() && (!out.flush() || out.error() != QFileDevice::NoError))
        return i18n("Could not write %1: %2", file, out.errorString());
    return error;
}

QString freeName(const QString &folder, const QString &baseName, const QString &suffix)
{
    const QDir dir(folder);
    QString name = baseName + QLatin1Char('.') + suffix;
    // (a link that leads nowhere has the name, too)
    for (int n = 2; dir.exists(name) || QFileInfo(dir.filePath(name)).isSymLink(); ++n)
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
    const QString missing = missingPhoto(layout);
    if (!missing.isEmpty())
        return missing;
    if (!sheets) {
        // one photo after the other, never all of them in memory
        for (int index = 0; index < layout.items.size(); ++index) {
            const PaneroPrintItem &item = layout.items.at(index);
            const bool used = std::any_of(layout.placements.begin(), layout.placements.end(), [&item](const PaneroPrintPlacement &p) { return p.item == item.id; });
            if (!used)
                continue;
            if (progress && !progress(index, layout.items.size()))
                return i18n("Cancelled.");
            const Photo photo = load(item.path, QSize());
            if (photo.image.isNull())
                return unreadable(item.path, photo.error);
            const QString path = target(files.at(index));
            const QString error = saveJpeg(cut(photo.image, item, PaneroPrintLayout::outputPpi, true), path);
            if (!error.isEmpty())
                return error;
            if (written)
                written->append(path);
        }
        return QString();
    }
    return eachSheet(layout, PaneroPrintLayout::outputPpi, false, progress, [&files, &target, written](int sheet, const QImage &picture) {
        const QString path = target(files.at(sheet));
        const QString error = saveJpeg(picture, path);
        if (error.isEmpty() && written)
            written->append(path);
        return error;
    });
}

QString eachSheet(const PaneroPrintLayout &layout, double ppi, bool upright, const Progress &progress,
                  const std::function<QString(int sheet, const QImage &picture)> &take)
{
    const QString missing = missingPhoto(layout);
    if (!missing.isEmpty())
        return missing;
    const double dotsPerMm = ppi / mmPerInch;
    const double turned = upright ? turnedWidth(layout) : 0;
    const QSizeF paper = turned > 0 ? layout.paperMm().transposed() : layout.paperMm();
    const QSize size(int(std::lround(paper.width() * dotsPerMm)), int(std::lround(paper.height() * dotsPerMm)));
    const int dpm = int(std::lround(ppi / 0.0254));
    SheetPhotos photos(layout, progress, ppi, false);
    QImage page;
    QPainter painter;
    const auto begin = [&page, &painter, size, dpm]() {
        page = QImage(size, QImage::Format_RGB32);
        if (page.isNull())
            return false;
        page.fill(Qt::white);
        page.setColorSpace(QColorSpace::SRgb);
        page.setDotsPerMeterX(dpm);
        page.setDotsPerMeterY(dpm);
        return painter.begin(&page);
    };
    int sheet = 0;
    QString error;
    const auto done = [&painter, &take, &page, &sheet, &error]() {
        painter.end();
        error = take(sheet++, page);
        return error.isEmpty();
    };
    if (!begin())
        return i18n("There is not enough memory for the pages.");
    const QString problem = paintAll(painter, layout, photos, dotsPerMm, [&begin, &done]() { return done() && begin(); }, turned);
    if (!error.isEmpty())
        return error;
    if (!problem.isEmpty())
        return problem;
    done();
    return error;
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
}
