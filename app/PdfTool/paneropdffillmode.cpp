/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdffillmode.h"
#include "../panerowording.h"

#include "paneropdfpagesmode.h" // restore(): Panero's Undo puts the original back
#include "paneropdfphotopage.h" // the photo types

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerounsaved.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/paneronewfiles.h"
#include "../ToolKit/paneroprogram.h"
#include "../ToolKit/panerosavepopup.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolicons.h"
#include "../ToolKit/panerotooltiles.h"
#include "../ToolKit/panerotrashcopy.h"
#include "../ToolKit/panerowork.h"
#include "../Tools/panerotoolhost.h"

#include <KLocalizedString>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>

using Kind = PaneroPdfDocument::Note::Kind;
using FieldKind = PaneroPdfDocument::FormField::Kind;

namespace
{
QJsonArray jsonOf(const QRectF &rect)
{
    return QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()};
}

QRectF rectOf(const QJsonValue &value)
{
    const QJsonArray numbers = value.toArray();
    return QRectF(numbers.at(0).toDouble(), numbers.at(1).toDouble(), numbers.at(2).toDouble(), numbers.at(3).toDouble());
}

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

QString centre(const QWidget *widget)
{
    const QPoint point = widget->mapToGlobal(widget->rect().center());
    return QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
}

QString rectText(const QRectF &r)
{
    return QStringLiteral("%1,%2,%3,%4").arg(r.x(), 0, 'f', 3).arg(r.y(), 0, 'f', 3).arg(r.width(), 0, 'f', 3).arg(r.height(), 0, 'f', 3);
}

QColor mixed(const QColor &a, const QColor &b, qreal amount)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * amount, a.greenF() + (b.greenF() - a.greenF()) * amount,
                            a.blueF() + (b.blueF() - a.blueF()) * amount);
}

QColor accent()
{
    return PaneroPopup::toneColor(PaneroPopup::Information);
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

QPointF clamped(const QPointF &point)
{
    return QPointF(qBound(0.0, point.x(), 1.0), qBound(0.0, point.y(), 1.0));
}

double distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double length = QPointF::dotProduct(ab, ab);
    const double t = length > 0 ? qBound(0.0, QPointF::dotProduct(p - a, ab) / length, 1.0) : 0.0;
    const QPointF nearest = a + t * ab;
    return std::hypot(p.x() - nearest.x(), p.y() - nearest.y());
}

/// A check box or a radio button of a form, drawn to fit its field at any zoom.
class FieldCheck : public QAbstractButton
{
public:
    FieldCheck(bool radio, QWidget *parent)
        : QAbstractButton(parent)
        , m_radio(radio)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void nextCheckState() override
    {
        // a radio button is turned off by choosing another one
        if (!m_radio || !isChecked())
            setChecked(!isChecked());
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor tone = accent();
        painter.setPen(QPen(hasFocus() ? tone : mixed(Qt::white, tone, 0.55), hasFocus() ? 2 : 1));
        painter.setBrush(isEnabled() ? mixed(Qt::white, tone, 0.12) : QColor(240, 240, 240));
        if (m_radio)
            painter.drawEllipse(box);
        else
            painter.drawRect(box);
        if (!isChecked())
            return;
        const qreal side = qMin(box.width(), box.height());
        const QPointF c = box.center();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(17, 17, 17));
        if (m_radio) {
            painter.drawEllipse(c, side * 0.25, side * 0.25);
            return;
        }
        QPen pen(QColor(17, 17, 17), qMax(1.5, side * 0.12), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        const qreal h = side * 0.5;
        painter.drawPolyline(QPolygonF({c + QPointF(-h * 0.6, 0), c + QPointF(-h * 0.15, h * 0.45), c + QPointF(h * 0.65, -h * 0.5)}));
    }

private:
    bool m_radio;
};

/// Where a signature is drawn with the mouse, a touchpad or a pen.
class SignaturePad : public QWidget
{
public:
    explicit SignaturePad(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumSize(480, 180);
        setCursor(Qt::CrossCursor);
        setAccessibleName(i18n("Signature pad"));
    }

    bool isEmpty() const { return m_strokes.isEmpty(); }

    void clear()
    {
        m_strokes.clear();
        update();
        if (changed)
            changed();
    }

    /// The strokes in ink on a transparent background, three times the pad's size, trimmed.
    QImage image() const
    {
        QImage canvas(size() * 3, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(3, 3);
        paintStrokes(painter);
        painter.end();
        return PaneroPdfFill::trimmed(canvas.convertToFormat(QImage::Format_ARGB32));
    }

    std::function<void()> changed;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        // paper, whatever the theme
        painter.setPen(QPen(QColor(200, 200, 200), 1));
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        const int line = height() * 3 / 4;
        painter.setPen(QPen(QColor(170, 170, 170), 1, Qt::DashLine));
        painter.drawLine(24, line, width() - 24, line);
        painter.setPen(QColor(150, 150, 150));
        painter.drawText(QRect(8, line - 22, 20, 20), Qt::AlignCenter, QStringLiteral("×"));
        if (m_strokes.isEmpty())
            painter.drawText(rect().adjusted(0, 0, 0, -height() / 3), Qt::AlignCenter, i18n("Sign here"));
        paintStrokes(painter);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        m_strokes << QPolygonF({QPointF(event->pos())});
        update();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton) || m_strokes.isEmpty())
            return;
        m_strokes.last() << QPointF(event->pos());
        update();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton || m_strokes.isEmpty())
            return;
        if (m_strokes.last().size() == 1) // a dot
            m_strokes.last() << m_strokes.last().first() + QPointF(0.5, 0.5);
        update();
        if (changed)
            changed();
    }

private:
    void paintStrokes(QPainter &painter) const
    {
        painter.setPen(QPen(QColor(20, 30, 90), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        for (const QPolygonF &stroke : m_strokes)
            painter.drawPolyline(stroke);
    }

    QList<QPolygonF> m_strokes;
};

/// @p image on a light chequerboard (transparency shows), fitted into @p size.
QPixmap onChequers(const QImage &image, const QSize &size)
{
    QPixmap result(size);
    result.fill(Qt::white);
    QPainter painter(&result);
    const int cell = 8;
    for (int y = 0; y < size.height(); y += cell) {
        for (int x = 0; x < size.width(); x += cell) {
            if (((x + y) / cell) % 2)
                painter.fillRect(x, y, cell, cell, QColor(232, 232, 232));
        }
    }
    if (!image.isNull()) {
        const QSize fitted = image.size().scaled(size - QSize(16, 16), Qt::KeepAspectRatio);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(QRect(QPoint((size.width() - fitted.width()) / 2, (size.height() - fitted.height()) / 2), fitted), image);
    }
    return result;
}
}

// ---- building ----------------------------------------------------------------

PaneroPdfFillMode::PaneroPdfFillMode(QMainWindow *window, PaneroPdfView *view, PaneroToolHost *host)
    : QObject(window)
    , m_window(window)
    , m_view(view)
    , m_host(host)
    , m_unsaved(new PaneroUnsaved(QStringLiteral("pdf-fill"), this))
{
    buildBar(window);
    buildPanel();
    connect(m_view, &PaneroPdfView::layoutChanged, this, [this]() {
        if (!m_active)
            return;
        placeEditors();
        if (m_textEditor) {
            const QPointF at = m_view->mapToView(m_textPage, m_textAt);
            m_textEditor->move(at.toPoint() - QPoint(PaneroPdfDocument::Note::TextPadding, PaneroPdfDocument::Note::TextPadding));
        }
    });
    connect(m_view, &PaneroPdfView::selectionFinished, this, [this]() {
        if (m_active && m_tool == Tool::Notes && m_noteTool == int(Kind::Highlight))
            highlightSelection();
    });
}

PaneroPdfFillMode::~PaneroPdfFillMode() = default;

void PaneroPdfFillMode::trace(const QString &text) const
{
    if (tracing())
        qInfo("ui: pdf fill %s", qPrintable(text));
}

void PaneroPdfFillMode::buildBar(QMainWindow *window)
{
    // TOOLS-SPEC §1.1: Undo and Redo on the left, the tools in the middle, Cancel beside Save
    // on the right (as Pages and Trim; the owner's Q3 on 0.10.0~dev.1, D-066).
    m_bar = new PaneroModeBar(i18n("Fill & Sign"), QStringLiteral("pdfFillBar"), window);
    const auto make = [this, window](const char *icon, const QString &text, const QKeySequence &key) {
        auto *action = new QAction(PaneroToolIcons::icon(QString::fromLatin1(icon)), text, this);
        action->setEnabled(false);
        if (!key.isEmpty()) {
            action->setShortcut(key);
            window->addAction(action);
            m_keys.append(action);
        }
        return action;
    };
    m_undo = make("edit-undo", i18n("Undo"), QKeySequence::Undo);
    m_undo->setToolTip(i18n("Undo the last change to signatures and notes (Ctrl+Z); what you type has its own Undo"));
    m_redo = make("edit-redo", i18n("Redo"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
    m_redo->setToolTip(i18n("Redo (Ctrl+Shift+Z)"));
    m_bar->addButton(m_undo);
    m_bar->addButton(m_redo);
    m_bar->addStretch();
    m_tools = new PaneroSegmented(m_bar);
    m_tools->setObjectName(QStringLiteral("pdfFillTools"));
    m_tools->addOption(i18nc("@option Fill & Sign tool", "Fill"), i18n("Type into the form's fields"));
    m_tools->addOption(i18nc("@option Fill & Sign tool", "Sign"), i18n("Put a picture of your signature on the page"));
    m_tools->addOption(i18nc("@option Fill & Sign tool", "Notes"), i18n("Highlight text, add notes, arrows, shapes and text"));
    m_bar->addWidget(m_tools);
    m_bar->addStretch();
    m_cancel = make("dialog-cancel", i18n("Cancel"), QKeySequence());
    m_cancel->setToolTip(i18n("Leave Fill & Sign without saving (Esc)"));
    m_bar->addFixed(m_cancel);
    m_save = make("document-save", i18n("Save"), QKeySequence::Save);
    m_save->setToolTip(PANERO_TEXT(i18n("Write into the file; the original goes to the Trash (Ctrl+S)"), i18n("Write into the file; the original goes to the Recycle Bin (Ctrl+S)")));
    m_bar->addPrimary(m_save);

    auto *redo2 = new QAction(this);
    redo2->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Y));
    redo2->setEnabled(false);
    window->addAction(redo2);
    m_keys.append(redo2);
    connect(redo2, &QAction::triggered, m_redo, &QAction::trigger);

    connect(m_cancel, &QAction::triggered, this, [this]() {
        if (confirmLeave())
            Q_EMIT leaveRequested();
    });
    connect(m_undo, &QAction::triggered, this, &PaneroPdfFillMode::undo);
    connect(m_redo, &QAction::triggered, this, &PaneroPdfFillMode::redo);
    connect(m_save, &QAction::triggered, this, &PaneroPdfFillMode::save);
    connect(m_tools, &PaneroSegmented::currentChanged, this, [this](int index) {
        setTool(Tool(qBound(0, index, 2)));
    });
}

void PaneroPdfFillMode::buildPanel()
{
    m_panel = new QWidget;
    m_panel->setObjectName(QStringLiteral("pdfFillPanel"));
    m_panel->setMinimumWidth(300);
    m_panel->setMaximumWidth(340);
    m_panel->hide();
    auto *outer = new QVBoxLayout(m_panel);
    outer->setContentsMargins(0, 10, 0, 10);
    m_pages = new QStackedWidget(m_panel);
    m_pages->addWidget(buildFillPage());
    m_pages->addWidget(buildSignPage());
    m_pages->addWidget(buildNotesPage());
    outer->addWidget(m_pages);
}

namespace
{
QWidget *panelPage(QVBoxLayout **layout)
{
    auto *page = new QWidget;
    *layout = new QVBoxLayout(page);
    (*layout)->setContentsMargins(14, 4, 14, 14);
    (*layout)->setSpacing(6);
    return page;
}

QLabel *hintLabel(const QString &text, QWidget *parent)
{
    auto *hint = new QLabel(text, parent);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    return hint;
}
}

QWidget *PaneroPdfFillMode::buildFillPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = panelPage(&layout);
    layout->addWidget(paneroSectionTitle(i18n("Form"), page));
    m_fieldCount = new QLabel(page);
    m_fieldCount->setObjectName(QStringLiteral("pdfFillFieldCount"));
    m_fieldCount->setWordWrap(true);
    layout->addWidget(m_fieldCount);
    layout->addWidget(hintLabel(i18n("Click a field and type; Tab goes to the next one. Save writes what you typed into the PDF, "
                                     "so other PDF readers show it too."),
                                page));
    layout->addStretch();
    return page;
}

QWidget *PaneroPdfFillMode::buildSignPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = panelPage(&layout);
    // TOOLS-SPEC §2.2: the page says clearly what a signature here is
    auto *notice = new QLabel(page);
    notice->setObjectName(QStringLiteral("pdfFillSignNotice"));
    notice->setWordWrap(true);
    notice->setTextFormat(Qt::RichText);
    notice->setText(QStringLiteral("<b>%1</b><br>%2").arg(i18n("A picture of your signature"),
                                                         i18n("Panero puts a picture of your signature on the page. It is not a digital "
                                                              "signature: it carries no certificate and does not prove who signed.")));
    const QColor tone = accent();
    notice->setStyleSheet(QStringLiteral("QLabel { background: rgba(%1, %2, %3, 36); border-radius: 6px; padding: 8px; }")
                              .arg(tone.red())
                              .arg(tone.green())
                              .arg(tone.blue()));
    layout->addWidget(notice);
    layout->addSpacing(4);
    layout->addWidget(paneroSectionTitle(i18n("Your Signatures"), page));
    m_signatures = new QListWidget(page);
    m_signatures->setObjectName(QStringLiteral("pdfFillSignatures"));
    m_signatures->setAccessibleName(i18n("Your signatures"));
    m_signatures->setIconSize(QSize(240, 72));
    m_signatures->setSpacing(3);
    m_signatures->setUniformItemSizes(true);
    m_signatures->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_signatures->setMinimumHeight(100);
    layout->addWidget(m_signatures, 1);
    m_noSignatures = hintLabel(i18n("No signature yet: draw one, or take it from a photo of your signature on paper."), page);
    layout->addWidget(m_noSignatures);
    auto *row = new QHBoxLayout;
    auto *draw = new QPushButton(PaneroToolIcons::icon(QStringLiteral("panero-signature")), i18n("Draw…"), page);
    draw->setObjectName(QStringLiteral("pdfFillDraw"));
    draw->setToolTip(i18n("Draw your signature with the mouse, a touchpad or a pen"));
    auto *photo = new QPushButton(i18n("From a Photo…"), page);
    photo->setObjectName(QStringLiteral("pdfFillPhoto"));
    photo->setToolTip(i18n("Take your signature from a photo of it on white paper"));
    row->addWidget(draw);
    row->addWidget(photo);
    layout->addLayout(row);
    m_removeSignature = new QPushButton(i18n("Remove Signature…"), page);
    m_removeSignature->setObjectName(QStringLiteral("pdfFillRemoveSignature"));
    m_removeSignature->setFlat(true);
    m_removeSignature->setEnabled(false);
    layout->addWidget(m_removeSignature, 0, Qt::AlignLeft);
    layout->addWidget(hintLabel(i18n("Click a signature to put it on the page you are reading, then drag it into place; "
                                     "drag its corner to make it bigger or smaller. Your signatures are kept in Panero's "
                                     "data folder, readable by you only."),
                                page));
    layout->addStretch();

    connect(draw, &QPushButton::clicked, this, &PaneroPdfFillMode::drawSignature);
    connect(photo, &QPushButton::clicked, this, &PaneroPdfFillMode::signatureFromPhoto);
    connect(m_removeSignature, &QPushButton::clicked, this, &PaneroPdfFillMode::removeSignature);
    connect(m_signatures, &QListWidget::itemSelectionChanged, this, [this]() {
        m_removeSignature->setEnabled(!m_signatures->selectedItems().isEmpty());
    });
    connect(m_signatures, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        placeSignature(item->data(Qt::UserRole).toString());
    });
    connect(m_signatures, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        placeSignature(item->data(Qt::UserRole).toString());
    });
    return page;
}

QWidget *PaneroPdfFillMode::buildNotesPage()
{
    QVBoxLayout *layout = nullptr;
    QWidget *page = panelPage(&layout);
    layout->addWidget(paneroSectionTitle(i18n("Tool"), page));
    // Markup's tiles (PH-5), with a note instead of blur and pixelate
    struct Tile {
        int tool;
        const char *icon;
        QString text;
        QString tip;
    };
    const QList<Tile> tiles{
        {Select, "panero-markup-select", i18n("Select"), i18n("Select a note to move it, change its color or size, or remove it (Delete)")},
        {int(Kind::Highlight), "panero-markup-highlight", i18n("Highlight"), i18n("Select text with the mouse to highlight it")},
        {int(Kind::Note), "panero-note", i18n("Note"), i18n("Click where the note goes, then write it")},
        {int(Kind::Arrow), "panero-markup-arrow", i18n("Arrow"), i18n("Drag from where the arrow starts to where it points")},
        {int(Kind::Rectangle), "panero-markup-rectangle", i18n("Rectangle"), i18n("Drag to draw a rectangle")},
        {int(Kind::Ellipse), "panero-markup-ellipse", i18n("Ellipse"), i18n("Drag to draw an ellipse")},
        {int(Kind::Text), "panero-markup-text", i18n("Text"), i18n("Click where the text goes, type, then press Enter")},
    };
    auto *grid = new QGridLayout;
    grid->setSpacing(2);
    m_noteTools = new QButtonGroup(page);
    m_noteTools->setExclusive(true);
    for (int i = 0; i < tiles.size(); ++i) {
        auto *tile = new PaneroToolTile(PaneroToolIcons::icon(QString::fromLatin1(tiles.at(i).icon)), tiles.at(i).text, page);
        tile->setObjectName(QStringLiteral("pdfFillNoteTool%1").arg(tiles.at(i).tool + 1));
        tile->setToolTip(tiles.at(i).tip);
        grid->addWidget(tile, i / 4, i % 4);
        m_noteTools->addButton(tile, tiles.at(i).tool + 1);
    }
    m_noteTools->button(Select + 1)->setChecked(true);
    connect(m_noteTools, &QButtonGroup::idClicked, this, [this](int id) {
        setNoteTool(id - 1);
    });
    layout->addLayout(grid);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Color"), page));
    auto *colours = new QHBoxLayout;
    colours->setSpacing(2);
    const QVector<QPair<QColor, QString>> palette{
        {QColor(230, 40, 40), i18n("Red")},   {QColor(255, 204, 0), i18n("Yellow")},  {QColor(40, 170, 80), i18n("Green")},
        {QColor(30, 120, 230), i18n("Blue")}, {QColor(255, 255, 255), i18n("White")}, {QColor(20, 20, 20), i18n("Black")},
    };
    for (int i = 0; i < palette.size(); ++i) {
        auto *swatch = new PaneroSwatch(palette.at(i).first, palette.at(i).second, page);
        swatch->setObjectName(QStringLiteral("pdfFillColour%1").arg(i));
        m_swatches.append(swatch);
        colours->addWidget(swatch);
        connect(swatch, &QToolButton::clicked, this, [this, swatch]() {
            if (m_noteTool == int(Kind::Highlight) || (m_selected >= 0 && !m_items.at(m_selected).isSignature
                                                         && m_items.at(m_selected).note.kind == Kind::Highlight))
                m_highlightColour = swatch->colour();
            else
                m_colour = swatch->colour();
            applyStyle();
        });
    }
    colours->addStretch();
    layout->addLayout(colours);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Size"), page));
    m_size = new PaneroSegmented(page);
    m_size->setObjectName(QStringLiteral("pdfFillSize"));
    m_size->addOption(i18n("Small"), i18n("Thin lines and small text"));
    m_size->addOption(i18n("Medium"));
    m_size->addOption(i18n("Large"), i18n("Thick lines and large text"));
    m_size->setCurrent(m_width - 1);
    connect(m_size, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (m_updating)
            return;
        m_width = index + 1;
        applyStyle();
    });
    layout->addWidget(m_size);
    layout->addSpacing(8);
    layout->addWidget(hintLabel(i18n("Notes are saved into the PDF as notes other PDF readers show too. With Select, drag a note "
                                     "to move it; Delete removes it."),
                                page));
    layout->addStretch();
    return page;
}

// ---- the mode -------------------------------------------------------------------

void PaneroPdfFillMode::begin(const QString &path, const PaneroSafeWriter::Original &original, const std::shared_ptr<PaneroPdfDocument> &document)
{
    m_path = path;
    m_document = document;
    ++m_generation;
    m_original = original;
    m_items.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    m_changedFields.clear();
    m_selected = -1;
    m_drag = Drag::None;
    m_kept = PaneroUnsaved::find(QStringLiteral("pdf-fill"), original);
    m_active = true;
    m_busy = false;
    m_bar->show();
    m_panel->show();
    m_panel->setEnabled(true);
    m_tools->setEnabled(true);
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(true);
    m_cancel->setEnabled(true);
    m_view->setLayer(this);
    m_tools->setCurrent(0);
    setTool(Tool::Fill);
    fillSignatures();
    loadFields();
    updateActions();
    trace(QStringLiteral("on pages=%1").arg(document->pageCount()));
}

void PaneroPdfFillMode::end()
{
    if (!m_active)
        return;
    cancelText();
    for (const Field &field : qAsConst(m_fields))
        delete field.editor;
    m_fields.clear();
    m_items.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    m_changedFields.clear();
    m_selected = -1;
    m_drag = Drag::None;
    m_unsaved->clear(); // saved, or given up
    m_view->setLayer(nullptr);
    m_view->clearSelection();
    m_view->viewport()->unsetCursor();
    m_bar->hide();
    m_panel->hide();
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(false);
    m_cancel->setEnabled(false);
    m_active = false;
    ++m_generation;
    m_document.reset();
    trace(QStringLiteral("off"));
}

bool PaneroPdfFillMode::isChanged() const
{
    return !m_changedFields.isEmpty() || !m_items.isEmpty();
}

bool PaneroPdfFillMode::escape()
{
    if (m_busy)
        return false;
    if (m_textEditor) {
        cancelText();
        return false;
    }
    if (m_drag != Drag::None) {
        if (m_drag != Drag::Draw)
            m_items = m_dragBefore;
        m_drag = Drag::None;
        m_view->viewport()->update();
        return false;
    }
    if (m_selected >= 0) {
        select(-1);
        return false;
    }
    if (m_view->hasSelection()) {
        m_view->clearSelection();
        return false;
    }
    return confirmLeave();
}

bool PaneroPdfFillMode::confirmLeave()
{
    if (m_busy)
        return false;
    if (!isChanged())
        return true;
    PaneroPopup popup(m_window, PaneroPopup::Warning, i18n("Leave Fill & Sign without saving?"),
                      i18n("What you typed, signed or drew in “%1” is not saved.", fileName(m_path)));
    popup.addButton(i18n("Keep Working"), QIcon(), 2, PaneroPopup::Cancel); // never 0: PaneroPopup takes 0 for no answer
    popup.addButton(i18n("Leave Without Saving"), QIcon(), 1, PaneroPopup::Primary);
    popup.setDefaultResult(2);
    return popup.run() == 1;
}

void PaneroPdfFillMode::setTool(Tool tool)
{
    commitText();
    m_tool = tool;
    m_pages->setCurrentIndex(int(tool));
    // the fields take the mouse in Fill only; signatures and notes may lie over them
    for (const Field &field : qAsConst(m_fields))
        field.editor->setAttribute(Qt::WA_TransparentForMouseEvents, tool != Tool::Fill);
    if (tool != Tool::Notes)
        m_view->clearSelection();
    m_view->viewport()->unsetCursor();
    trace(QStringLiteral("tool %1").arg(tool == Tool::Fill ? QStringLiteral("fill") : tool == Tool::Sign ? QStringLiteral("sign") : QStringLiteral("notes")));
    QTimer::singleShot(200, this, &PaneroPdfFillMode::traceGeometry);
}

void PaneroPdfFillMode::setNoteTool(int tool)
{
    commitText();
    m_noteTool = tool;
    if (tool != Select)
        select(-1);
    m_view->clearSelection();
    m_updating = true;
    for (PaneroSwatch *swatch : qAsConst(m_swatches))
        swatch->setChecked(swatch->colour() == currentColour());
    m_updating = false;
    trace(QStringLiteral("note tool %1").arg(tool));
}

QColor PaneroPdfFillMode::currentColour() const
{
    if (m_selected >= 0 && !m_items.at(m_selected).isSignature)
        return m_items.at(m_selected).note.colour;
    return m_noteTool == int(Kind::Highlight) ? m_highlightColour : m_colour;
}

void PaneroPdfFillMode::applyStyle()
{
    // the chosen colour and size go to the selected note as well
    if (m_selected >= 0 && !m_items.at(m_selected).isSignature) {
        QList<Item> items = m_items;
        PaneroPdfDocument::Note &note = items[m_selected].note;
        const QColor colour = note.kind == Kind::Highlight ? m_highlightColour : m_colour;
        if (note.colour != colour || note.width != m_width) {
            note.colour = colour;
            note.width = m_width;
            changeItems(items, m_items);
        }
    }
    m_updating = true;
    for (PaneroSwatch *swatch : qAsConst(m_swatches))
        swatch->setChecked(swatch->colour() == currentColour());
    m_updating = false;
    trace(QStringLiteral("style colour=%1 size=%2").arg(currentColour().name()).arg(m_width));
}

void PaneroPdfFillMode::updateActions()
{
    m_undo->setEnabled(m_active && !m_busy && !m_undoStack.isEmpty());
    m_redo->setEnabled(m_active && !m_busy && !m_redoStack.isEmpty());
    m_save->setEnabled(m_active && !m_busy && isChanged());
    if (m_active && isChanged())
        m_unsaved->keep(m_original, [this]() { return state(); });
    else
        m_unsaved->clear();
}

// ---- unsaved work (review 3-8) ----------------------------------------------------

QJsonObject PaneroPdfFillMode::state() const
{
    QJsonArray fields, items;
    for (const Field &field : m_fields) {
        const auto changed = m_changedFields.constFind(field.field.id);
        if (changed == m_changedFields.constEnd() || field.field.password)
            continue; // (a password is not written to a file)
        QJsonArray chosen;
        for (int row : changed->chosen)
            chosen.append(row);
        fields.append(QJsonObject{{QStringLiteral("id"), field.field.id},
                                  {QStringLiteral("text"), changed->text},
                                  {QStringLiteral("checked"), changed->checked},
                                  {QStringLiteral("chosen"), chosen}});
    }
    for (const Item &item : m_items) {
        if (item.isSignature) {
            QByteArray png;
            QBuffer buffer(&png);
            buffer.open(QIODevice::WriteOnly);
            item.signature.image.save(&buffer, "PNG");
            items.append(QJsonObject{{QStringLiteral("page"), item.signature.page},
                                     {QStringLiteral("area"), jsonOf(item.signature.area)},
                                     {QStringLiteral("signature"), QString::fromLatin1(png.toBase64())}});
            continue;
        }
        const PaneroPdfDocument::Note &note = item.note;
        QJsonArray boxes, points;
        for (const QRectF &box : note.boxes)
            boxes.append(jsonOf(box));
        for (const QPointF &point : note.points)
            points.append(QJsonArray{point.x(), point.y()});
        items.append(QJsonObject{{QStringLiteral("page"), note.page},
                                 {QStringLiteral("kind"), int(note.kind)},
                                 {QStringLiteral("boxes"), boxes},
                                 {QStringLiteral("points"), points},
                                 {QStringLiteral("colour"), note.colour.name()},
                                 {QStringLiteral("width"), note.width},
                                 {QStringLiteral("text"), note.text}});
    }
    return QJsonObject{{QStringLiteral("fields"), fields}, {QStringLiteral("items"), items}};
}

void PaneroPdfFillMode::restore(const QJsonObject &state)
{
    QHash<int, QJsonObject> values;
    for (const QJsonValue &value : state.value(QStringLiteral("fields")).toArray())
        values.insert(value.toObject().value(QStringLiteral("id")).toInt(-1), value.toObject());
    for (int i = 0; i < m_fields.size(); ++i) {
        const Field &field = m_fields.at(i);
        if (!values.contains(field.field.id) || field.field.readOnly || m_changedFields.contains(field.field.id))
            continue; // (what was typed since the form was opened stays)
        const QJsonObject kept = values.value(field.field.id);
        PaneroPdfDocument::FieldValue value;
        value.text = kept.value(QStringLiteral("text")).toString();
        value.checked = kept.value(QStringLiteral("checked")).toBool();
        for (const QJsonValue &row : kept.value(QStringLiteral("chosen")).toArray())
            value.chosen << row.toInt(-1);
        setEditor(field, value);
        fieldEdited(i);
    }
    QList<Item> items = m_items;
    for (const QJsonValue &value : state.value(QStringLiteral("items")).toArray()) {
        const QJsonObject object = value.toObject();
        const int page = object.value(QStringLiteral("page")).toInt(-1);
        if (page < 0 || page >= m_document->pageCount())
            continue;
        Item item;
        item.isSignature = object.contains(QStringLiteral("signature"));
        if (item.isSignature) {
            item.signature.page = page;
            item.signature.area = rectOf(object.value(QStringLiteral("area")));
            item.signature.image = QImage::fromData(QByteArray::fromBase64(object.value(QStringLiteral("signature")).toString().toLatin1()));
            if (item.signature.image.isNull() || !item.signature.area.isValid())
                continue;
        } else {
            const int kind = object.value(QStringLiteral("kind")).toInt(-1);
            if (kind < 0 || kind > int(Kind::Text))
                continue;
            item.note.page = page;
            item.note.kind = Kind(kind);
            for (const QJsonValue &box : object.value(QStringLiteral("boxes")).toArray())
                item.note.boxes << rectOf(box);
            for (const QJsonValue &point : object.value(QStringLiteral("points")).toArray())
                item.note.points << QPointF(point.toArray().at(0).toDouble(), point.toArray().at(1).toDouble());
            item.note.colour = QColor(object.value(QStringLiteral("colour")).toString());
            item.note.width = object.value(QStringLiteral("width")).toInt(2);
            item.note.text = object.value(QStringLiteral("text")).toString();
        }
        items << item;
    }
    if (items.size() != m_items.size())
        changeItems(items, m_items);
    trace(QStringLiteral("restored fields=%1 items=%2").arg(m_changedFields.size()).arg(m_items.size()));
    if (isChanged())
        Q_EMIT message(i18n("Your changes from last time are back. Cancel leaves the form without them."));
}

void PaneroPdfFillMode::traceGeometry()
{
    if (!tracing() || !m_active)
        return;
    QStringList parts;
    const QList<QAbstractButton *> segments = m_tools->findChildren<QAbstractButton *>();
    const QStringList names{QStringLiteral("fill"), QStringLiteral("sign"), QStringLiteral("notes")};
    for (int i = 0; i < segments.size() && i < names.size(); ++i)
        parts << QStringLiteral("%1=%2").arg(names.at(i), centre(segments.at(i)));
    for (QToolButton *button : m_bar->findChildren<QToolButton *>()) {
        if (button->defaultAction() == m_save)
            parts << QStringLiteral("save=%1").arg(centre(button));
        else if (button->defaultAction() == m_cancel)
            parts << QStringLiteral("cancel=%1").arg(centre(button));
        else if (button->defaultAction() == m_undo)
            parts << QStringLiteral("undo=%1").arg(centre(button));
    }
    trace(QStringLiteral("bar %1").arg(parts.join(QLatin1Char(' '))));
    const int page = m_view->currentPage();
    const QRect r = m_view->globalPageRect(page);
    trace(QStringLiteral("page %1=%2,%3,%4,%5").arg(page + 1).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()));
    for (const Field &field : qAsConst(m_fields)) {
        if (!field.editor->isVisible())
            continue;
        trace(QStringLiteral("field %1 at=%2 size=%3x%4").arg(field.field.name, centre(field.editor)).arg(field.editor->width()).arg(field.editor->height()));
    }
    if (m_tool == Tool::Sign) {
        parts.clear();
        for (int i = 0; i < m_signatures->count(); ++i) {
            const QRect item = m_signatures->visualItemRect(m_signatures->item(i));
            const QPoint at = m_signatures->viewport()->mapToGlobal(item.center());
            parts << QStringLiteral("%1,%2").arg(at.x()).arg(at.y());
        }
        trace(QStringLiteral("sign draw=%1 photo=%2 remove=%3 signatures=%4")
                  .arg(centre(m_panel->findChild<QPushButton *>(QStringLiteral("pdfFillDraw"))),
                       centre(m_panel->findChild<QPushButton *>(QStringLiteral("pdfFillPhoto"))), centre(m_removeSignature),
                       parts.join(QLatin1Char(' '))));
    }
    if (m_tool == Tool::Notes) {
        parts.clear();
        for (QAbstractButton *tile : m_noteTools->buttons())
            parts << QStringLiteral("%1=%2").arg(m_noteTools->id(tile) - 1).arg(centre(tile));
        for (int i = 0; i < m_swatches.size(); ++i)
            parts << QStringLiteral("colour%1=%2").arg(i).arg(centre(m_swatches.at(i)));
        trace(QStringLiteral("notes %1").arg(parts.join(QLatin1Char(' '))));
    }
}

// ---- fields -------------------------------------------------------------------

void PaneroPdfFillMode::loadFields()
{
    m_fieldCount->setText(i18n("Looking for form fields…"));
    const std::shared_ptr<PaneroPdfDocument> document = m_document;
    const quint64 generation = m_generation;
    auto *watcher = new QFutureWatcher<QList<PaneroPdfDocument::FormField>>(this);
    connect(watcher, &QFutureWatcher<QList<PaneroPdfDocument::FormField>>::finished, this, [this, watcher, generation]() {
        watcher->deleteLater();
        if (generation != m_generation || !m_active)
            return;
        createEditors(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([document]() {
        QList<PaneroPdfDocument::FormField> fields;
        for (int page = 0; page < document->pageCount(); ++page)
            fields += document->formFields(page);
        return fields;
    }));
}

void PaneroPdfFillMode::createEditors(const QList<PaneroPdfDocument::FormField> &fields)
{
    QSet<int> pages;
    for (const PaneroPdfDocument::FormField &field : fields) {
        Field entry;
        entry.field = field;
        entry.editor = createEditor(field, m_fields.size());
        if (!entry.editor)
            continue;
        m_fields << entry;
        pages.insert(field.page);
    }
    const int count = m_fields.size();
    if (count == 0)
        m_fieldCount->setText(i18n("This PDF has no form fields. You can still sign it or add notes."));
    else if (pages.size() == 1)
        m_fieldCount->setText(i18np("1 field to fill.", "%1 fields to fill.", count));
    else
        m_fieldCount->setText(i18n("%1 fields to fill, on %2 pages.", count, pages.size()));
    m_view->setLayer(this); // the drawing stays above the editors
    setTool(m_tool);
    placeEditors();
    trace(QStringLiteral("fields %1").arg(count));
    if (!m_kept.isEmpty())
        restore(m_kept);
    m_kept = QJsonObject();
}

QWidget *PaneroPdfFillMode::createEditor(const PaneroPdfDocument::FormField &field, int index)
{
    QWidget *parent = m_view->viewport();
    const QColor tone = accent();
    // paper colours whatever the theme: the form is on the page
    const QString box = QStringLiteral("background: %1; border: 1px solid %2; border-radius: 2px; color: #111111; "
                                       "selection-background-color: %3; selection-color: white;")
                            .arg(mixed(Qt::white, tone, 0.12).name(), mixed(Qt::white, tone, 0.55).name(), tone.name());
    QWidget *editor = nullptr;
    const auto edited = [this, index]() {
        fieldEdited(index);
    };
    switch (field.kind) {
    case FieldKind::Text:
        if (field.multiline) {
            auto *edit = new QPlainTextEdit(parent);
            edit->setPlainText(field.text);
            edit->setTabChangesFocus(true);
            edit->setFrameShape(QFrame::NoFrame);
            edit->setStyleSheet(QStringLiteral("QPlainTextEdit { %1 }").arg(box));
            connect(edit, &QPlainTextEdit::textChanged, this, edited);
            editor = edit;
        } else {
            auto *edit = new QLineEdit(parent);
            edit->setText(field.text);
            if (field.maxLength > 0)
                edit->setMaxLength(field.maxLength);
            if (field.password)
                edit->setEchoMode(QLineEdit::Password);
            edit->setFrame(false);
            edit->setStyleSheet(QStringLiteral("QLineEdit { %1 padding: 0px 2px; }").arg(box));
            connect(edit, &QLineEdit::textEdited, this, edited);
            editor = edit;
        }
        break;
    case FieldKind::CheckBox:
    case FieldKind::Radio: {
        auto *check = new FieldCheck(field.kind == FieldKind::Radio, parent);
        check->setChecked(field.checked);
        connect(check, &QAbstractButton::toggled, this, edited);
        editor = check;
        break;
    }
    case FieldKind::ComboBox: {
        auto *combo = new QComboBox(parent);
        combo->addItems(field.choices);
        combo->setEditable(field.editable);
        combo->setCurrentIndex(field.chosen.value(0, -1));
        if (field.editable && field.chosen.isEmpty() && !field.text.isEmpty())
            combo->setEditText(field.text);
        // Panero's chevron in the paper's dark ink, flat like the other fields
        const QString chevron = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                       QStringLiteral("panero/icons/panero-line/light/pan-down-symbolic.svg"));
        combo->setStyleSheet(QStringLiteral("QComboBox { %1 padding: 0px 2px; } QComboBox::drop-down { border: 0px; width: 16px; }%2")
                                 .arg(box,
                                      chevron.isEmpty() ? QString()
                                                        : QStringLiteral(" QComboBox::down-arrow { image: url(%1); width: 12px; height: 12px; }").arg(chevron)));
        combo->setFocusPolicy(Qt::StrongFocus);
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, edited);
        if (field.editable)
            connect(combo, &QComboBox::editTextChanged, this, edited);
        editor = combo;
        break;
    }
    case FieldKind::ListBox: {
        auto *list = new QListWidget(parent);
        list->addItems(field.choices);
        list->setSelectionMode(field.multiSelect ? QAbstractItemView::MultiSelection : QAbstractItemView::SingleSelection);
        for (int row : field.chosen) {
            if (row >= 0 && row < list->count())
                list->item(row)->setSelected(true);
        }
        list->setFrameShape(QFrame::NoFrame);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setStyleSheet(QStringLiteral("QListWidget { %1 }").arg(box));
        connect(list, &QListWidget::itemSelectionChanged, this, edited);
        editor = list;
        break;
    }
    }
    if (!editor)
        return nullptr;
    editor->setObjectName(QStringLiteral("pdfField:%1").arg(field.name));
    editor->setAccessibleName(field.label.isEmpty() ? field.name : field.label);
    if (!field.label.isEmpty())
        editor->setToolTip(field.label);
    editor->setEnabled(!field.readOnly);
    editor->setProperty("paneroField", index);
    editor->installEventFilter(this);
    editor->hide();
    return editor;
}

QSizeF PaneroPdfFillMode::pageSize(int page) const
{
    return m_document ? m_document->pageSize(page) : QSizeF(612, 792);
}

void PaneroPdfFillMode::placeEditors()
{
    const QRect visible = m_view->viewport()->rect();
    const qreal ppp = m_view->pixelsPerPoint();
    for (const Field &field : qAsConst(m_fields)) {
        const QRect r = m_view->mapToView(field.field.page, field.field.area).toAlignedRect();
        if (!r.intersects(visible) && !field.editor->hasFocus()) {
            field.editor->hide();
            continue;
        }
        field.editor->setGeometry(r);
        // the field's own size, else one that fits its height
        const qreal height = field.field.area.height() * pageSize(field.field.page).height();
        qreal points = field.field.fontSize;
        if (points <= 0) {
            const bool oneLine = field.field.kind == FieldKind::Text && !field.field.multiline;
            points = oneLine || field.field.kind == FieldKind::ComboBox ? qBound(6.0, height * 0.65, 12.0) : 10.0;
        }
        QFont font = field.editor->font();
        const int pixels = qMax(6, qRound(points * ppp));
        if (font.pixelSize() != pixels) {
            font.setPixelSize(pixels);
            field.editor->setFont(font);
        }
        field.editor->show();
    }
}

PaneroPdfDocument::FieldValue PaneroPdfFillMode::valueOf(const Field &field) const
{
    PaneroPdfDocument::FieldValue value;
    if (auto *edit = qobject_cast<QLineEdit *>(field.editor))
        value.text = edit->text();
    else if (auto *text = qobject_cast<QPlainTextEdit *>(field.editor))
        value.text = text->toPlainText();
    else if (auto *check = qobject_cast<QAbstractButton *>(field.editor))
        value.checked = check->isChecked();
    else if (auto *combo = qobject_cast<QComboBox *>(field.editor)) {
        if (combo->isEditable() && combo->findText(combo->currentText()) < 0)
            value.text = combo->currentText();
        else if (combo->currentIndex() >= 0)
            value.chosen = {combo->currentIndex()};
    } else if (auto *list = qobject_cast<QListWidget *>(field.editor)) {
        for (int row = 0; row < list->count(); ++row) {
            if (list->item(row)->isSelected())
                value.chosen << row;
        }
    }
    return value;
}

bool PaneroPdfFillMode::isOriginal(const Field &field, const PaneroPdfDocument::FieldValue &value) const
{
    const PaneroPdfDocument::FormField &original = field.field;
    switch (original.kind) {
    case FieldKind::Text:
        return value.text == original.text;
    case FieldKind::CheckBox:
    case FieldKind::Radio:
        return value.checked == original.checked;
    case FieldKind::ComboBox:
        if (value.chosen.isEmpty())
            return original.chosen.isEmpty() && value.text == original.text;
        return value.chosen == original.chosen;
    case FieldKind::ListBox:
        return value.chosen == original.chosen;
    }
    return true;
}

void PaneroPdfFillMode::remember(const Field &field, const PaneroPdfDocument::FieldValue &value)
{
    if (isOriginal(field, value))
        m_changedFields.remove(field.field.id);
    else
        m_changedFields.insert(field.field.id, value);
}

void PaneroPdfFillMode::setEditor(const Field &field, const PaneroPdfDocument::FieldValue &value)
{
    m_updating = true;
    if (auto *edit = qobject_cast<QLineEdit *>(field.editor)) {
        edit->setText(value.text);
    } else if (auto *edit = qobject_cast<QPlainTextEdit *>(field.editor)) {
        if (edit->toPlainText() != value.text)
            edit->setPlainText(value.text);
    } else if (auto *check = qobject_cast<QAbstractButton *>(field.editor)) {
        check->setChecked(value.checked);
    } else if (auto *combo = qobject_cast<QComboBox *>(field.editor)) {
        combo->setCurrentIndex(value.chosen.value(0, -1));
        if (value.chosen.isEmpty() && combo->isEditable())
            combo->setEditText(value.text);
    } else if (auto *list = qobject_cast<QListWidget *>(field.editor)) {
        for (int row = 0; row < list->count(); ++row)
            list->item(row)->setSelected(value.chosen.contains(row));
    }
    m_updating = false;
}

void PaneroPdfFillMode::fieldEdited(int index)
{
    if (m_updating || index < 0 || index >= m_fields.size())
        return;
    const Field &field = m_fields.at(index);
    const PaneroPdfDocument::FieldValue value = valueOf(field);
    if (field.field.kind == FieldKind::Radio) {
        if (!value.checked)
            return; // turned off by its group, below
        // the others of the group go off; writing this one turns them off in the file too
        m_updating = true;
        for (const Field &other : qAsConst(m_fields)) {
            if (!field.field.excludes(other.field))
                continue;
            static_cast<QAbstractButton *>(other.editor)->setChecked(false);
            m_changedFields.remove(other.field.id);
        }
        m_updating = false;
    } else {
        // the other places of this field, on any page, show the same
        for (const Field &other : qAsConst(m_fields)) {
            if (!field.field.belongsTo(other.field))
                continue;
            PaneroPdfDocument::FieldValue same = value;
            same.checked = value.checked && other.field.value == field.field.value;
            // (unticked: a box of another value was off already, or is another field)
            if (field.field.kind == FieldKind::CheckBox && !value.checked && other.field.value != field.field.value)
                continue;
            setEditor(other, same);
            if (!other.field.readOnly)
                remember(other, valueOf(other));
        }
    }
    remember(field, value);
    QString shown = value.text;
    if (field.field.kind == FieldKind::CheckBox || field.field.kind == FieldKind::Radio)
        shown = value.checked ? QStringLiteral("on") : QStringLiteral("off");
    else if (value.text.isEmpty() && !value.chosen.isEmpty()) {
        QStringList rows;
        for (int row : value.chosen)
            rows << QString::number(row);
        shown = rows.join(QLatin1Char(','));
    }
    if (field.field.password)
        shown = QStringLiteral("(hidden)");
    trace(QStringLiteral("field %1=%2 changed=%3").arg(field.field.name, shown).arg(m_changedFields.size()));
    updateActions();
}

void PaneroPdfFillMode::ensureVisible(const Field &field)
{
    const QRect r = m_view->mapToView(field.field.page, field.field.area).toAlignedRect();
    if (m_view->viewport()->rect().contains(r))
        return;
    m_view->goToPage(field.field.page, qMax(0.0, field.field.area.top() - 0.1));
}

bool PaneroPdfFillMode::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_textEditor && event->type() == QEvent::FocusOut) {
        // after this event: the editor may be deleted
        QTimer::singleShot(0, this, &PaneroPdfFillMode::commitText);
        return false;
    }
    const QVariant index = watched->property("paneroField");
    if (!index.isValid() || index.toInt() < 0 || index.toInt() >= m_fields.size())
        return QObject::eventFilter(watched, event);
    const Field &field = m_fields.at(index.toInt());
    if (event->type() == QEvent::FocusIn) {
        ensureVisible(field);
    } else if (event->type() == QEvent::Wheel && !field.editor->hasFocus()
               && (qobject_cast<QComboBox *>(field.editor) || qobject_cast<QListWidget *>(field.editor))) {
        // the wheel scrolls the pages, not the choice under the mouse
        QApplication::sendEvent(m_view->viewport(), event);
        return true;
    }
    return QObject::eventFilter(watched, event);
}

// ---- signatures --------------------------------------------------------------

void PaneroPdfFillMode::fillSignatures()
{
    m_signatures->clear();
    const QStringList files = PaneroPdfFill::signatures();
    const qreal ratio = m_signatures->devicePixelRatioF();
    for (const QString &file : files) {
        const QImage image(file);
        if (image.isNull())
            continue;
        // on white, as on paper, whatever the theme
        QImage card(QSize(240, 72) * ratio, QImage::Format_ARGB32_Premultiplied);
        card.setDevicePixelRatio(ratio);
        card.fill(Qt::transparent);
        QPainter painter(&card);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.setPen(QColor(210, 210, 210));
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(QRectF(0.5, 0.5, 239, 71), 5, 5);
        const QSize fitted = image.size().scaled(QSize(224, 60), Qt::KeepAspectRatio);
        painter.drawImage(QRect(QPoint((240 - fitted.width()) / 2, (72 - fitted.height()) / 2), fitted), image);
        painter.end();
        auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(card)), QString(), m_signatures);
        item->setData(Qt::UserRole, file);
        item->setToolTip(i18n("Put this signature on the page"));
        item->setSizeHint(QSize(246, 78));
    }
    m_signatures->setVisible(m_signatures->count() > 0);
    m_noSignatures->setVisible(m_signatures->count() == 0);
    m_removeSignature->setEnabled(false);
}

void PaneroPdfFillMode::drawSignature()
{
    if (!m_active || m_busy)
        return;
    PaneroPopup popup(m_window, PaneroPopup::Question, i18n("Draw your signature"),
                      i18n("Sign with the mouse, a touchpad or a pen. Clear starts again."));
    popup.setBadgeIcon(PaneroToolIcons::icon(QStringLiteral("panero-signature")));
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *pad = new SignaturePad(content);
    pad->setObjectName(QStringLiteral("pdfFillPad"));
    layout->addWidget(pad);
    auto *clear = new QPushButton(i18n("Clear"), content);
    clear->setFlat(true);
    layout->addWidget(clear, 0, Qt::AlignRight);
    popup.addContent(content);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *use = popup.addButton(i18n("Use Signature"), QIcon(), 1, PaneroPopup::Primary);
    use->setEnabled(false);
    pad->changed = [pad, use]() {
        use->setEnabled(!pad->isEmpty());
    };
    connect(clear, &QPushButton::clicked, pad, [pad]() {
        pad->clear();
    });
    if (tracing()) {
        QTimer::singleShot(400, pad, [this, pad, use]() {
            const QRect r(pad->mapToGlobal(QPoint(0, 0)), pad->size());
            trace(QStringLiteral("pad=%1,%2,%3,%4 use=%5").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(centre(use)));
        });
    }
    if (popup.run() != 1 || pad->isEmpty())
        return;
    keepSignature(pad->image());
}

void PaneroPdfFillMode::signatureFromPhoto()
{
    if (!m_active || m_busy || !m_window)
        return;
    PaneroFileChooser::Request request;
    request.title = i18n("Signature From a Photo");
    request.action = i18n("Choose");
    request.nameFilters = PaneroPdfPhotoPage::nameFilters();
    request.settingsGroup = QStringLiteral("PDF");
    QPointer<PaneroPdfFillMode> self(this);
    PaneroFileChooser::choose(m_window, request, [self](const QStringList &paths) {
        if (!self || paths.isEmpty() || !self->m_active)
            return;
        const QString path = paths.first();
        self->trace(QStringLiteral("photo %1").arg(fileName(path)));
        auto *watcher = new QFutureWatcher<QImage>(self);
        connect(watcher, &QFutureWatcher<QImage>::finished, self, [self, watcher, path]() {
            watcher->deleteLater();
            const QImage photo = watcher->result();
            if (!self->m_active)
                return;
            if (photo.isNull()) {
                self->fail(i18n("“%1” is not a photo Panero can read", fileName(path)));
                return;
            }
            self->askPhotoThreshold(photo, fileName(path));
        });
        watcher->setFuture(QtConcurrent::run([path]() {
            QImageReader reader(path);
            reader.setAutoTransform(true); // as the camera held it
            QImage image = reader.read();
            if (image.width() > 3200 || image.height() > 3200)
                image = image.scaled(3200, 3200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            return image;
        }));
    });
}

void PaneroPdfFillMode::askPhotoThreshold(const QImage &photo, const QString &name)
{
    PaneroPopup popup(m_window, PaneroPopup::Question, i18n("Signature from “%1”", name),
                      i18n("The paper becomes transparent. Move the slider until only your signature is left."));
    popup.setBadgeIcon(PaneroToolIcons::icon(QStringLiteral("panero-signature")));
    const QImage small = photo.scaled(880, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *preview = new QLabel(content);
    preview->setObjectName(QStringLiteral("pdfFillPhotoPreview"));
    preview->setFixedSize(460, 200);
    layout->addWidget(preview);
    auto *slider = new QSlider(Qt::Horizontal, content);
    slider->setObjectName(QStringLiteral("pdfFillThreshold"));
    slider->setAccessibleName(i18n("How much of the paper is removed"));
    slider->setRange(0, 100);
    slider->setValue(47);
    layout->addWidget(slider);
    auto *ends = new QHBoxLayout;
    ends->addWidget(hintLabel(i18n("Keep more"), content));
    ends->addStretch();
    ends->addWidget(hintLabel(i18n("Remove more"), content));
    layout->addLayout(ends);
    popup.addContent(content);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *use = popup.addButton(i18n("Use Signature"), QIcon(), 1, PaneroPopup::Primary);
    const auto threshold = [slider]() {
        return qRound(230 - slider->value() * 1.5);
    };
    const auto refresh = [small, preview, use, threshold]() {
        const QImage cut = PaneroPdfFill::fromPhoto(small, threshold());
        preview->setPixmap(onChequers(cut, preview->size()));
        use->setEnabled(!cut.isNull());
    };
    connect(slider, &QSlider::valueChanged, preview, refresh);
    refresh();
    if (tracing()) {
        QTimer::singleShot(400, slider, [this, slider, use]() {
            trace(QStringLiteral("threshold slider=%1 width=%2 use=%3").arg(centre(slider)).arg(slider->width()).arg(centre(use)));
        });
    }
    if (popup.run() != 1)
        return;
    const int level = threshold();
    trace(QStringLiteral("photo threshold %1").arg(level));
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher]() {
        watcher->deleteLater();
        if (m_active)
            keepSignature(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([photo, level]() {
        return PaneroPdfFill::fromPhoto(photo, level);
    }));
}

void PaneroPdfFillMode::keepSignature(const QImage &image)
{
    if (image.isNull()) {
        fail(i18n("There is no signature in it"), i18n("Nothing dark enough was left. Try again with less of the paper removed."));
        return;
    }
    QString error;
    const QString file = PaneroPdfFill::addSignature(image, &error);
    if (file.isEmpty()) {
        fail(i18n("The signature could not be kept"), error);
        return;
    }
    trace(QStringLiteral("signature kept %1x%2").arg(image.width()).arg(image.height()));
    fillSignatures();
    if (m_signatures->count() > 0)
        m_signatures->setCurrentRow(0); // the newest
    placeSignature(file);
    QTimer::singleShot(200, this, &PaneroPdfFillMode::traceGeometry);
}

void PaneroPdfFillMode::placeSignature(const QString &file)
{
    if (!m_active || m_busy || !m_document)
        return;
    const QImage image(file);
    if (image.isNull())
        return;
    commitText();
    // on the page being read, where the middle of the window shows it
    int page = m_view->currentPage();
    QPointF at(0.5, 0.5);
    int middlePage = -1;
    QPointF middle;
    if (m_view->mapFromView(m_view->viewport()->rect().center(), &middlePage, &middle) && middlePage == page)
        at = middle;
    const QSizeF size = pageSize(page);
    const qreal aspect = qreal(image.height()) / image.width() * size.width() / size.height();
    qreal width = 0.3;
    qreal height = width * aspect;
    if (height > 0.2) {
        height = 0.2;
        width = height / aspect;
    }
    QRectF area(at.x() - width / 2, at.y() - height / 2, width, height);
    area.moveLeft(qBound(0.0, area.left(), 1.0 - width));
    area.moveTop(qBound(0.0, area.top(), 1.0 - height));
    Item item;
    item.isSignature = true;
    item.signature.page = page;
    item.signature.area = area;
    item.signature.image = image;
    QList<Item> items = m_items;
    items << item;
    changeItems(items, m_items);
    select(m_items.size() - 1);
    m_view->setFocus();
    const QRect shown = m_view->mapToView(page, area).toAlignedRect();
    const QPoint corner = m_view->viewport()->mapToGlobal(shown.bottomRight());
    const QPoint inside = m_view->viewport()->mapToGlobal(shown.center());
    trace(QStringLiteral("signature placed page=%1 area=%2 centre=%3,%4 corner=%5,%6")
              .arg(page + 1)
              .arg(rectText(area))
              .arg(inside.x())
              .arg(inside.y())
              .arg(corner.x())
              .arg(corner.y()));
}

void PaneroPdfFillMode::removeSignature()
{
    const QList<QListWidgetItem *> selected = m_signatures->selectedItems();
    if (selected.isEmpty())
        return;
    const QString file = selected.first()->data(Qt::UserRole).toString();
    PaneroPopup popup(m_window, PaneroPopup::Danger, i18n("Remove this signature?"),
                      i18n("It is deleted from Panero's data folder. PDFs already signed with it stay as they are."));
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(i18n("Remove"), QIcon(), 1, PaneroPopup::Primary);
    if (popup.run() != 1)
        return;
    if (!PaneroPdfFill::removeSignature(file))
        fail(i18n("The signature could not be removed"));
    trace(QStringLiteral("signature removed"));
    fillSignatures();
}

// ---- items on the pages -------------------------------------------------------

QRectF PaneroPdfFillMode::itemBounds(const Item &item) const
{
    if (item.isSignature)
        return item.signature.area;
    const PaneroPdfDocument::Note &note = item.note;
    const QSizeF size = pageSize(note.page);
    switch (note.kind) {
    case Kind::Highlight: {
        QRectF box;
        for (const QRectF &line : note.boxes)
            box = box.isNull() ? line : box.united(line);
        return box;
    }
    case Kind::Note: {
        const double side = PaneroPdfDocument::Note::iconSide();
        return QRectF(note.points.value(0), QSizeF(side / size.width(), side / size.height()));
    }
    case Kind::Arrow:
    case Kind::Rectangle:
    case Kind::Ellipse:
        return around(note.points);
    case Kind::Text: {
        const QSizeF box = PaneroPdfDocument::Note::textBox(note.text, note.width);
        return QRectF(note.points.value(0), QSizeF(box.width() / size.width(), box.height() / size.height()));
    }
    }
    return QRectF();
}

int PaneroPdfFillMode::itemAt(int page, const QPointF &point) const
{
    const QSizeF size = pageSize(page);
    const QSizeF tolerance(4 / size.width(), 4 / size.height());
    for (int i = m_items.size() - 1; i >= 0; --i) {
        const Item &item = m_items.at(i);
        if (item.page() != page)
            continue;
        if (!item.isSignature && item.note.kind == Kind::Arrow) {
            const QPointF scale(size.width(), size.height());
            const auto inPoints = [scale](const QPointF &p) {
                return QPointF(p.x() * scale.x(), p.y() * scale.y());
            };
            const double reach = PaneroPdfDocument::Note::lineWidthOf(item.note.width) + 4;
            if (distanceToSegment(inPoints(point), inPoints(item.note.points.value(0)), inPoints(item.note.points.value(1))) <= reach)
                return i;
            continue;
        }
        if (!item.isSignature && item.note.kind == Kind::Highlight) {
            for (const QRectF &box : item.note.boxes) {
                if (box.contains(point))
                    return i;
            }
            continue;
        }
        if (itemBounds(item).adjusted(-tolerance.width(), -tolerance.height(), tolerance.width(), tolerance.height()).contains(point))
            return i;
    }
    return -1;
}

QRect PaneroPdfFillMode::handleRect(const Item &item) const
{
    const QRect shown = m_view->mapToView(item.page(), itemBounds(item)).toAlignedRect();
    return QRect(shown.bottomRight() - QPoint(6, 6), QSize(13, 13));
}

QPointF PaneroPdfFillMode::pointOn(int page, const QPoint &position) const
{
    // the mode keeps the view unturned
    const QRect r = m_view->pageRect(page);
    if (r.isEmpty())
        return QPointF();
    return QPointF((position.x() - r.x()) / qreal(r.width()), (position.y() - r.y()) / qreal(r.height()));
}

void PaneroPdfFillMode::paintPage(QPainter &painter, int page, const QRect &pageRect)
{
    Q_UNUSED(pageRect)
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).page() == page)
            paintItem(painter, m_items.at(i), i == m_selected);
    }
    if (m_drag == Drag::Draw && m_draft.page() == page)
        paintItem(painter, m_draft, false);
}

void PaneroPdfFillMode::paintItem(QPainter &painter, const Item &item, bool selected) const
{
    const int page = item.page();
    const QRectF box = m_view->mapToView(page, itemBounds(item));
    const qreal ppp = m_view->pixelsPerPoint();
    painter.save();
    if (item.isSignature) {
        painter.drawImage(box, item.signature.image);
    } else {
        const PaneroPdfDocument::Note &note = item.note;
        const qreal line = PaneroPdfDocument::Note::lineWidthOf(note.width) * ppp;
        painter.setPen(QPen(note.colour, line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        switch (note.kind) {
        case Kind::Highlight:
            // as a marker on paper: the letters stay dark
            painter.setCompositionMode(QPainter::CompositionMode_Multiply);
            for (const QRectF &lineBox : note.boxes)
                painter.fillRect(m_view->mapToView(page, lineBox), note.colour);
            break;
        case Kind::Note: {
            painter.setPen(QPen(note.colour.darker(150), qMax(1.0, ppp)));
            painter.setBrush(note.colour);
            painter.drawRoundedRect(box.adjusted(1, 1, -1, -1), 3 * ppp, 3 * ppp);
            painter.setPen(QPen(note.colour.lightness() > 140 ? QColor(60, 60, 60) : Qt::white, qMax(1.0, ppp * 1.2)));
            for (int i = 1; i <= 3; ++i) {
                const qreal y = box.top() + box.height() * (0.2 + 0.2 * i);
                painter.drawLine(QPointF(box.left() + box.width() * 0.25, y), QPointF(box.right() - box.width() * 0.25, y));
            }
            break;
        }
        case Kind::Arrow: {
            const QPointF tail = m_view->mapToView(page, note.points.value(0));
            const QPointF head = m_view->mapToView(page, note.points.value(1));
            painter.drawLine(tail, head);
            const double angle = std::atan2(head.y() - tail.y(), head.x() - tail.x());
            const qreal length = qMax(8 * ppp, line * 4);
            const double spread = 150.0 * 3.14159265358979323846 / 180.0;
            for (const double turn : {spread, -spread})
                painter.drawLine(head, head + QPointF(std::cos(angle + turn) * length, std::sin(angle + turn) * length));
            break;
        }
        case Kind::Rectangle:
            painter.drawRect(box);
            break;
        case Kind::Ellipse:
            painter.drawEllipse(box);
            break;
        case Kind::Text: {
            QFont font(QStringLiteral("Helvetica"));
            font.setPixelSize(qMax(1, qRound(PaneroPdfDocument::Note::textSizeOf(note.width) * ppp)));
            painter.setFont(font);
            painter.setPen(note.colour);
            const qreal pad = PaneroPdfDocument::Note::TextPadding * ppp;
            painter.drawText(box.adjusted(pad, pad, 0, 0), Qt::AlignLeft | Qt::AlignTop, note.text);
            break;
        }
        }
    }
    painter.restore();
    if (!selected)
        return;
    painter.save();
    const QColor tone = accent();
    painter.setPen(QPen(tone, 1.5, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(box.adjusted(-3, -3, 3, 3));
    if (item.isSignature) {
        painter.setPen(QPen(Qt::white, 1.5));
        painter.setBrush(tone);
        painter.drawRect(handleRect(item));
    }
    painter.restore();
}

void PaneroPdfFillMode::select(int index)
{
    m_selected = index >= 0 && index < m_items.size() ? index : -1;
    if (m_selected >= 0 && !m_items.at(m_selected).isSignature) {
        const PaneroPdfDocument::Note &note = m_items.at(m_selected).note;
        m_updating = true;
        for (PaneroSwatch *swatch : qAsConst(m_swatches))
            swatch->setChecked(swatch->colour() == note.colour);
        m_size->setCurrent(qBound(1, note.width, 3) - 1);
        m_updating = false;
    }
    m_view->viewport()->update();
}

void PaneroPdfFillMode::changeItems(const QList<Item> &items, const QList<Item> &before)
{
    m_undoStack << before;
    m_redoStack.clear();
    m_items = items;
    if (m_selected >= m_items.size())
        m_selected = -1;
    updateActions();
    m_view->viewport()->update();
}

void PaneroPdfFillMode::undo()
{
    if (m_undoStack.isEmpty() || m_busy)
        return;
    commitText();
    m_redoStack << m_items;
    m_items = m_undoStack.takeLast();
    m_selected = -1;
    trace(QStringLiteral("undo items=%1").arg(m_items.size()));
    updateActions();
    m_view->viewport()->update();
}

void PaneroPdfFillMode::redo()
{
    if (m_redoStack.isEmpty() || m_busy)
        return;
    m_undoStack << m_items;
    m_items = m_redoStack.takeLast();
    m_selected = -1;
    trace(QStringLiteral("redo items=%1").arg(m_items.size()));
    updateActions();
    m_view->viewport()->update();
}

void PaneroPdfFillMode::removeSelected()
{
    if (m_selected < 0)
        return;
    QList<Item> items = m_items;
    items.removeAt(m_selected);
    m_selected = -1;
    changeItems(items, m_items);
    trace(QStringLiteral("removed items=%1").arg(m_items.size()));
}

void PaneroPdfFillMode::highlightSelection()
{
    // the selected words, joined into one box per line
    QMap<int, QList<QRectF>> lines;
    for (const auto &word : m_view->selectionBoxes()) {
        QList<QRectF> &page = lines[word.first];
        if (!page.isEmpty()) {
            QRectF &last = page.last();
            const qreal overlap = qMin(last.bottom(), word.second.bottom()) - qMax(last.top(), word.second.top());
            if (overlap > 0.5 * qMin(last.height(), word.second.height())) {
                last = last.united(word.second);
                continue;
            }
        }
        page << word.second;
    }
    m_view->clearSelection();
    if (lines.isEmpty())
        return;
    QList<Item> items = m_items;
    for (auto page = lines.constBegin(); page != lines.constEnd(); ++page) {
        Item item;
        item.note.page = page.key();
        item.note.kind = Kind::Highlight;
        item.note.boxes = page.value();
        item.note.colour = m_highlightColour;
        items << item;
        trace(QStringLiteral("note highlight page=%1 lines=%2 first=%3").arg(page.key() + 1).arg(page.value().size()).arg(rectText(page.value().first())));
    }
    changeItems(items, m_items);
}

bool PaneroPdfFillMode::editNoteText(Item *item, bool adding)
{
    const bool text = item->note.kind == Kind::Text;
    PaneroPopup popup(m_window, PaneroPopup::Question,
                      adding ? i18n("Add a note") : (text ? i18n("Change the text") : i18n("Change the note")),
                      text ? QString() : i18n("Other PDF readers show the note when it is pointed at or opened."));
    popup.setBadgeIcon(PaneroToolIcons::icon(QStringLiteral("panero-note")));
    auto *edit = new QPlainTextEdit;
    edit->setObjectName(QStringLiteral("pdfFillNoteText"));
    edit->setAccessibleName(i18n("The note"));
    edit->setPlainText(item->note.text);
    edit->setTabChangesFocus(true);
    edit->setMinimumSize(380, 110);
    popup.addContent(edit);
    popup.setInitialFocus(edit);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *done = popup.addButton(adding ? i18n("Add Note") : i18n("Save"), QIcon(), 1, PaneroPopup::Primary);
    if (tracing()) {
        QTimer::singleShot(400, edit, [this, edit, done]() {
            trace(QStringLiteral("note text field=%1 done=%2").arg(centre(edit), centre(done)));
        });
    }
    if (popup.run() != 1)
        return false;
    const QString written = edit->toPlainText().trimmed();
    if (written.isEmpty())
        return false;
    item->note.text = written;
    return true;
}

void PaneroPdfFillMode::addNote(int page, const QPointF &at)
{
    const QSizeF size = pageSize(page);
    const double side = PaneroPdfDocument::Note::iconSide();
    Item item;
    item.note.page = page;
    item.note.kind = Kind::Note;
    item.note.points = {QPointF(qBound(0.0, at.x(), 1.0 - side / size.width()), qBound(0.0, at.y(), 1.0 - side / size.height()))};
    item.note.colour = m_colour;
    if (!editNoteText(&item, true))
        return;
    QList<Item> items = m_items;
    items << item;
    changeItems(items, m_items);
    trace(QStringLiteral("note note page=%1 at=%2").arg(page + 1).arg(rectText(itemBounds(item))));
}

void PaneroPdfFillMode::openTextEditor(int page, const QPointF &at, const QPoint &position)
{
    cancelText();
    const qreal ppp = m_view->pixelsPerPoint();
    m_textPage = page;
    m_textAt = at;
    m_textEditor = new QLineEdit(m_view->viewport());
    m_textEditor->setObjectName(QStringLiteral("pdfFillTextEditor"));
    m_textEditor->setAccessibleName(i18n("Text on the page"));
    m_textEditor->setPlaceholderText(i18n("Type, then press Enter"));
    QFont font(QStringLiteral("Helvetica"));
    font.setPixelSize(qMax(6, qRound(PaneroPdfDocument::Note::textSizeOf(m_width) * ppp)));
    m_textEditor->setFont(font);
    m_textEditor->setFrame(false);
    m_textEditor->setStyleSheet(QStringLiteral("QLineEdit { background: rgba(255, 255, 255, 215); border: 1px dashed %1; color: %2; }")
                                    .arg(accent().name(), m_colour.name()));
    const int pad = qRound(PaneroPdfDocument::Note::TextPadding * ppp);
    m_textEditor->setGeometry(QRect(position - QPoint(pad, pad), QSize(qMax(160, int(240 * ppp)), QFontMetrics(font).height() + 2 * pad + 4)));
    m_textEditor->installEventFilter(this);
    connect(m_textEditor, &QLineEdit::returnPressed, this, &PaneroPdfFillMode::commitText);
    m_textEditor->show();
    m_textEditor->setFocus();
    trace(QStringLiteral("text editor page=%1 at=%2,%3").arg(page + 1).arg(at.x(), 0, 'f', 3).arg(at.y(), 0, 'f', 3));
}

void PaneroPdfFillMode::cancelText()
{
    if (!m_textEditor)
        return;
    QLineEdit *editor = m_textEditor;
    m_textEditor = nullptr;
    editor->removeEventFilter(this);
    editor->hide();
    editor->deleteLater();
    m_view->setFocus();
}

void PaneroPdfFillMode::commitText()
{
    if (!m_textEditor)
        return;
    const QString text = m_textEditor->text().trimmed();
    cancelText();
    if (text.isEmpty())
        return;
    Item item;
    item.note.page = m_textPage;
    item.note.kind = Kind::Text;
    item.note.points = {m_textAt};
    item.note.text = text;
    item.note.colour = m_colour;
    item.note.width = m_width;
    QList<Item> items = m_items;
    items << item;
    changeItems(items, m_items);
    trace(QStringLiteral("note text page=%1 text=%2").arg(m_textPage + 1).arg(text));
}

// ---- the mouse and keys on the pages -------------------------------------------

bool PaneroPdfFillMode::mousePress(QMouseEvent *event)
{
    if (!m_active || m_busy || event->button() != Qt::LeftButton)
        return false;
    commitText(); // a click elsewhere ends the text being typed
    int page = -1;
    QPointF at;
    const bool onPage = m_view->mapFromView(event->pos(), &page, &at);
    // the selected signature's corner
    if (m_selected >= 0 && m_items.at(m_selected).isSignature && handleRect(m_items.at(m_selected)).contains(event->pos())) {
        m_drag = Drag::Resize;
        m_dragBefore = m_items;
        m_dragPage = m_items.at(m_selected).page();
        return true;
    }
    const int tool = m_tool == Tool::Notes ? m_noteTool : int(Select);
    if (tool == int(Kind::Highlight))
        return false; // the view selects the text; then it is highlighted
    if (tool != Select) {
        if (!onPage)
            return true;
        select(-1);
        if (tool == int(Kind::Note)) {
            addNote(page, at);
        } else if (tool == int(Kind::Text)) {
            openTextEditor(page, at, event->pos());
        } else {
            m_draft = Item();
            m_draft.note.page = page;
            m_draft.note.kind = Kind(tool);
            m_draft.note.colour = m_colour;
            m_draft.note.width = m_width;
            m_draft.note.points = {at, at};
            m_drag = Drag::Draw;
            m_dragPage = page;
        }
        return true;
    }
    const int hit = onPage ? itemAt(page, at) : -1;
    if (hit < 0) {
        select(-1);
        return false;
    }
    select(hit);
    m_view->setFocus();
    if (event->type() == QEvent::MouseButtonDblClick && !m_items.at(hit).isSignature
        && (m_items.at(hit).note.kind == Kind::Note || m_items.at(hit).note.kind == Kind::Text)) {
        Item item = m_items.at(hit);
        if (editNoteText(&item, false)) {
            QList<Item> items = m_items;
            items[hit] = item;
            changeItems(items, m_items);
        }
        return true;
    }
    m_drag = Drag::Move;
    m_dragPage = page;
    m_dragFrom = at;
    m_dragBefore = m_items;
    return true;
}

bool PaneroPdfFillMode::mouseMove(QMouseEvent *event)
{
    if (!m_active)
        return false;
    if (m_drag == Drag::None) {
        // the cursor says what a click does
        Qt::CursorShape shape = Qt::ArrowCursor;
        int page = -1;
        QPointF at;
        const bool onPage = m_view->mapFromView(event->pos(), &page, &at);
        const int tool = m_tool == Tool::Notes ? m_noteTool : int(Select);
        if (m_selected >= 0 && m_items.at(m_selected).isSignature && handleRect(m_items.at(m_selected)).contains(event->pos()))
            shape = Qt::SizeFDiagCursor;
        else if (tool == int(Kind::Highlight))
            return false;
        else if (tool == int(Kind::Text))
            shape = Qt::IBeamCursor;
        else if (tool == int(Kind::Note))
            shape = Qt::PointingHandCursor;
        else if (tool != Select)
            shape = Qt::CrossCursor;
        else if (onPage && itemAt(page, at) >= 0)
            shape = Qt::SizeAllCursor;
        else
            return false;
        m_view->viewport()->setCursor(shape);
        return true;
    }
    const QPointF at = pointOn(m_dragPage, event->pos());
    switch (m_drag) {
    case Drag::Draw:
        m_draft.note.points[1] = clamped(at);
        break;
    case Drag::Move: {
        if (m_selected < 0)
            break;
        const Item &original = m_dragBefore.at(m_selected);
        const QRectF bounds = itemBounds(original);
        const QPointF offset(qBound(-bounds.left(), at.x() - m_dragFrom.x(), 1.0 - bounds.right()),
                             qBound(-bounds.top(), at.y() - m_dragFrom.y(), 1.0 - bounds.bottom()));
        Item moved = original;
        if (moved.isSignature) {
            moved.signature.area.translate(offset);
        } else {
            for (QPointF &point : moved.note.points)
                point += offset;
            for (QRectF &box : moved.note.boxes)
                box.translate(offset);
        }
        m_items[m_selected] = moved;
        break;
    }
    case Drag::Resize: {
        if (m_selected < 0)
            break;
        // the proportions stay; the top left stays where it is
        Item resized = m_dragBefore.at(m_selected);
        QRectF &area = resized.signature.area;
        const QSizeF size = pageSize(m_dragPage);
        const QImage &image = resized.signature.image;
        const qreal aspect = qreal(image.height()) / qMax(1, image.width()) * size.width() / size.height();
        qreal width = qMax(0.03, at.x() - area.left());
        width = qMin(width, 1.0 - area.left());
        if (area.top() + width * aspect > 1.0)
            width = (1.0 - area.top()) / aspect;
        area.setSize(QSizeF(width, width * aspect));
        m_items[m_selected] = resized;
        break;
    }
    case Drag::None:
        break;
    }
    m_view->viewport()->update();
    return true;
}

bool PaneroPdfFillMode::mouseRelease(QMouseEvent *event)
{
    if (!m_active || m_drag == Drag::None || event->button() != Qt::LeftButton)
        return false;
    const Drag drag = m_drag;
    m_drag = Drag::None;
    if (drag == Drag::Draw) {
        const QSizeF size = pageSize(m_draft.page());
        const QPointF a = m_draft.note.points.value(0);
        const QPointF b = m_draft.note.points.value(1);
        // a click without a drag draws nothing
        if (std::hypot((b.x() - a.x()) * size.width(), (b.y() - a.y()) * size.height()) >= 6) {
            QList<Item> items = m_items;
            items << m_draft;
            changeItems(items, m_items);
            const QStringList kinds{QStringLiteral("highlight"), QStringLiteral("note"), QStringLiteral("arrow"),
                                    QStringLiteral("rectangle"), QStringLiteral("ellipse"), QStringLiteral("text")};
            trace(QStringLiteral("note %1 page=%2 at=%3").arg(kinds.value(int(m_draft.note.kind))).arg(m_draft.page() + 1).arg(rectText(around(m_draft.note.points))));
        }
        m_view->viewport()->update();
        return true;
    }
    if (m_selected >= 0) {
        const QRectF before = itemBounds(m_dragBefore.at(m_selected));
        const QRectF after = itemBounds(m_items.at(m_selected));
        if (before != after) {
            changeItems(m_items, m_dragBefore);
            trace(QStringLiteral("%1 page=%2 area=%3")
                      .arg(drag == Drag::Resize ? QStringLiteral("resized") : QStringLiteral("moved"))
                      .arg(m_items.at(m_selected).page() + 1)
                      .arg(rectText(after)));
        }
    }
    m_view->viewport()->update();
    return true;
}

bool PaneroPdfFillMode::keyPress(QKeyEvent *event)
{
    if (!m_active || m_busy)
        return false;
    if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) && m_selected >= 0) {
        removeSelected();
        return true;
    }
    return false;
}

// ---- saving -----------------------------------------------------------------

void PaneroPdfFillMode::setBusy(bool busy)
{
    m_busy = busy;
    m_panel->setEnabled(!busy);
    m_tools->setEnabled(!busy);
    m_cancel->setEnabled(!busy);
    for (const Field &field : qAsConst(m_fields))
        field.editor->setEnabled(!busy && !field.field.readOnly);
    updateActions();
}

void PaneroPdfFillMode::fail(const QString &text, const QString &detail)
{
    trace(QStringLiteral("error %1 %2").arg(text, detail));
    if (m_host && !m_activityKey.isEmpty())
        m_host->endActivity(m_activityKey, true, fileName(m_path), m_path, detail.isEmpty() ? text : detail);
    m_activityKey.clear();
    m_staged.clear();
    if (!m_stagedCopy.isEmpty())
        QFile::remove(m_stagedCopy);
    m_stagedCopy.clear();
    if (m_busy)
        setBusy(false);
    PaneroPopup popup(m_window, PaneroPopup::Error, text, detail);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.run();
}

void PaneroPdfFillMode::save()
{
    if (!m_active || m_busy)
        return;
    commitText();
    if (!isChanged())
        return;
    setBusy(true); // (it is looked at on a worker)
    PaneroPdfSigned::ask(m_window, m_path, m_document, this, [this](const PaneroPdfSigned::Answer &to) {
        if (!to.save || !m_active) {
            setBusy(false);
            return;
        }
        // written next to the original, so it can take the original's place in one step
        const PaneroSafeWriter::Original original = m_original;
        const QString prefix = to.copy.isEmpty() ? QStringLiteral(".panero-pdf-") : QString();
        PaneroWork::run(this, [original, prefix]() { return PaneroSafeWriter::look(original, prefix); }, [this, to](const PaneroSafeWriter::State &state) {
            setBusy(false);
            if (m_active)
                write(to, state);
        });
    });
}

void PaneroPdfFillMode::write(const PaneroPdfSigned::Answer &to, const PaneroSafeWriter::State &state)
{
    const QString name = fileName(m_path);
    const bool copy = !to.copy.isEmpty();
    if (state.changed) {
        fail(i18n("“%1” was changed by another program", name), i18n("Nothing was saved. Leave Fill & Sign and open the file again to see the changes."));
        return;
    }
    if (!copy && state.readOnly) {
        fail(i18n("“%1” is read-only", name), i18n("Nothing was saved. Allow changes in the file's Properties and save again."));
        return;
    }
    PaneroPdfDocument::Changes changes;
    changes.fields = m_changedFields;
    QList<PaneroPdfFill::Signature> signatures;
    for (const Item &item : qAsConst(m_items)) {
        if (item.isSignature)
            signatures << item.signature;
        else
            changes.notes << item.note;
    }
    const QString qpdf = PaneroProgram::find(QStringLiteral("qpdf"));
    if (!signatures.isEmpty() && qpdf.isEmpty()) {
        fail(i18n("Signing needs the qpdf program"), PaneroProgram::missing(QStringLiteral("qpdf")));
        return;
    }
    if (copy) {
        m_stagedCopy = PaneroNewFiles::stagedName(QFileInfo(to.copy).absolutePath(), QStringLiteral("pdf"), QStringLiteral("pdf"));
    } else {
        m_staged = state.staged;
        if (!m_staged) {
            fail(i18n("“%1” cannot be changed", name), i18n("Panero cannot write in %1.", QFileInfo(m_original.path).absolutePath()));
            return;
        }
    }
    m_to = to;
    m_savingSignatures = !signatures.isEmpty();
    m_activityKey = QStringLiteral("pdf-fill:") + m_path;
    if (m_host)
        m_host->showActivity(m_activityKey, i18n("Saving %1", name), -1, std::function<void()>());
    setBusy(true);
    trace(QStringLiteral("save fields=%1 notes=%2 signatures=%3").arg(changes.fields.size()).arg(changes.notes.size()).arg(signatures.size()));
    const QString source = m_original.path;
    const QString target = copy ? m_stagedCopy : m_staged->fileName();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher]() {
        const QString problem = watcher->result();
        watcher->deleteLater();
        written(problem);
    });
    watcher->setFuture(QtConcurrent::run([source, changes, signatures, target, qpdf]() {
        return PaneroPdfFill::write(source, changes, signatures, target, qpdf);
    }));
}

void PaneroPdfFillMode::written(const QString &problem)
{
    if (!problem.isEmpty()) {
        fail(i18n("The changes could not be written"), i18n("“%1” is as it was.", fileName(m_path)) + QStringLiteral("\n") + problem);
        return;
    }
    trace(QStringLiteral("verified"));
    if (!m_to.copy.isEmpty()) {
        placeCopy();
        return;
    }
    // A copy of the original goes to the Trash first; the original's path never disappears.
    QPointer<PaneroPdfFillMode> self(this);
    const QString original = m_original.path;
    PaneroTrashCopy::keep({original}, [self, original](const QString &error) {
        if (!self)
            return;
        if (!error.isEmpty()) {
            self->fail(PANERO_TEXT(i18n("The original could not be copied to the Trash"), i18n("The original could not be copied to the Recycle Bin")), i18n("So it was not replaced.") + QStringLiteral("\n") + error);
            return;
        }
        // Undo takes it from there.
        PaneroTrashCopy::find({original}, [self, original](const QHash<QString, QUrl> &items) {
            if (self)
                self->trashed(items.value(original));
        });
    });
}

void PaneroPdfFillMode::placeCopy()
{
    const QVector<PaneroNewFiles::File> files{PaneroNewFiles::File{m_stagedCopy, m_to.copy}};
    m_stagedCopy.clear(); // (its own from here on)
    PaneroNewFiles::place(files, m_to.keepExisting, m_to.replaced, this, [this](const PaneroNewFiles::Placed &placed) {
        const QString path = placed.paths().value(0);
        if (!placed.error.isEmpty() || path.isEmpty()) {
            fail(i18n("The copy was not saved"), placed.error);
            return;
        }
        trace(QStringLiteral("saved a copy %1").arg(path));
        PaneroPdfSigned::known(path);
        if (m_host) {
            m_host->endActivity(m_activityKey, false, fileName(path), path, QString());
            m_host->recordUndo(i18n("Und&o: Create %1", fileName(path)), PaneroSavePopup::undoOf(placed));
        }
        m_activityKey.clear();
        m_busy = false;
        Q_EMIT savedCopy(path, m_view->currentPage(), i18n("Saved as “%1”. “%2” is as it was, with its signature.", fileName(path), fileName(m_path)));
    });
}

void PaneroPdfFillMode::trashed(const QUrl &copy)
{
    trace(QStringLiteral("original in the trash %1").arg(copy.toString()));
    QSharedPointer<QTemporaryFile> staged = m_staged;
    const PaneroSafeWriter::Original original = m_original;
    auto *watcher = new QFutureWatcher<PaneroSafeWriter::Commit>(this);
    connect(watcher, &QFutureWatcher<PaneroSafeWriter::Commit>::finished, this, [this, watcher, copy]() {
        const PaneroSafeWriter::Commit result = watcher->result();
        watcher->deleteLater();
        if (result.outcome == PaneroSafeWriter::Outcome::Done && copy.isValid() && m_host) {
            const QString path = m_path;
            m_host->recordUndo(i18nc("@action undo", "Und&o: Fill & Sign of %1", fileName(path)), [copy, path]() {
                PaneroPdfPagesMode::restore(copy, path, QApplication::activeWindow());
            });
        }
        committed(result);
    });
    // fsync can take a moment on a slow drive: on a worker
    watcher->setFuture(QtConcurrent::run([staged, original]() {
        return PaneroSafeWriter::commit(*staged, original);
    }));
}

void PaneroPdfFillMode::committed(const PaneroSafeWriter::Commit &commit)
{
    m_staged.clear();
    switch (commit.outcome) {
    case PaneroSafeWriter::Outcome::Done:
        break;
    case PaneroSafeWriter::Outcome::Changed:
        fail(i18n("“%1” was changed by another program", fileName(m_path)), PANERO_TEXT(i18n("Nothing was saved; a copy of the original is in the Trash."), i18n("Nothing was saved; a copy of the original is in the Recycle Bin.")));
        return;
    case PaneroSafeWriter::Outcome::ReadOnly:
    case PaneroSafeWriter::Outcome::Exists:
    case PaneroSafeWriter::Outcome::NotWritten:
    case PaneroSafeWriter::Outcome::NotReplaced:
        fail(i18n("The changes could not be saved"), PANERO_TEXT(i18n("“%1” is as it was; a copy of it is in the Trash.", fileName(m_path)), i18n("“%1” is as it was; a copy of it is in the Recycle Bin.", fileName(m_path))) + QStringLiteral("\n") + commit.detail);
        return;
    }
    trace(QStringLiteral("saved"));
    if (m_host)
        m_host->endActivity(m_activityKey, true, fileName(m_path), m_path, QString());
    m_activityKey.clear();
    m_busy = false;
    const QString message = m_savingSignatures
        ? PANERO_TEXT(i18n("Saved. The signature is a picture on the page, not a digital signature. The original is in the Trash; Undo (Ctrl+Z) brings it back."), i18n("Saved. The signature is a picture on the page, not a digital signature. The original is in the Recycle Bin; Undo (Ctrl+Z) brings it back."))
        : PANERO_TEXT(i18n("Saved. The original is in the Trash; Undo (Ctrl+Z) brings it back."), i18n("Saved. The original is in the Recycle Bin; Undo (Ctrl+Z) brings it back."));
    Q_EMIT saved(m_path, m_view->currentPage(), message);
}
