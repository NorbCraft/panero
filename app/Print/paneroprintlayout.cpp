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
    explicit Bin(const QSizeF &size)
    {
        m_free.append(QRectF(QPointF(0, 0), size));
    }

    /// Best position for @p size (and turned); false when it fits nowhere.
    bool find(const QSizeF &size, QPointF *at, bool *turned, double *score) const
    {
        bool found = false;
        double bestShort = 1e18, bestLong = 1e18;
        for (const QRectF &free : m_free) {
            for (int turn = 0; turn < 2; ++turn) {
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
    // Owner, 2026-12-05: the common European photo sizes first, then
    // paper-like sizes, then inches (the US prints and many printers'
    // photo papers).
    const auto cm = [](const char *key, double w, double h) {
        return PaneroPrintPreset{QString::fromLatin1(key), label(QSizeF(w * 10, h * 10)), QSizeF(w * 10, h * 10)};
    };
    const auto inch = [](const char *key, double w, double h) {
        return PaneroPrintPreset{QString::fromLatin1(key), label(QSizeF(w * mmPerInch, h * mmPerInch), true),
                                 QSizeF(w * mmPerInch, h * mmPerInch)};
    };
    QVector<PaneroPrintPreset> sizes;
    const auto named = [](const char *key, const QString &name, double w, double h) {
        const QSizeF mm(w, h);
        return PaneroPrintPreset{QString::fromLatin1(key), i18nc("@item photo size: name (dimensions)", "%1 (%2)", name, label(mm)), mm};
    };
    sizes.append(named("passport", i18nc("@item photo size", "Passport photo"), 35, 45));
    sizes << cm("5x5", 5, 5) << cm("9x13", 9, 13) << cm("10x10", 10, 10) << cm("10x15", 10, 15) << cm("13x18", 13, 18)
          << cm("15x20", 15, 20) << cm("15x21", 15, 21) << cm("20x25", 20, 25) << cm("20x30", 20, 30);
    sizes.append(named("a6", QStringLiteral("A6"), 105, 148));
    sizes.append(named("a5", QStringLiteral("A5"), 148, 210));
    sizes.append(named("a4", QStringLiteral("A4"), 210, 297));
    sizes << inch("4x6in", 4, 6) << inch("5x7in", 5, 7) << inch("8x10in", 8, 10);
    sizes.append(PaneroPrintPreset{QStringLiteral("page"), i18nc("@item photo size", "Whole page"), QSizeF()});
    return sizes;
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
    const auto custom = [](const char *key, const QSizeF &mm, const QString &label) {
        PaneroPrintPaper p;
        p.key = QString::fromLatin1(key);
        p.label = label;
        p.mm = mm;
        return p;
    };
    return {paper(QPageSize::A4, i18nc("@item paper", "A4")),
            paper(QPageSize::A5, i18nc("@item paper", "A5")),
            paper(QPageSize::A6, i18nc("@item paper", "A6")),
            paper(QPageSize::A3, i18nc("@item paper", "A3")),
            custom("100x150mm", QSizeF(100, 150), i18nc("@item paper", "Photo paper 10 × 15 cm")),
            custom("130x180mm", QSizeF(130, 180), i18nc("@item paper", "Photo paper 13 × 18 cm")),
            paper(QPageSize::Letter, i18nc("@item paper", "US Letter")),
            paper(QPageSize::Legal, i18nc("@item paper", "US Legal")),
            custom("4x6", QSizeF(4 * mmPerInch, 6 * mmPerInch), i18nc("@item paper", "Photo paper 4 × 6 in")),
            custom("5x7", QSizeF(5 * mmPerInch, 7 * mmPerInch), i18nc("@item paper", "Photo paper 5 × 7 in"))};
}

PaneroPrintPaper paperFor(const QPageSize &pageSize, const QMarginsF &minimumMarginsMm)
{
    PaneroPrintPaper p;
    p.key = pageSize.key();
    p.label = pageSize.name();
    p.mm = portrait(pageSize.size(QPageSize::Millimeter));
    p.borderless = p.key.endsWith(QLatin1String(".Borderless"), Qt::CaseInsensitive)
        || (minimumMarginsMm.isNull() && p.label.contains(QLatin1String("Borderless"), Qt::CaseInsensitive));
    p.minimumMargins = minimumMarginsMm;
    p.page = pageSize;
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

QRectF PaneroPrintItem::crop() const
{
    if (fit || pixels.isEmpty())
        return QRectF(0, 0, 1, 1);
    const QSizeF frame = frameMm();
    const double r = frame.width() / frame.height();
    const double p = double(pixels.width()) / pixels.height();
    QSizeF size = r > p ? QSizeF(1, p / r) : QSizeF(r / p, 1);
    size /= std::max(1.0, zoom);
    const double x = std::min(std::max(centre.x() - size.width() / 2, 0.0), 1 - size.width());
    const double y = std::min(std::max(centre.y() - size.height() / 2, 0.0), 1 - size.height());
    return QRectF(QPointF(x, y), size);
}

QRectF PaneroPrintItem::imageRectMm() const
{
    const QSizeF frame = frameMm();
    if (!fit || pixels.isEmpty())
        return QRectF(QPointF(0, 0), frame);
    const QSizeF size = QSizeF(pixels).scaled(frame, Qt::KeepAspectRatio);
    return QRectF(QPointF((frame.width() - size.width()) / 2, (frame.height() - size.height()) / 2), size);
}

double PaneroPrintItem::ppi() const
{
    if (pixels.isEmpty())
        return 0;
    const QRectF c = crop();
    const QRectF area = imageRectMm();
    if (area.isEmpty())
        return 0;
    const double x = c.width() * pixels.width() / (area.width() / mmPerInch);
    const double y = c.height() * pixels.height() / (area.height() / mmPerInch);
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
    const QSizeF area = portrait(printableMm().size());
    for (auto &it : items) {
        if (it.sizeKey != QLatin1String("page"))
            continue;
        // The largest frame of the photo's own shape (or the whole area
        // when it fills): the photo then needs no crop.
        if (it.fit || it.pixels.isEmpty()) {
            it.sizeMm = area;
        } else {
            const QSizeF photo = portrait(QSizeF(it.pixels));
            it.sizeMm = photo.scaled(area, Qt::KeepAspectRatio);
        }
    }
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
            tooLargeSheets.append(p.sheet);
            p.turned = false;
            p.topLeftMm = QPointF((paperMm().width() - frame.width()) / 2, (paperMm().height() - frame.height()) / 2);
            continue;
        }
        bool placed = false;
        for (int sheet = 0; sheet < bins.size() && !placed; ++sheet) {
            if (tooLargeSheets.contains(sheet))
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
            Bin bin(binSize);
            QPointF at;
            bool turned = false;
            double score = 0;
            bin.find(needed, &at, &turned, &score);
            bin.use(QRectF(at, turned ? needed.transposed() : needed));
            p.sheet = bins.size();
            p.turned = turned;
            p.topLeftMm = area.topLeft() + at;
            bins.append(bin);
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
