/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintlayout.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QLocale>

#include <algorithm>
#include <cmath>

namespace
{
constexpr double mmPerInch = 25.4;

/// D-058 E1: home printers leave more blank at the right and the bottom than they
/// report (an HP Smart Tank: 2.96 mm reported, 5.5 mm real).
QMarginsF withRealEdge(QMarginsF margins)
{
    margins.setRight(std::max(margins.right(), PaneroPrintLayout::printerEdgeMm()));
    margins.setBottom(std::max(margins.bottom(), PaneroPrintLayout::printerEdgeMm()));
    return margins;
}

QSizeF portrait(const QSizeF &size)
{
    return size.width() <= size.height() ? size : size.transposed();
}

QString number(double value)
{
    // 3.5, 10, 14.8: at most one decimal, in the user's notation.
    const double rounded = std::round(value * 10) / 10;
    return QLocale().toString(rounded, 'f', std::fabs(rounded - std::round(rounded)) < 0.05 ? 0 : 1);
}

bool contains(const QRectF &outer, const QRectF &inner, double tolerance)
{
    return inner.left() >= outer.left() - tolerance && inner.top() >= outer.top() - tolerance
        && inner.right() <= outer.right() + tolerance && inner.bottom() <= outer.bottom() + tolerance;
}

bool overlaps(const QRectF &a, const QRectF &b)
{
    // Touching edges (no spacing) do not count.
    constexpr double eps = 0.01;
    return a.left() < b.right() - eps && b.left() < a.right() - eps && a.top() < b.bottom() - eps && b.top() < a.bottom() - eps;
}

/// MaxRects with best-short-side fit (Jukka Jylänki, "A Thousand Ways to
/// Pack the Bin", 2010): the free area of a sheet as overlapping maximal
/// rectangles.
class Bin
{
public:
    /// @p upright: a photo is turned only where it does not fit upright.
    explicit Bin(const QSizeF &size, bool upright = false)
        : m_upright(upright)
    {
        m_free.append(QRectF(QPointF(0, 0), size));
    }

    /// Best position for @p size (and turned); false when it fits nowhere.
    bool find(const QSizeF &size, QPointF *at, bool *turned, double *score) const
    {
        bool found = false;
        double bestShort = 1e18, bestLong = 1e18;
        // Upright: turned only in a second pass, when it fits nowhere upright.
        for (int pass = 0; pass < (m_upright ? 2 : 1) && !found; ++pass) {
            for (const QRectF &free : m_free) {
                for (int turn = 0; turn < 2; ++turn) {
                    if (m_upright && turn != pass)
                        continue;
                    const QSizeF s = turn ? size.transposed() : size;
                    if (s.width() > free.width() + PaneroPrintLayout::toleranceMm || s.height() > free.height() + PaneroPrintLayout::toleranceMm)
                        continue;
                    const double dw = std::fabs(free.width() - s.width()), dh = std::fabs(free.height() - s.height());
                    const double shortSide = std::min(dw, dh), longSide = std::max(dw, dh);
                    if (shortSide < bestShort - 1e-6 || (std::fabs(shortSide - bestShort) <= 1e-6 && longSide < bestLong - 1e-6)) {
                        bestShort = shortSide;
                        bestLong = longSide;
                        *at = free.topLeft();
                        *turned = turn;
                        found = true;
                    }
                }
            }
        }
        *score = bestShort;
        return found;
    }

    void use(const QRectF &used)
    {
        QVector<QRectF> next;
        for (const QRectF &free : qAsConst(m_free)) {
            if (!overlaps(free, used)) {
                next.append(free);
                continue;
            }
            if (used.left() > free.left())
                next.append(QRectF(free.left(), free.top(), used.left() - free.left(), free.height()));
            if (used.right() < free.right())
                next.append(QRectF(used.right(), free.top(), free.right() - used.right(), free.height()));
            if (used.top() > free.top())
                next.append(QRectF(free.left(), free.top(), free.width(), used.top() - free.top()));
            if (used.bottom() < free.bottom())
                next.append(QRectF(free.left(), used.bottom(), free.width(), free.bottom() - used.bottom()));
        }
        // Drop rectangles inside others.
        m_free.clear();
        for (int i = 0; i < next.size(); ++i) {
            bool inside = false;
            for (int j = 0; j < next.size() && !inside; ++j)
                inside = i != j && contains(next[j], next[i], 0) && (!contains(next[i], next[j], 0) || j < i);
            if (!inside && next[i].width() > 0.01 && next[i].height() > 0.01)
                m_free.append(next[i]);
        }
    }

private:
    QVector<QRectF> m_free;
    bool m_upright = false;
};
}

QPageSize PaneroPrintPaper::pageSize() const
{
    if (page.isValid())
        return page;
    const QPageSize::PageSizeId id = QPageSize::id(mm, QPageSize::Millimeter, QPageSize::FuzzyMatch);
    if (id != QPageSize::Custom && !borderless && key == QPageSize::key(id))
        return QPageSize(id);
    return QPageSize(mm, QPageSize::Millimeter, label, QPageSize::ExactMatch);
}

namespace PaneroPrintSizes
{
QVector<PaneroPrintPreset> photoSizes()
{
    // D-052 (owner): the four usual lab sizes at their real dimensions (the
    // names are rounded centimetres of inch sizes: "10 × 15" is 4 × 6 in,
    // 10.2 × 15.2 cm) and the passport photo. Fill the paper and Custom
    // are added by the panel.
    const auto lab = [](const char *key, const QString &name, double wIn, double hIn) {
        const QSizeF mm(wIn * mmPerInch, hIn * mmPerInch);
        return PaneroPrintPreset{QString::fromLatin1(key), name,
                                 i18nc("@info photo size: centimetres · inches", "%1 · %2", label(mm), label(mm, true)), mm};
    };
    return {lab("9x13", i18nc("@item photo size", "9 × 13"), 3.5, 5),
            lab("10x15", i18nc("@item photo size", "10 × 15"), 4, 6),
            lab("13x18", i18nc("@item photo size", "13 × 18"), 5, 7),
            lab("15x20", i18nc("@item photo size", "15 × 20"), 6, 8),
            PaneroPrintPreset{QStringLiteral("passport"), i18nc("@item photo size (passport photo)", "3.5 × 4.5"),
                              i18nc("@info photo size", "%1, EU passport photo", label(QSizeF(35, 45))), QSizeF(35, 45)}};
}

QVector<PaneroPrintPaper> papers()
{
    const auto paper = [](QPageSize::PageSizeId id, const QString &label) {
        PaneroPrintPaper p;
        p.key = QPageSize::key(id);
        p.label = label;
        p.mm = portrait(QPageSize::size(id, QPageSize::Millimeter));
        return p;
    };
    const auto photo = [](const char *key, double wIn, double hIn, const QString &label) {
        PaneroPrintPaper p;
        p.key = QString::fromLatin1(key);
        p.label = label;
        p.mm = QSizeF(wIn * mmPerInch, hIn * mmPerInch);
        return p;
    };
    return {paper(QPageSize::A4, i18nc("@item paper", "A4")),
            photo("4x6", 4, 6, i18nc("@item paper", "10 × 15 photo paper")),
            photo("5x7", 5, 7, i18nc("@item paper", "13 × 18 photo paper")),
            paper(QPageSize::A5, i18nc("@item paper", "A5")),
            paper(QPageSize::Letter, i18nc("@item paper", "US Letter")),
            paper(QPageSize::A6, i18nc("@item paper", "A6")),
            paper(QPageSize::A3, i18nc("@item paper", "A3")),
            photo("6x8", 6, 8, i18nc("@item paper", "15 × 20 photo paper")),
            paper(QPageSize::Legal, i18nc("@item paper", "US Legal"))};
}

PaneroPrintPaper paperFor(const QPageSize &pageSize, const QMarginsF &minimumMarginsMm)
{
    PaneroPrintPaper p;
    p.key = pageSize.key();
    p.label = pageSize.name();
    p.mm = portrait(pageSize.size(QPageSize::Millimeter));
    p.borderless = p.key.endsWith(QLatin1String(".Borderless"), Qt::CaseInsensitive)
        || (minimumMarginsMm.isNull() && p.label.contains(QLatin1String("Borderless"), Qt::CaseInsensitive));
    p.minimumMargins = p.borderless ? minimumMarginsMm : withRealEdge(minimumMarginsMm);
    p.page = pageSize;
    return p;
}

PaneroPrintPaper windowsPaper(int id, const QString &name, const QSizeF &mm, const QMarginsF &minimumMarginsMm)
{
    PaneroPrintPaper p;
    p.windowsId = id;
    p.mm = portrait(mm);
    // the size first, as in the names of CUPS: papers of one size belong together
    p.key = QStringLiteral("%1x%2.%3").arg(std::lround(p.mm.width())).arg(std::lround(p.mm.height())).arg(id);
    p.label = name;
    p.minimumMargins = minimumMarginsMm.isNull() ? minimumMarginsMm : withRealEdge(minimumMarginsMm);
    p.page = QPageSize(p.mm, QPageSize::Millimeter, name);
    return p;
}

QString label(const QSizeF &mm, bool inches)
{
    const QSizeF p = portrait(mm);
    if (inches)
        return i18nc("@item photo size in inches", "%1 × %2 in", number(p.width() / mmPerInch), number(p.height() / mmPerInch));
    return i18nc("@item photo size in centimetres", "%1 × %2 cm", number(p.width() / 10), number(p.height() / 10));
}

QString fileTag(const QSizeF &mm)
{
    const auto plain = [](double v) {
        const double rounded = std::round(v * 10) / 10;
        return QString::number(rounded, 'f', std::fabs(rounded - std::round(rounded)) < 0.05 ? 0 : 1);
    };
    const QSizeF p = portrait(mm);
    return plain(p.width() / 10) + QLatin1Char('x') + plain(p.height() / 10) + QStringLiteral("cm");
}
}

QSizeF PaneroPrintItem::frameMm() const
{
    const QSizeF p = portrait(sizeMm);
    return landscape ? p.transposed() : p;
}

QSize PaneroPrintItem::orientedPixels() const
{
    return turns % 2 ? pixels.transposed() : pixels;
}

QRectF PaneroPrintItem::crop() const
{
    const QSize oriented = orientedPixels();
    if (oriented.isEmpty())
        return QRectF(0, 0, 1, 1);
    // Whole photo: the user's own frame is free (any shape), else all of it.
    if (fit)
        return userCrop.isEmpty() ? PaneroImageOps::largestCrop(oriented, straighten, 0) : PaneroImageOps::fitInside(oriented, straighten, userCrop);
    const QSizeF frame = frameMm();
    const double ratio = frame.width() / frame.height();
    if (userCrop.isEmpty())
        return PaneroImageOps::largestCrop(oriented, straighten, ratio);
    const double width = userCrop.width() * oriented.width();
    const double height = userCrop.height() * oriented.height();
    if (height > 0 && std::fabs(width / height / ratio - 1) < 0.002)
        return PaneroImageOps::fitInside(oriented, straighten, userCrop);
    // The size or its orientation changed since: the same centre and area
    // in the new shape, as much smaller as needed to stay on the photo.
    const double h = std::sqrt(width * height / ratio);
    QRectF frameRect(0, 0, h * ratio / oriented.width(), h / oriented.height());
    frameRect.moveCenter(userCrop.center());
    const QRectF largest = PaneroImageOps::largestCrop(oriented, straighten, ratio);
    if (frameRect.width() > largest.width()) {
        frameRect.setSize(largest.size());
        frameRect.moveCenter(userCrop.center());
    }
    return PaneroImageOps::fitInside(oriented, straighten, frameRect);
}

PaneroEditRecipe PaneroPrintItem::recipe() const
{
    PaneroEditRecipe recipe;
    recipe.turns = turns;
    recipe.flipHorizontal = flipHorizontal;
    recipe.flipVertical = flipVertical;
    recipe.straighten = straighten;
    recipe.crop = crop();
    return recipe;
}

QRectF PaneroPrintItem::imageRectMm() const
{
    const QSizeF frame = frameMm();
    const QSize oriented = orientedPixels();
    if (!fit || oriented.isEmpty())
        return QRectF(QPointF(0, 0), frame);
    const QRectF c = crop();
    const QSizeF size = QSizeF(c.width() * oriented.width(), c.height() * oriented.height()).scaled(frame, Qt::KeepAspectRatio);
    return QRectF(QPointF((frame.width() - size.width()) / 2, (frame.height() - size.height()) / 2), size);
}

double PaneroPrintItem::ppi() const
{
    const QSize oriented = orientedPixels();
    if (oriented.isEmpty())
        return 0;
    const QRectF c = crop();
    const QRectF area = imageRectMm();
    if (area.isEmpty())
        return 0;
    const double x = c.width() * oriented.width() / (area.width() / mmPerInch);
    const double y = c.height() * oriented.height() / (area.height() / mmPerInch);
    return std::min(x, y);
}

QSizeF PaneroPrintLayout::paperMm() const
{
    const QSizeF p = portrait(paper.mm);
    return landscapePaper ? p.transposed() : p;
}

QMarginsF PaneroPrintLayout::marginsMm() const
{
    // The printer's minimum margins are for the portrait page; turned with it.
    QMarginsF minimum = paper.minimumMargins;
    if (landscapePaper)
        minimum = QMarginsF(minimum.top(), minimum.right(), minimum.bottom(), minimum.left());
    const double m = paper.borderless ? 0 : std::max(0.0, marginMm);
    return QMarginsF(std::max(m, minimum.left()), std::max(m, minimum.top()), std::max(m, minimum.right()), std::max(m, minimum.bottom()));
}

QRectF PaneroPrintLayout::printableMm() const
{
    return QRectF(QPointF(0, 0), paperMm()).marginsRemoved(marginsMm());
}

PaneroPrintItem *PaneroPrintLayout::item(int id)
{
    for (auto &it : items)
        if (it.id == id)
            return &it;
    return nullptr;
}

const PaneroPrintItem *PaneroPrintLayout::item(int id) const
{
    for (const auto &it : items)
        if (it.id == id)
            return &it;
    return nullptr;
}

int PaneroPrintLayout::addItem(const QString &path, const QSize &pixels, const QString &sizeKey, const QSizeF &sizeMm)
{
    PaneroPrintItem it;
    it.id = m_nextId++;
    it.path = path;
    it.name = QFileInfo(path).fileName();
    it.pixels = pixels;
    it.sizeKey = sizeKey;
    it.sizeMm = sizeMm;
    it.landscape = pixels.width() > pixels.height();
    items.append(it);
    updatePageItems();
    return it.id;
}

void PaneroPrintLayout::removeItem(int id)
{
    for (int i = 0; i < items.size(); ++i)
        if (items[i].id == id)
            items.remove(i--);
}

void PaneroPrintLayout::updatePageItems()
{
    // Fill the paper (D-053): the whole area the printer reaches (all of
    // the paper when borderless, for PDF and images); the frame keeps the
    // photo's orientation and is turned on the paper when needed.
    const QSizeF area = portrait(printableMm().size());
    for (auto &it : items)
        if (it.sizeKey == QLatin1String("page"))
            it.sizeMm = area;
}

QRectF PaneroPrintLayout::rectMm(const PaneroPrintPlacement &placement) const
{
    const PaneroPrintItem *it = item(placement.item);
    if (!it)
        return QRectF();
    const QSizeF frame = it->frameMm();
    return QRectF(placement.topLeftMm, placement.turned ? frame.transposed() : frame);
}

void PaneroPrintLayout::syncPlacements()
{
    QVector<PaneroPrintPlacement> kept;
    for (const auto &p : qAsConst(placements)) {
        const PaneroPrintItem *it = item(p.item);
        if (it && p.copy < it->copies)
            kept.append(p);
    }
    placements = kept;
    QVector<PaneroPrintPlacement> added;
    for (const auto &it : qAsConst(items)) {
        for (int copy = 0; copy < it.copies; ++copy) {
            bool have = false;
            for (const auto &p : qAsConst(placements))
                have = have || (p.item == it.id && p.copy == copy);
            if (!have) {
                PaneroPrintPlacement p;
                p.item = it.id;
                p.copy = copy;
                added.append(p);
            }
        }
    }
    if (!manual) {
        placements += added;
        arrange();
        return;
    }
    for (auto p : qAsConst(added)) {
        placeInFreeSpace(p);
        placements.append(p);
    }
    int last = 0;
    for (const auto &p : qAsConst(placements))
        last = std::max(last, p.sheet);
    sheets = last + 1;
}

void PaneroPrintLayout::arrange()
{
    manual = false;
    updatePageItems();
    const QRectF area = printableMm();
    // Largest first; copies of a photo stay together.
    QVector<int> order;
    for (int i = 0; i < placements.size(); ++i)
        order.append(i);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
        if (separatePhotos) {
            // Print…: the photos in their order, each on its own sheets.
            const int ia = indexOfItem(placements[a].item), ib = indexOfItem(placements[b].item);
            if (ia != ib)
                return ia < ib;
            return placements[a].copy < placements[b].copy;
        }
        const QSizeF fa = item(placements[a].item)->frameMm(), fb = item(placements[b].item)->frameMm();
        const double areaA = fa.width() * fa.height(), areaB = fb.width() * fb.height();
        if (std::fabs(areaA - areaB) > 0.01)
            return areaA > areaB;
        if (placements[a].item != placements[b].item)
            return placements[a].item < placements[b].item;
        return placements[a].copy < placements[b].copy;
    });

    // Each photo takes its size plus the spacing on the right and bottom;
    // the sheet is as much larger, so the last photo may touch the margin.
    const double gap = std::max(0.0, spacingMm);
    const QSizeF binSize(area.width() + gap, area.height() + gap);
    QVector<Bin> bins;
    QVector<int> owners; ///< the item of each sheet (separatePhotos)
    QVector<int> tooLargeSheets;
    for (int index : qAsConst(order)) {
        PaneroPrintPlacement &p = placements[index];
        const QSizeF frame = item(p.item)->frameMm();
        const QSizeF needed(frame.width() + gap, frame.height() + gap);
        const bool fitsAlone = (frame.width() <= area.width() + toleranceMm && frame.height() <= area.height() + toleranceMm)
            || (frame.height() <= area.width() + toleranceMm && frame.width() <= area.height() + toleranceMm);
        if (!fitsAlone) {
            // Shown on a sheet of its own, centred on the paper, marked.
            p.sheet = bins.size();
            bins.append(Bin(QSizeF(0, 0)));
            owners.append(-1);
            tooLargeSheets.append(p.sheet);
            p.turned = false;
            p.topLeftMm = QPointF((paperMm().width() - frame.width()) / 2, (paperMm().height() - frame.height()) / 2);
            continue;
        }
        bool placed = false;
        for (int sheet = 0; sheet < bins.size() && !placed; ++sheet) {
            if (tooLargeSheets.contains(sheet) || (separatePhotos && owners[sheet] != p.item))
                continue;
            QPointF at;
            bool turned = false;
            double score = 0;
            if (bins[sheet].find(needed, &at, &turned, &score)) {
                const QSizeF used = turned ? needed.transposed() : needed;
                bins[sheet].use(QRectF(at, used));
                p.sheet = sheet;
                p.turned = turned;
                p.topLeftMm = area.topLeft() + at;
                placed = true;
            }
        }
        if (!placed) {
            // Print…: each photo upright on its paper, which turns with it.
            Bin bin(binSize, separatePhotos);
            QPointF at;
            bool turned = false;
            double score = 0;
            bin.find(needed, &at, &turned, &score);
            bin.use(QRectF(at, turned ? needed.transposed() : needed));
            p.sheet = bins.size();
            p.turned = turned;
            p.topLeftMm = area.topLeft() + at;
            bins.append(bin);
            owners.append(p.item);
        }
    }
    sheets = std::max(1, int(bins.size()));

    if (!centred)
        return;
    // The photos of each sheet as one block, centred in the printable area.
    for (int sheet = 0; sheet < sheets; ++sheet) {
        if (tooLargeSheets.contains(sheet))
            continue;
        QRectF box;
        for (const auto &p : qAsConst(placements))
            if (p.sheet == sheet)
                box = box.isNull() ? rectMm(p) : box.united(rectMm(p));
        if (box.isNull())
            continue;
        const QPointF shift = area.center() - box.center();
        for (auto &p : placements)
            if (p.sheet == sheet)
                p.topLeftMm += shift;
    }
}

int PaneroPrintLayout::indexOfItem(int id) const
{
    for (int i = 0; i < items.size(); ++i)
        if (items[i].id == id)
            return i;
    return -1;
}

bool PaneroPrintLayout::fitsAt(const QRectF &rect, int sheet, int ignore) const
{
    if (!contains(printableMm(), rect, toleranceMm))
        return false;
    const double gap = std::max(0.0, spacingMm);
    for (int i = 0; i < placements.size(); ++i) {
        if (i == ignore || placements[i].sheet != sheet)
            continue;
        if (overlaps(rect.adjusted(-gap + 0.02, -gap + 0.02, gap - 0.02, gap - 0.02), rectMm(placements[i])))
            return false;
    }
    return true;
}

bool PaneroPrintLayout::placeInFreeSpace(PaneroPrintPlacement &placement)
{
    const PaneroPrintItem *it = item(placement.item);
    if (!it)
        return false;
    const QRectF area = printableMm();
    int last = 0;
    for (const auto &p : qAsConst(placements))
        last = std::max(last, p.sheet);
    // First free spot, top to bottom, left to right, in 1 mm steps.
    for (int sheet = 0; sheet <= last + 1; ++sheet) {
        for (int turn = 0; turn < 2; ++turn) {
            const QSizeF size = turn ? it->frameMm().transposed() : it->frameMm();
            for (double y = area.top(); y + size.height() <= area.bottom() + toleranceMm; y += 1) {
                for (double x = area.left(); x + size.width() <= area.right() + toleranceMm; x += 1) {
                    if (fitsAt(QRectF(QPointF(x, y), size), sheet, -1)) {
                        placement.sheet = sheet;
                        placement.turned = turn;
                        placement.topLeftMm = QPointF(x, y);
                        return true;
                    }
                }
            }
        }
    }
    placement.sheet = last + 1;
    placement.turned = false;
    placement.topLeftMm = area.topLeft();
    return false;
}

void PaneroPrintLayout::move(int index, const QPointF &topLeftMm, double snapMm)
{
    if (index < 0 || index >= placements.size())
        return;
    manual = true;
    PaneroPrintPlacement &p = placements[index];
    const QSizeF size = rectMm(p).size();
    const QRectF area = printableMm();
    const double gap = std::max(0.0, spacingMm);
    QVector<double> xs{area.left(), area.right() - size.width()};
    QVector<double> ys{area.top(), area.bottom() - size.height()};
    for (int i = 0; i < placements.size(); ++i) {
        if (i == index || placements[i].sheet != p.sheet)
            continue;
        const QRectF o = rectMm(placements[i]);
        xs << o.right() + gap << o.left() - gap - size.width() << o.left() << o.right() - size.width();
        ys << o.bottom() + gap << o.top() - gap - size.height() << o.top() << o.bottom() - size.height();
    }
    const auto snap = [snapMm](double v, const QVector<double> &candidates) {
        double best = v, distance = snapMm;
        for (double c : candidates)
            if (std::fabs(c - v) <= distance) {
                distance = std::fabs(c - v);
                best = c;
            }
        return best;
    };
    QPointF at(snap(topLeftMm.x(), xs), snap(topLeftMm.y(), ys));
    // Never off the paper.
    const QSizeF paperSize = paperMm();
    at.setX(std::min(std::max(at.x(), 0.0), std::max(0.0, paperSize.width() - size.width())));
    at.setY(std::min(std::max(at.y(), 0.0), std::max(0.0, paperSize.height() - size.height())));
    p.topLeftMm = at;
}

int PaneroPrintLayout::shrinkToFit()
{
    const QSizeF area = printableMm().size();
    int changed = 0;
    for (auto &it : items) {
        const QSizeF frame = it.frameMm();
        const bool fits = (frame.width() <= area.width() + toleranceMm && frame.height() <= area.height() + toleranceMm)
            || (frame.height() <= area.width() + toleranceMm && frame.width() <= area.height() + toleranceMm);
        if (fits)
            continue;
        const QSizeF upright = frame.scaled(area, Qt::KeepAspectRatio);
        const QSizeF turned = frame.scaled(area.transposed(), Qt::KeepAspectRatio);
        QSizeF best = upright.width() * upright.height() >= turned.width() * turned.height() ? upright : turned;
        best = QSizeF(std::floor(best.width()), std::floor(best.height()));
        // Keeps the frame's orientation; the placement may turn it.
        const bool landscape = it.landscape;
        it.sizeKey = QStringLiteral("custom");
        it.sizeMm = portrait(best);
        it.landscape = landscape;
        ++changed;
    }
    manual = false;
    return changed;
}

int PaneroPrintLayout::problems(int index) const
{
    if (index < 0 || index >= placements.size())
        return None;
    const PaneroPrintPlacement &p = placements[index];
    const PaneroPrintItem *it = item(p.item);
    if (!it)
        return None;
    int result = None;
    const QRectF area = printableMm();
    const QSizeF frame = it->frameMm();
    if (!((frame.width() <= area.width() + toleranceMm && frame.height() <= area.height() + toleranceMm)
          || (frame.height() <= area.width() + toleranceMm && frame.width() <= area.height() + toleranceMm)))
        result |= TooLarge;
    const QRectF rect = rectMm(p);
    if (!contains(area, rect, toleranceMm))
        result |= Outside;
    for (int i = 0; i < placements.size(); ++i)
        if (i != index && placements[i].sheet == p.sheet && overlaps(rect, rectMm(placements[i])))
            result |= Overlap;
    return result;
}

bool PaneroPrintLayout::printable() const
{
    if (placements.isEmpty())
        return false;
    for (int i = 0; i < placements.size(); ++i)
        if (problems(i) != None)
            return false;
    return true;
}

QVector<int> PaneroPrintLayout::lowResolution() const
{
    QVector<int> ids;
    for (const auto &it : items)
        if (it.ppi() > 0 && it.ppi() < softPpi)
            ids.append(it.id);
    return ids;
}
