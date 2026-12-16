/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfdocument.h"

#include <KLocalizedString>

#include <QFontMetricsF>
#include <QLinkedList>
#include <QMutexLocker>
#include <QPainter>

#include <poppler-annotation.h>
#include <poppler-form.h>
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

QRectF around(const QVector<QPointF> &points)
{
    if (points.isEmpty())
        return QRectF();
    qreal left = points.first().x(), right = left, top = points.first().y(), bottom = top;
    for (const QPointF &point : points) {
        left = qMin(left, point.x());
        right = qMax(right, point.x());
        top = qMin(top, point.y());
        bottom = qMax(bottom, point.y());
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

/// The Poppler annotation for @p note on a page of @p size points (as displayed).
std::unique_ptr<Poppler::Annotation> makeAnnotation(const PaneroPdfDocument::Note &note, const QSizeF &size)
{
    using Kind = PaneroPdfDocument::Note::Kind;
    std::unique_ptr<Poppler::Annotation> annotation;
    QRectF boundary;
    const double line = PaneroPdfDocument::Note::lineWidthOf(note.width);
    // a margin for the line, normalized each way
    const QSizeF pad(size.width() > 0 ? line / size.width() : 0, size.height() > 0 ? line / size.height() : 0);
    switch (note.kind) {
    case Kind::Highlight: {
        auto *highlight = new Poppler::HighlightAnnotation();
        highlight->setHighlightType(Poppler::HighlightAnnotation::Highlight);
        QList<Poppler::HighlightAnnotation::Quad> quads;
        for (const QRectF &box : note.boxes) {
            Poppler::HighlightAnnotation::Quad quad;
            quad.points[0] = box.topLeft();
            quad.points[1] = box.topRight();
            quad.points[2] = box.bottomRight();
            quad.points[3] = box.bottomLeft();
            quad.capStart = false;
            quad.capEnd = false;
            quad.feather = 0.1;
            quads << quad;
            boundary = boundary.isNull() ? box : boundary.united(box);
        }
        highlight->setHighlightQuads(quads);
        annotation.reset(highlight);
        break;
    }
    case Kind::Note: {
        auto *text = new Poppler::TextAnnotation(Poppler::TextAnnotation::Linked);
        text->setTextIcon(QStringLiteral("Note"));
        const QPointF at = note.points.value(0);
        const double side = PaneroPdfDocument::Note::iconSide();
        boundary = QRectF(at, QSizeF(size.width() > 0 ? side / size.width() : 0.03, size.height() > 0 ? side / size.height() : 0.03));
        annotation.reset(text);
        break;
    }
    case Kind::Arrow: {
        auto *arrow = new Poppler::LineAnnotation(Poppler::LineAnnotation::StraightLine);
        // Poppler-Qt5 takes a QLinkedList, deprecated in Qt 5.15 (Poppler-Qt6 takes a QVector)
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        QLinkedList<QPointF> points;
        points << note.points.value(0) << note.points.value(1);
        arrow->setLinePoints(points);
        QT_WARNING_POP
        arrow->setLineEndStyle(Poppler::LineAnnotation::OpenArrow);
        // room for the arrow's head
        boundary = around(note.points).adjusted(-pad.width() * 4, -pad.height() * 4, pad.width() * 4, pad.height() * 4);
        annotation.reset(arrow);
        break;
    }
    case Kind::Rectangle:
    case Kind::Ellipse: {
        auto *shape = new Poppler::GeomAnnotation();
        shape->setGeomType(note.kind == Kind::Rectangle ? Poppler::GeomAnnotation::InscribedSquare : Poppler::GeomAnnotation::InscribedCircle);
        boundary = around(note.points);
        annotation.reset(shape);
        break;
    }
    case Kind::Text: {
        auto *text = new Poppler::TextAnnotation(Poppler::TextAnnotation::InPlace);
        QFont font(QStringLiteral("Helvetica"));
        font.setPointSizeF(PaneroPdfDocument::Note::textSizeOf(note.width));
        text->setTextFont(font);
        text->setTextColor(note.colour);
        // the box the text needs, in points, then normalized
        const QSizeF box = PaneroPdfDocument::Note::textBox(note.text, note.width);
        const QPointF at = note.points.value(0);
        boundary = QRectF(at, QSizeF(size.width() > 0 ? box.width() / size.width() : 0.2, size.height() > 0 ? box.height() / size.height() : 0.05));
        annotation.reset(text);
        break;
    }
    }
    annotation->setBoundary(boundary.intersected(QRectF(0, 0, 1, 1)));
    if (!note.text.isEmpty())
        annotation->setContents(note.text);
    Poppler::Annotation::Style style = annotation->style();
    // a Text note's colour is its letters' (setTextColor); this one would fill its box
    style.setColor(note.kind == Kind::Text ? QColor(Qt::transparent) : note.colour);
    style.setOpacity(1.0);
    // a Text note has no frame; the others draw with the chosen width
    style.setWidth(note.kind == Kind::Text || note.kind == Kind::Highlight || note.kind == Kind::Note ? 0.0 : line);
    annotation->setStyle(style);
    annotation->setCreationDate(QDateTime::currentDateTime());
    annotation->setModificationDate(QDateTime::currentDateTime());
    return annotation;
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

QSizeF PaneroPdfDocument::Note::textBox(const QString &text, int width)
{
    // measured at 100 px and scaled: a point is a pixel here, whatever the screen
    QFont font(QStringLiteral("Helvetica"));
    font.setPixelSize(100);
    const QFontMetricsF metrics(font);
    const qreal scale = textSizeOf(width) / 100.0;
    qreal widest = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines)
        widest = qMax(widest, metrics.horizontalAdvance(line));
    return QSizeF(widest * scale + 2 * TextPadding, metrics.lineSpacing() * scale * lines.size() + 2 * TextPadding);
}

QList<PaneroPdfDocument::FormField> PaneroPdfDocument::formFields(int page) const
{
    QList<FormField> result;
    QMutexLocker locker(&m_lock);
    const std::unique_ptr<Poppler::Page> p(page >= 0 && page < m_sizes.size() ? m_document->page(page) : nullptr);
    if (!p)
        return result;
    const QList<Poppler::FormField *> fields = p->formFields();
    for (Poppler::FormField *field : fields) {
        if (!field->isVisible())
            continue;
        FormField entry;
        entry.id = field->id();
        entry.page = page;
        entry.area = field->rect().normalized();
        entry.name = field->fullyQualifiedName();
        entry.label = field->uiName();
        entry.readOnly = field->isReadOnly();
        switch (field->type()) {
        case Poppler::FormField::FormText: {
            const auto *text = static_cast<Poppler::FormFieldText *>(field);
            if (text->textType() == Poppler::FormFieldText::FileSelect)
                continue;
            entry.kind = FormField::Kind::Text;
            entry.text = text->text();
            entry.multiline = text->textType() == Poppler::FormFieldText::Multiline;
            entry.password = text->isPassword();
            entry.maxLength = text->maximumLength();
            entry.fontSize = text->getFontSize();
            break;
        }
        case Poppler::FormField::FormButton: {
            const auto *button = static_cast<Poppler::FormFieldButton *>(field);
            if (button->buttonType() == Poppler::FormFieldButton::Push)
                continue;
            entry.kind = button->buttonType() == Poppler::FormFieldButton::Radio ? FormField::Kind::Radio : FormField::Kind::CheckBox;
            entry.checked = button->state();
            if (entry.kind == FormField::Kind::Radio)
                entry.group = button->siblings();
            break;
        }
        case Poppler::FormField::FormChoice: {
            const auto *choice = static_cast<Poppler::FormFieldChoice *>(field);
            entry.kind = choice->choiceType() == Poppler::FormFieldChoice::ComboBox ? FormField::Kind::ComboBox : FormField::Kind::ListBox;
            entry.choices = choice->choices();
            entry.chosen = choice->currentChoices();
            entry.editable = choice->isEditable();
            entry.multiSelect = choice->multiSelect();
            if (entry.editable)
                entry.text = choice->editChoice();
            break;
        }
        case Poppler::FormField::FormSignature:
            continue; // a digital signature: not Panero's (TOOLS-SPEC §2.2)
        }
        result << entry;
    }
    qDeleteAll(fields);
    return result;
}

QString PaneroPdfDocument::writeChanges(const QString &source, const Changes &changes, const QString &target)
{
    std::unique_ptr<Poppler::Document> document(Poppler::Document::load(source));
    if (!document || document->isLocked())
        return i18n("The PDF cannot be read again.");
    QHash<int, QList<Note>> notes;
    for (const Note &note : changes.notes)
        notes[note.page] << note;
    int applied = 0;
    for (int i = 0; i < document->numPages(); ++i) {
        const bool hasNotes = notes.contains(i);
        if (changes.fields.isEmpty() && !hasNotes)
            continue;
        const std::unique_ptr<Poppler::Page> page(document->page(i));
        if (!page)
            return i18n("Page %1 cannot be read.", i + 1);
        if (!changes.fields.isEmpty()) {
            const QList<Poppler::FormField *> fields = page->formFields();
            for (Poppler::FormField *field : fields) {
                const auto value = changes.fields.constFind(field->id());
                if (value == changes.fields.constEnd() || field->isReadOnly())
                    continue;
                ++applied;
                switch (field->type()) {
                case Poppler::FormField::FormText:
                    static_cast<Poppler::FormFieldText *>(field)->setText(value->text);
                    break;
                case Poppler::FormField::FormButton:
                    static_cast<Poppler::FormFieldButton *>(field)->setState(value->checked);
                    break;
                case Poppler::FormField::FormChoice: {
                    auto *choice = static_cast<Poppler::FormFieldChoice *>(field);
                    if (choice->isEditable() && value->chosen.isEmpty())
                        choice->setEditChoice(value->text);
                    else
                        choice->setCurrentChoices(value->chosen);
                    break;
                }
                case Poppler::FormField::FormSignature:
                    break;
                }
            }
            qDeleteAll(fields);
        }
        for (const Note &note : notes.value(i)) {
            const std::unique_ptr<Poppler::Annotation> annotation = makeAnnotation(note, page->pageSizeF());
            page->addAnnotation(annotation.get());
        }
    }
    if (applied < changes.fields.size())
        return i18np("A form field was not found in the file.", "%1 form fields were not found in the file.", changes.fields.size() - applied);
    const std::unique_ptr<Poppler::PDFConverter> converter(document->pdfConverter());
    converter->setOutputFileName(target);
    converter->setPDFOptions(converter->pdfOptions() | Poppler::PDFConverter::WithChanges);
    if (!converter->convert())
        return i18n("Poppler could not write the PDF (error %1).", int(converter->lastError()));
    return QString();
}
