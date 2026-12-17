/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfdocument.h"

#include <QMutexLocker>
#include <QPainter>

#include <poppler-qt5.h>

namespace
{
QList<PaneroPdfDocument::OutlineItem> readOutline(const QVector<Poppler::OutlineItem> &items, int depth)
{
    QList<PaneroPdfDocument::OutlineItem> result;
    if (depth > 32) // a damaged file can nest without end
        return result;
    for (const Poppler::OutlineItem &item : items) {
        PaneroPdfDocument::OutlineItem entry;
        entry.title = item.name().simplified();
        const QSharedPointer<const Poppler::LinkDestination> destination = item.destination();
        if (destination && item.externalFileName().isEmpty() && destination->pageNumber() > 0) {
            entry.page = destination->pageNumber() - 1;
            entry.top = destination->isChangeTop() ? qBound(0.0, destination->top(), 1.0) : 0;
        }
        if (item.hasChildren())
            entry.children = readOutline(item.children(), depth + 1);
        result << entry;
    }
    return result;
}

QRectF normalized(const QRectF &points, const QSizeF &size)
{
    if (size.isEmpty())
        return QRectF();
    return QRectF(points.x() / size.width(), points.y() / size.height(), points.width() / size.width(), points.height() / size.height());
}

Poppler::Page::Rotation popplerRotation(int quarterTurns)
{
    switch (((quarterTurns % 4) + 4) % 4) {
    case 1:
        return Poppler::Page::Rotate90;
    case 2:
        return Poppler::Page::Rotate180;
    case 3:
        return Poppler::Page::Rotate270;
    default:
        return Poppler::Page::Rotate0;
    }
}
}

std::shared_ptr<PaneroPdfDocument> PaneroPdfDocument::open(const QString &path, const QByteArray &password, Status *status)
{
    std::unique_ptr<Poppler::Document> document(Poppler::Document::load(path, password, password));
    if (!document) {
        *status = Status::Damaged;
        return nullptr;
    }
    if (document->isLocked()) {
        *status = password.isEmpty() ? Status::NeedsPassword : Status::WrongPassword;
        return nullptr;
    }
    document->setRenderHint(Poppler::Document::Antialiasing);
    document->setRenderHint(Poppler::Document::TextAntialiasing);
    document->setRenderHint(Poppler::Document::TextHinting);
    std::shared_ptr<PaneroPdfDocument> result(new PaneroPdfDocument);
    result->m_path = path;
    result->m_title = document->info(QStringLiteral("Title")).simplified();
    result->m_encrypted = document->isEncrypted();
    const int pages = document->numPages();
    result->m_sizes.reserve(pages);
    for (int i = 0; i < pages; ++i) {
        const std::unique_ptr<Poppler::Page> page(document->page(i));
        result->m_sizes << (page ? page->pageSizeF() : QSizeF(595, 842));
    }
    if (pages == 0) {
        *status = Status::Damaged;
        return nullptr;
    }
    result->m_outline = readOutline(document->outline(), 0);
    result->m_document = std::move(document);
    *status = Status::Ok;
    return result;
}

PaneroPdfDocument::~PaneroPdfDocument() = default;

QSizeF PaneroPdfDocument::pageSize(int page) const
{
    return page >= 0 && page < m_sizes.size() ? m_sizes.at(page) : QSizeF();
}

QImage PaneroPdfDocument::render(int page, qreal dpi, int quarterTurns) const
{
    QMutexLocker locker(&m_lock);
    const std::unique_ptr<Poppler::Page> p(page >= 0 && page < m_sizes.size() ? m_document->page(page) : nullptr);
    if (!p)
        return QImage();
    QImage image = p->renderToImage(dpi, dpi, -1, -1, -1, -1, popplerRotation(quarterTurns));
    // PDF pages without a background are transparent: paper is white
    if (image.hasAlphaChannel()) {
        QImage paper(image.size(), QImage::Format_RGB32);
        paper.fill(Qt::white);
        QPainter painter(&paper);
        painter.drawImage(0, 0, image);
        painter.end();
        image = paper;
    }
    return image;
}

QImage PaneroPdfDocument::thumbnail(int page, int side) const
{
    const QSizeF size = pageSize(page);
    if (size.isEmpty())
        return QImage();
    const qreal dpi = 72.0 * side / qMax(size.width(), size.height());
    return render(page, dpi);
}

QList<PaneroPdfDocument::Link> PaneroPdfDocument::links(int page) const
{
    QList<Link> result;
    QMutexLocker locker(&m_lock);
    const std::unique_ptr<Poppler::Page> p(page >= 0 && page < m_sizes.size() ? m_document->page(page) : nullptr);
    if (!p)
        return result;
    const QList<Poppler::Link *> links = p->links();
    for (Poppler::Link *link : links) {
        Link entry;
        entry.area = link->linkArea().normalized();
        if (link->linkType() == Poppler::Link::Goto) {
            const auto *go = static_cast<Poppler::LinkGoto *>(link);
            if (!go->isExternal() && go->destination().pageNumber() > 0) {
                entry.page = go->destination().pageNumber() - 1;
                entry.top = go->destination().isChangeTop() ? qBound(0.0, go->destination().top(), 1.0) : 0;
            }
        } else if (link->linkType() == Poppler::Link::Browse) {
            entry.url = static_cast<Poppler::LinkBrowse *>(link)->url();
        }
        if (entry.page >= 0 || !entry.url.isEmpty())
            result << entry;
    }
    qDeleteAll(links);
    return result;
}

QList<PaneroPdfDocument::Word> PaneroPdfDocument::words(int page) const
{
    QList<Word> result;
    QMutexLocker locker(&m_lock);
    const std::unique_ptr<Poppler::Page> p(page >= 0 && page < m_sizes.size() ? m_document->page(page) : nullptr);
    if (!p)
        return result;
    const QSizeF size = m_sizes.at(page);
    const QList<Poppler::TextBox *> boxes = p->textList();
    for (int i = 0; i < boxes.size(); ++i) {
        Poppler::TextBox *box = boxes.at(i);
        Word word;
        word.text = box->text();
        word.box = normalized(box->boundingBox(), size);
        word.spaceAfter = box->hasSpaceAfter();
        if (i + 1 < boxes.size()) {
            const QRectF next = boxes.at(i + 1)->boundingBox();
            const QRectF current = box->boundingBox();
            // the next word starts a new line when it is not beside this one
            word.lineEnd = next.top() >= current.bottom() - current.height() * 0.3 || next.left() < current.left() - current.height();
        }
        result << word;
    }
    qDeleteAll(boxes);
    return result;
}

QList<QRectF> PaneroPdfDocument::search(int page, const QString &text, bool matchCase) const
{
    QList<QRectF> result;
    if (text.isEmpty())
        return result;
    QMutexLocker locker(&m_lock);
    const std::unique_ptr<Poppler::Page> p(page >= 0 && page < m_sizes.size() ? m_document->page(page) : nullptr);
    if (!p)
        return result;
    const QSizeF size = m_sizes.at(page);
    const QList<QRectF> hits = p->search(text, matchCase ? Poppler::Page::NoSearchFlags : Poppler::Page::IgnoreCase);
    for (const QRectF &hit : hits)
        result << normalized(hit, size);
    return result;
}
