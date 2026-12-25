/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfdocument.h"

#include "paneropdfappearance.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QFontMetricsF>
#include <QLinkedList>
#include <QPainter>
#include <QUuid>

#include <poppler-annotation.h>
#include <poppler-form.h>
#include <poppler-qt5.h>

#include <algorithm>
#include <cmath>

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

/// The length of an arrow's head for a line of @p line points.
double headOf(double line)
{
    return qMax(8.0, line * 4);
}

/// How @p note looks, as Fill & Sign's preview draws it (paneropdffillmode.cpp, paintItem()).
QByteArray appearanceOf(const PaneroPdfDocument::Note &note, const QSizeF &size)
{
    using Kind = PaneroPdfDocument::Note::Kind;
    using PaneroPdfAppearance::fill;
    using PaneroPdfAppearance::stroke;
    const double line = PaneroPdfDocument::Note::lineWidthOf(note.width);
    const auto points = [&size](const QPointF &p) { return QPointF(p.x() * size.width(), p.y() * size.height()); };
    const QRectF corners(points(note.points.value(0)), points(note.points.value(1)));
    QPainterPath path;
    switch (note.kind) {
    case Kind::Highlight:
        for (const QRectF &box : note.boxes)
            path.addRect(QRectF(points(box.topLeft()), points(box.bottomRight())));
        return fill(path, note.colour, size);
    case Kind::Note: {
        const QRectF box = QRectF(corners.topLeft(), QSizeF(PaneroPdfDocument::Note::iconSide(), PaneroPdfDocument::Note::iconSide()));
        path.addRoundedRect(box.adjusted(1, 1, -1, -1), 3, 3);
        QPainterPath lines;
        for (int i = 1; i <= 3; ++i) {
            const qreal y = box.top() + box.height() * (0.2 + 0.2 * i);
            lines.moveTo(box.left() + box.width() * 0.25, y);
            lines.lineTo(box.right() - box.width() * 0.25, y);
        }
        return fill(path, note.colour, size) + stroke(path, note.colour.darker(150), 1, size)
            + stroke(lines, note.colour.lightness() > 140 ? QColor(60, 60, 60) : QColor(Qt::white), 1.2, size);
    }
    case Kind::Arrow: {
        const QPointF tail = corners.topLeft(), head = corners.bottomRight();
        path.moveTo(tail);
        path.lineTo(head);
        const double angle = std::atan2(head.y() - tail.y(), head.x() - tail.x());
        const double spread = 150.0 * M_PI / 180.0;
        for (const double turn : {spread, -spread}) {
            path.moveTo(head);
            path.lineTo(head + QPointF(std::cos(angle + turn), std::sin(angle + turn)) * headOf(line));
        }
        return stroke(path, note.colour, line, size);
    }
    case Kind::Rectangle:
        path.addRect(corners.normalized());
        return stroke(path, note.colour, line, size);
    case Kind::Ellipse:
        path.addEllipse(corners.normalized());
        return stroke(path, note.colour, line, size);
    case Kind::Text: {
        // the letters as shapes, at the size textBox() measures
        QFont font(QStringLiteral("Helvetica"));
        font.setPixelSize(100);
        const QFontMetricsF metrics(font);
        qreal baseline = metrics.ascent();
        const QStringList lines = note.text.split(QLatin1Char('\n'));
        for (const QString &text : lines) {
            path.addText(QPointF(0, baseline), font, text);
            baseline += metrics.lineSpacing();
        }
        const qreal scale = PaneroPdfDocument::Note::textSizeOf(note.width) / 100.0;
        const qreal padding = PaneroPdfDocument::Note::TextPadding;
        const QPointF at = corners.topLeft() + QPointF(padding, padding);
        return fill(QTransform(scale, 0, 0, scale, at.x(), at.y()).map(path), note.colour, size);
    }
    }
    return QByteArray();
}

/// The page's own rotation (/Rotate) in quarter turns clockwise.
int turnsOf(const Poppler::Page &page)
{
    switch (page.orientation()) {
    case Poppler::Page::Landscape:
        return 1;
    case Poppler::Page::UpsideDown:
        return 2;
    case Poppler::Page::Seascape:
        return 3;
    case Poppler::Page::Portrait:
        break;
    }
    return 0;
}

/// The Poppler annotation for @p note on a page of @p size points (as displayed).
std::unique_ptr<Poppler::Annotation> makeAnnotation(const PaneroPdfDocument::Note &note, const QSizeF &size)
{
    using Kind = PaneroPdfDocument::Note::Kind;
    std::unique_ptr<Poppler::Annotation> annotation;
    QRectF boundary;
    const double line = PaneroPdfDocument::Note::lineWidthOf(note.width);
    // a point, normalized each way
    const QSizeF point(size.width() > 0 ? 1 / size.width() : 0, size.height() > 0 ? 1 / size.height() : 0);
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
        const double pad = headOf(line);
        boundary = around(note.points).adjusted(-pad * point.width(), -pad * point.height(), pad * point.width(), pad * point.height());
        annotation.reset(arrow);
        break;
    }
    case Kind::Rectangle:
    case Kind::Ellipse: {
        auto *shape = new Poppler::GeomAnnotation();
        shape->setGeomType(note.kind == Kind::Rectangle ? Poppler::GeomAnnotation::InscribedSquare : Poppler::GeomAnnotation::InscribedCircle);
        // the line runs along the corners the user drew: half of it lies outside
        boundary = around(note.points)
                       .adjusted(-line / 2 * point.width(), -line / 2 * point.height(), line / 2 * point.width(), line / 2 * point.height());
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

/// A name for the check box @p field, to find it in the written file.
QByteArray nameBox(const Poppler::Page &page, const Poppler::FormField &field)
{
    const QRectF place = field.rect().normalized();
    const QList<Poppler::Annotation *> annotations = page.annotations({Poppler::Annotation::AWidget});
    QByteArray name;
    for (Poppler::Annotation *annotation : annotations) {
        const QRectF box = annotation->boundary().normalized();
        if (!name.isEmpty() || (box.topLeft() - place.topLeft()).manhattanLength() > 1e-4 || (box.bottomRight() - place.bottomRight()).manhattanLength() > 1e-4)
            continue;
        const QString unique = QStringLiteral("panero-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        annotation->setUniqueName(unique);
        name = unique.toLatin1();
    }
    qDeleteAll(annotations);
    return name;
}

/// The values go into @p document's fields; @p applied counts them. @p off gets the
/// names of check boxes that Poppler leaves looking ticked.
QString writeFields(const Poppler::Document &document, const QHash<int, PaneroPdfDocument::FieldValue> &values, int *applied, QList<QByteArray> *off)
{
    struct Entry {
        std::shared_ptr<Poppler::Page> page;
        std::shared_ptr<Poppler::FormField> field;
        PaneroPdfDocument::FieldValue value;
    };
    // All of them first: a value is drawn at each place of its field only on pages that are loaded.
    QList<Entry> texts, boxes;
    for (int i = 0; i < document.numPages(); ++i) {
        const std::shared_ptr<Poppler::Page> page(document.page(i));
        if (!page)
            return i18n("Page %1 cannot be read.", i + 1);
        const QList<Poppler::FormField *> fields = page->formFields();
        for (Poppler::FormField *each : fields) {
            const std::shared_ptr<Poppler::FormField> field(each);
            const auto value = values.constFind(field->id());
            if (value == values.constEnd() || field->isReadOnly())
                continue;
            (field->type() == Poppler::FormField::FormButton ? boxes : texts) << Entry{page, field, *value};
        }
    }
    *applied = texts.size() + boxes.size();
    for (const Entry &entry : qAsConst(texts)) {
        if (entry.field->type() == Poppler::FormField::FormText) {
            static_cast<Poppler::FormFieldText *>(entry.field.get())->setText(entry.value.text);
        } else if (entry.field->type() == Poppler::FormField::FormChoice) {
            auto *choice = static_cast<Poppler::FormFieldChoice *>(entry.field.get());
            if (choice->isEditable() && entry.value.chosen.isEmpty())
                choice->setEditChoice(entry.value.text);
            else
                choice->setCurrentChoices(entry.value.chosen);
        }
    }
    // Boxes of one name share a value ("married": Yes, No): first all go off, then one
    // goes on. Poppler ticks each box of that value then, but takes the tick off only
    // the first: the others are switched off in the written file.
    const auto button = [](const Entry &entry) { return static_cast<Poppler::FormFieldButton *>(entry.field.get()); };
    QHash<QString, int> alike;
    for (const Entry &entry : qAsConst(boxes)) {
        if (button(entry)->buttonType() != Poppler::FormFieldButton::CheckBox || !button(entry)->state() || entry.value.checked)
            continue;
        if (alike[entry.field->fullyQualifiedName() + QChar(0) + button(entry)->caption()]++ > 0) {
            const QByteArray name = nameBox(*entry.page, *entry.field);
            if (!name.isEmpty())
                *off << name;
        }
    }
    for (const Entry &entry : qAsConst(boxes)) {
        if (button(entry)->buttonType() == Poppler::FormFieldButton::CheckBox)
            button(entry)->setState(false);
    }
    for (const Entry &entry : qAsConst(boxes)) {
        if (entry.value.checked || button(entry)->buttonType() == Poppler::FormFieldButton::Radio)
            button(entry)->setState(entry.value.checked);
    }
    return QString();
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

/// Takes the document for one call. A search waits until nobody else wants it: a page
/// that comes into view is drawn at once, not after hundreds of searched ones (6-13).
class PaneroPdfDocument::Turn
{
public:
    enum Kind { Now, Later };
    explicit Turn(const PaneroPdfDocument *document, Kind kind = Now)
        : m_document(document)
        , m_kind(kind)
    {
        if (kind == Now)
            ++document->m_waiting;
        document->m_lock.lock();
        while (kind == Later && document->m_waiting > 0)
            document->m_free.wait(&document->m_lock);
    }
    ~Turn()
    {
        if (m_kind == Now && --m_document->m_waiting == 0)
            m_document->m_free.wakeAll();
        m_document->m_lock.unlock();
    }

private:
    Q_DISABLE_COPY(Turn)
    const PaneroPdfDocument *m_document;
    Kind m_kind;
};

std::shared_ptr<PaneroPdfDocument> PaneroPdfDocument::open(const QString &path, const QByteArray &password, Status *status, QByteArray *used)
{
    std::unique_ptr<Poppler::Document> document(Poppler::Document::load(path, password, password));
    if (used)
        *used = password;
    if (document && document->isLocked()) {
        // AES-256 has the password in UTF-8; the older kinds (AES-128, RC4) in 8 bits
        const QString text = QString::fromUtf8(password);
        const QByteArray latin = text.toLatin1();
        if (latin != password && QString::fromLatin1(latin) == text) {
            document.reset(Poppler::Document::load(path, latin, latin));
            if (used)
                *used = latin;
        }
    }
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
    result->m_attachments = document->hasEmbeddedFiles();
    result->m_document = std::move(document);
    *status = Status::Ok;
    return result;
}

PaneroPdfDocument::~PaneroPdfDocument() = default;

QString PaneroPdfDocument::problem(const QString &path)
{
    const QFileInfo file(path);
    if (!file.exists())
        return i18n("It is not there any more.");
    if (file.isDir())
        return i18n("It is a folder.");
    if (!file.isReadable())
        return i18n("You do not have permission to read it.");
    if (file.size() == 0)
        return i18n("The file is empty.");
    return i18n("It is not a PDF file, or it is damaged.");
}

QSizeF PaneroPdfDocument::pageSize(int page) const
{
    return page >= 0 && page < m_sizes.size() ? m_sizes.at(page) : QSizeF();
}

QImage PaneroPdfDocument::render(int page, qreal dpi, int quarterTurns) const
{
    const Turn turn(this);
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
    const Turn turn(this);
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
    const Turn turn(this);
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
    const Turn turn(this, Turn::Later);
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
    const Turn turn(this);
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
            else
                entry.value = button->caption(); // (Poppler: the name of its ticked state)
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
    // the buttons of one field are a group: newer versions of Poppler name none of them
    for (FormField &one : result) {
        for (const FormField &other : qAsConst(result)) {
            if (one.excludes(other) && !one.group.contains(other.id))
                one.group << other.id;
        }
    }
    return result;
}

bool PaneroPdfDocument::isDigitallySigned() const
{
    const Turn turn(this);
    const QVector<Poppler::FormFieldSignature *> fields = m_document->signatures();
    const bool is = std::any_of(fields.begin(), fields.end(), [](const Poppler::FormFieldSignature *field) {
        return field->signatureType() != Poppler::FormFieldSignature::UnsignedSignature;
    });
    qDeleteAll(fields);
    return is;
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
    QList<PaneroPdfAppearance::Look> looks;
    QList<QByteArray> off;
    if (!changes.fields.isEmpty()) {
        const QString problem = writeFields(*document, changes.fields, &applied, &off);
        if (!problem.isEmpty())
            return problem;
    }
    for (int i = 0; i < document->numPages(); ++i) {
        if (!notes.contains(i))
            continue;
        const std::unique_ptr<Poppler::Page> page(document->page(i));
        if (!page)
            return i18n("Page %1 cannot be read.", i + 1);
        for (const Note &note : notes.value(i)) {
            PaneroPdfAppearance::Look look;
            look.page = page->pageSizeF();
            const std::unique_ptr<Poppler::Annotation> annotation = makeAnnotation(note, look.page);
            const QString name = QStringLiteral("panero-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
            annotation->setUniqueName(name);
            page->addAnnotation(annotation.get());
            const QRectF boundary = annotation->boundary();
            look.name = name.toLatin1();
            look.box = QRectF(QPointF(boundary.left() * look.page.width(), boundary.top() * look.page.height()),
                              QPointF(boundary.right() * look.page.width(), boundary.bottom() * look.page.height()));
            look.turns = turnsOf(*page);
            look.content = appearanceOf(note, look.page);
            look.multiply = note.kind == Note::Kind::Highlight;
            if (note.kind == Note::Kind::Rectangle || note.kind == Note::Kind::Ellipse)
                look.inset = Note::lineWidthOf(note.width) / 2;
            looks << look;
        }
    }
    if (applied < changes.fields.size())
        return i18np("A form field was not found in the file.", "%1 form fields were not found in the file.", changes.fields.size() - applied);
    const std::unique_ptr<Poppler::PDFConverter> converter(document->pdfConverter());
    converter->setOutputFileName(target);
    converter->setPDFOptions(converter->pdfOptions() | Poppler::PDFConverter::WithChanges);
    if (!converter->convert())
        return i18n("Poppler could not write the PDF (error %1).", int(converter->lastError()));
    return PaneroPdfAppearance::add(target, looks, off);
}
