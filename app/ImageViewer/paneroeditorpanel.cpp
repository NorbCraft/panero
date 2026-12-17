/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditorpanel.h"
#include "paneroeditwidgets.h"
#include "paneromarkuplayer.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QMouseEvent>
#include <QtConcurrentRun>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <functional>

/// The photo's brightness distribution with three handles under it (owner,
/// D-041 H1): the black point, the midtones and the white point. They move
/// the Blacks, Exposure and Whites sliders, so handles and sliders agree.
class PaneroHistogram : public QWidget
{
public:
    std::function<void(const PaneroTone &, bool)> edited;

    explicit PaneroHistogram(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumHeight(122);
        setMouseTracking(true);
        setAccessibleName(i18n("Histogram"));
        setToolTip(i18n("How many pixels of the edited photo have each brightness, from black on the left to white on the right. "
                        "Drag the handles below it: black point (Blacks), midtones (Exposure) and white point (Whites); "
                        "double-click a handle to reset it."));
    }
    void setImage(const QImage &image)
    {
        // One brightness curve (owner, D-043: no red, green and blue for now).
        m_bins.fill(0, 256);
        if (!image.isNull()) {
            const auto pixels = image.scaled(QSize(320, 320), Qt::KeepAspectRatio).convertToFormat(QImage::Format_RGB32);
            for (int y = 0; y < pixels.height(); ++y) {
                const auto *row = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
                for (int x = 0; x < pixels.width(); ++x)
                    ++m_bins[qGray(row[x])];
            }
        }
        update();
    }
    void setTone(const PaneroTone &tone)
    {
        m_tone = tone;
        update();
    }

protected:
    enum Handle { None = -1, Black, Middle, White };

    QRectF graph() const
    {
        return QRectF(rect()).adjusted(0.5, 0.5, -0.5, -18.5);
    }
    QRectF track() const
    {
        const QRectF g = graph();
        return QRectF(g.left() + 6, g.bottom() + 3, g.width() - 12, 14);
    }
    /// Where each handle sits, 0…1 along the track.
    double position(int handle) const
    {
        switch (handle) {
        case Black:
            return qBound(0.0, -m_tone.blacks / 100.0, 1.0) * 0.25;
        case Middle:
            return qBound(0.25, 0.5 - m_tone.exposure / 200.0 * 0.25, 0.75);
        default:
            return 1 - qBound(0.0, m_tone.whites / 100.0, 1.0) * 0.25;
        }
    }
    PaneroTone toneAt(int handle, double fraction) const
    {
        PaneroTone tone = m_tone;
        if (handle == Black)
            tone.blacks = -qRound(qBound(0.0, fraction, 0.25) / 0.25 * 100);
        else if (handle == Middle)
            tone.exposure = qRound((0.5 - qBound(0.25, fraction, 0.75)) / 0.25 * 200);
        else
            tone.whites = qRound(qBound(0.0, 1 - fraction, 0.25) / 0.25 * 100);
        return tone;
    }
    int handleAt(const QPointF &point) const
    {
        const QRectF t = track();
        if (point.y() < t.top() - 6)
            return None;
        int best = None;
        double distance = 10;
        for (int handle : {Black, Middle, White}) {
            const double d = qAbs(point.x() - (t.left() + position(handle) * t.width()));
            if (d < distance) {
                distance = d;
                best = handle;
            }
        }
        return best;
    }
    double fractionAt(const QPointF &point) const
    {
        const QRectF t = track();
        return (point.x() - t.left()) / qMax(1.0, t.width());
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        m_drag = handleAt(event->localPos());
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_drag == None) {
            if (handleAt(event->localPos()) != None)
                setCursor(Qt::SizeHorCursor);
            else
                unsetCursor();
            return;
        }
        m_tone = toneAt(m_drag, fractionAt(event->localPos()));
        update();
        if (edited)
            edited(m_tone, false);
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (m_drag != None && edited)
            edited(m_tone, true);
        m_drag = None;
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        const int handle = handleAt(event->localPos());
        if (handle == None)
            return;
        if (handle == Black)
            m_tone.blacks = 0;
        else if (handle == Middle)
            m_tone.exposure = 0;
        else
            m_tone.whites = 0;
        m_drag = None;
        update();
        if (edited)
            edited(m_tone, true);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF frameRect = graph();
        QColor frame = palette().color(QPalette::WindowText);
        frame.setAlpha(40);
        QColor back = palette().color(QPalette::WindowText);
        back.setAlpha(12);
        painter.setPen(QPen(frame, 1));
        painter.setBrush(back);
        painter.drawRoundedRect(frameRect, 6, 6);
        const QRectF inner = frameRect.adjusted(3, 6, -3, -3);
        // The tallest bar between pure black and pure white sets the scale,
        // so a clipping spike does not flatten the rest; spikes are cut off.
        int peak = 1;
        for (int i = 1; i < m_bins.size() - 1; ++i)
            peak = qMax(peak, m_bins.at(i));
        if (!m_bins.isEmpty()) {
            QPainterPath area;
            area.moveTo(inner.bottomLeft());
            for (int i = 0; i < m_bins.size(); ++i) {
                // A light smoothing over three levels.
                const double value = (m_bins.value(i - 1, m_bins.at(i)) + 2.0 * m_bins.at(i) + m_bins.value(i + 1, m_bins.at(i))) / 4;
                const double x = inner.left() + inner.width() * i / (m_bins.size() - 1);
                area.lineTo(x, inner.bottom() - inner.height() * qMin(1.0, value / peak));
            }
            area.lineTo(inner.bottomRight());
            area.closeSubpath();
            QColor fill = palette().color(QPalette::WindowText);
            fill.setAlpha(110);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawPath(area);
        }
        // The handles: triangles pointing up at the histogram.
        const QRectF t = track();
        QColor line = palette().color(QPalette::WindowText);
        line.setAlpha(60);
        painter.setPen(QPen(line, 1));
        painter.drawLine(QPointF(t.left(), t.top() + 1), QPointF(t.right(), t.top() + 1));
        const QColor fills[3] = {QColor(24, 24, 26), QColor(128, 128, 128), QColor(250, 250, 248)};
        QColor outline = palette().color(QPalette::WindowText);
        outline.setAlpha(170);
        for (int handle : {Black, Middle, White}) {
            const double x = t.left() + position(handle) * t.width();
            QPolygonF triangle;
            triangle << QPointF(x, t.top() + 1) << QPointF(x - 6, t.bottom()) << QPointF(x + 6, t.bottom());
            painter.setPen(QPen(outline, 1));
            painter.setBrush(fills[handle]);
            painter.drawPolygon(triangle);
        }
    }

private:
    QVector<int> m_bins;
    PaneroTone m_tone;
    int m_drag = None;
};

namespace
{
QScrollArea *scrollable(QWidget *page)
{
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(page);
    paneroThinScrollBars(area);
    // Scrolling the panel keeps the wheel off the sliders for a moment (5.4).
    QObject::connect(area->verticalScrollBar(), &QScrollBar::valueChanged, area, []() { PaneroSlider::noteScrolling(); });
    return area;
}

QVBoxLayout *pageLayout(QWidget *page)
{
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 4, 14, 14);
    layout->setSpacing(6);
    return layout;
}

enum Unit { Pixels, Percent, Centimetres, Millimetres, Inches };

/// Pixels per unit at @p resolution (pixels per inch); per cent is handled apart.
double pixelsPerUnit(int unit, int resolution)
{
    switch (unit) {
    case Centimetres:
        return resolution / 2.54;
    case Millimetres:
        return resolution / 25.4;
    case Inches:
        return resolution;
    default:
        return 1;
    }
}
}

PaneroEditorPanel::PaneroEditorPanel(PaneroEditSession *session, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
{
    setMinimumWidth(290);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(6);
    m_pages = new QStackedWidget(this);
    m_pages->addWidget(scrollable(createAdjustPage()));
    m_pages->addWidget(scrollable(createCropPage()));
    m_pages->addWidget(scrollable(createResizePage()));
    m_pages->addWidget(scrollable(createMarkupPage()));
    layout->addWidget(m_pages, 1);
    // Fields and lists take the wheel only after a click, like the sliders;
    // otherwise it scrolls the panel (owner, 0.3.0~dev.4).
    const auto fields = findChildren<QAbstractSpinBox *>();
    for (auto *field : fields)
        field->installEventFilter(this);
    const auto lists = findChildren<QComboBox *>();
    for (auto *list : lists) {
        list->setFocusPolicy(Qt::StrongFocus);
        list->installEventFilter(this);
    }
}

bool PaneroEditorPanel::eventFilter(QObject *watched, QEvent *event)
{
    auto *widget = qobject_cast<QWidget *>(watched);
    if (event->type() == QEvent::Wheel && widget && !widget->hasFocus()) {
        for (QWidget *up = widget->parentWidget(); up; up = up->parentWidget()) {
            if (auto *area = qobject_cast<QScrollArea *>(up)) {
                QCoreApplication::sendEvent(area->verticalScrollBar(), event);
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

QWidget *PaneroEditorPanel::createAdjustPage()
{
    auto *page = new QWidget;
    auto *layout = pageLayout(page);
    // The histogram folds away; the choice is remembered (owner, V4 test).
    auto *histogramToggle = new QToolButton(page);
    histogramToggle->setText(i18n("Histogram"));
    histogramToggle->setAutoRaise(true);
    histogramToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    histogramToggle->setToolTip(i18n("Show or hide the histogram"));
    auto *reset = new QPushButton(i18n("Reset"), page);
    paneroFlatTextButton(reset);
    reset->setToolTip(i18n("Set light and color back to the original"));
    auto *topRow = new QHBoxLayout;
    topRow->addWidget(histogramToggle);
    topRow->addStretch();
    topRow->addWidget(reset);
    layout->addLayout(topRow);
    m_histogram = new PaneroHistogram(page);
    layout->addWidget(m_histogram);
    m_histogram->edited = [this](const PaneroTone &tone, bool committed) {
        auto recipe = m_session->recipe();
        recipe.tone = tone;
        change(recipe, committed);
    };
    auto showHistogram = [this, histogramToggle](bool shown) {
        histogramToggle->setArrowType(shown ? Qt::DownArrow : Qt::RightArrow);
        m_histogram->setVisible(shown);
    };
    const bool histogramShown = KConfigGroup(KSharedConfig::openConfig(), "Image Viewer").readEntry("Edit Histogram", true);
    showHistogram(histogramShown);
    connect(histogramToggle, &QToolButton::clicked, this, [this, showHistogram]() {
        const bool shown = !m_histogram->isVisibleTo(m_histogram->parentWidget());
        showHistogram(shown);
        KConfigGroup config(KSharedConfig::openConfig(), "Image Viewer");
        config.writeEntry("Edit Histogram", shown);
        config.sync();
    });
    connect(reset, &QPushButton::clicked, this, [this]() {
        auto recipe = m_session->recipe();
        recipe.tone = PaneroTone();
        change(recipe);
    });

    layout->addLayout(autoRow(i18n("Light"), i18n("Auto Light"),
                              i18n("Set Exposure, Highlights, Shadows, Whites and Blacks for this photo. "
                                   "The sliders show what changed; Undo takes it back."), false, page));
    auto *exposure = addToneSlider(layout, i18n("Exposure"), &PaneroTone::exposure, -400, 400);
    exposure->setSteps(5, 50);
    exposure->setFormat(2);
    exposure->setToolTip(i18n("Brightness in stops: +1.00 doubles the light."));
    exposure->setGradient({QColor(28, 28, 30), QColor(128, 128, 128), QColor(242, 242, 238)});
    addToneSlider(layout, i18n("Contrast"), &PaneroTone::contrast);
    addToneSlider(layout, i18n("Highlights"), &PaneroTone::highlights)->setToolTip(i18n("The bright parts; lower brings back detail in skies."));
    addToneSlider(layout, i18n("Shadows"), &PaneroTone::shadows)->setToolTip(i18n("The dark parts; higher shows detail in the shade."));
    addToneSlider(layout, i18n("Whites"), &PaneroTone::whites)->setToolTip(i18n("The white point: higher brightens the brightest parts."));
    addToneSlider(layout, i18n("Blacks"), &PaneroTone::blacks)->setToolTip(i18n("The black point: lower makes the darkest parts deeper."));

    // White balance is expanded by default; Warmth is now Temperature (D-036).
    layout->addLayout(autoRow(i18n("Color"), i18n("Auto Color"),
                              i18n("Set Temperature and Tint so the photo's gray parts look neutral, with a little Vibrance "
                                   "for muted photos. Undo takes it back."), true, page));
    addToneSlider(layout, i18n("Temperature"), &PaneroTone::temperature)
        ->setGradient({QColor(58, 120, 230), QColor(200, 200, 200), QColor(240, 170, 40)});
    addToneSlider(layout, i18n("Tint"), &PaneroTone::tint)->setGradient({QColor(60, 175, 80), QColor(200, 200, 200), QColor(200, 70, 200)});
    addToneSlider(layout, i18n("Vibrance"), &PaneroTone::vibrance)->setToolTip(i18n("Strengthens muted colors more than strong ones."));
    addToneSlider(layout, i18n("Saturation"), &PaneroTone::saturation)
        ->setGradient({QColor(140, 140, 140), QColor(170, 150, 140), QColor(232, 88, 52)});

    layout->addWidget(paneroSectionTitle(i18n("Detail"), page));
    m_sharpen = new PaneroSlider(i18n("Sharpen"), 0, 100, page);
    m_sharpen->setToolTip(i18n("Crisper edges and fine detail in the saved photo. Judge it at 100% zoom."));
    layout->addWidget(m_sharpen);
    connect(m_sharpen, &PaneroSlider::valueChanged, this, [this](int value, bool committed) {
        if (m_updating)
            return;
        auto recipe = m_session->recipe();
        recipe.sharpen = value;
        change(recipe, committed);
    });
    // Noise reduction (owner, 0.3.0~dev.4), as in Lightroom's Detail panel.
    m_noise = new PaneroSlider(i18n("Noise Reduction"), 0, 100, page);
    m_noise->setToolTip(i18n("Smooths grain in even areas such as skies and skin, keeping edges. Judge it at 100% zoom."));
    layout->addWidget(m_noise);
    m_colourNoise = new PaneroSlider(i18n("Color Noise"), 0, 100, page);
    m_colourNoise->setToolTip(i18n("Removes colored speckles, common in photos taken in low light."));
    layout->addWidget(m_colourNoise);
    for (auto *slider : {m_noise, m_colourNoise}) {
        connect(slider, &PaneroSlider::valueChanged, this, [this, slider](int value, bool committed) {
            if (m_updating)
                return;
            auto recipe = m_session->recipe();
            (slider == m_noise ? recipe.noise : recipe.colourNoise) = value;
            change(recipe, committed);
        });
    }
    connect(&m_autoWatcher, &QFutureWatcher<PaneroTone>::finished, this, [this]() {
        for (auto *button : qAsConst(m_autoButtons))
            button->setEnabled(true);
        auto recipe = m_session->recipe();
        recipe.tone = m_autoWatcher.result();
        change(recipe);
    });
    layout->addStretch();
    return page;
}

QHBoxLayout *PaneroEditorPanel::autoRow(const QString &title, const QString &name, const QString &tip, bool colour, QWidget *page)
{
    auto *row = new QHBoxLayout;
    row->addWidget(paneroSectionTitle(title, page));
    row->addStretch();
    auto *button = new QToolButton(page);
    button->setText(name);
    button->setIcon(QIcon::fromTheme(QStringLiteral("tools-wizard"), QIcon::fromTheme(QStringLiteral("games-config-tiles"))));
    button->setIconSize(QSize(16, 16));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setAutoRaise(true);
    button->setToolTip(tip);
    row->addWidget(button);
    m_autoButtons.append(button);
    connect(button, &QToolButton::clicked, this, [this, colour]() { runAuto(colour); });
    return row;
}

void PaneroEditorPanel::setAutoSource(const QImage &image)
{
    m_autoSource = image;
}

void PaneroEditorPanel::runAuto(bool colour)
{
    if (m_autoWatcher.isRunning() || m_autoSource.isNull())
        return;
    for (auto *button : qAsConst(m_autoButtons))
        button->setEnabled(false);
    // The cropped, turned photo without tone; measured off the GUI thread.
    auto recipe = m_session->recipe();
    const QImage source = m_autoSource;
    const PaneroTone tone = recipe.tone;
    recipe.tone = PaneroTone();
    recipe.resizeWidth = 0;
    recipe.sharpen = 0;
    recipe.noise = recipe.colourNoise = 0;
    // The auto source is a smaller copy of the photo, so the crop is fitted to it.
    recipe.crop = PaneroImageOps::fitInside(PaneroImageOps::orientedSize(source.size(), recipe), recipe.straighten, recipe.crop);
    m_autoWatcher.setFuture(QtConcurrent::run([source, recipe, tone, colour]() {
        const QImage cropped = PaneroImageOps::geometry(source, recipe, false, QSize(256, 256));
        return colour ? PaneroImageOps::autoColour(cropped, tone) : PaneroImageOps::autoLight(cropped, tone);
    }));
}

PaneroSlider *PaneroEditorPanel::addToneSlider(QVBoxLayout *layout, const QString &name, int PaneroTone::*field, int minimum, int maximum)
{
    auto *slider = new PaneroSlider(name, minimum, maximum, layout->parentWidget());
    layout->addWidget(slider);
    m_toneSliders.append(qMakePair(slider, field));
    connect(slider, &PaneroSlider::valueChanged, this, [this, field](int value, bool committed) {
        if (m_updating)
            return;
        auto recipe = m_session->recipe();
        recipe.tone.*field = value;
        change(recipe, committed);
    });
    return slider;
}

QWidget *PaneroEditorPanel::createCropPage()
{
    auto *page = new QWidget;
    auto *layout = pageLayout(page);
    layout->addWidget(paneroSectionTitle(i18n("Aspect ratio"), page));
    auto *chips = new QGridLayout;
    chips->setSpacing(6);
    const QStringList names{i18n("Free"), i18n("Original"), QStringLiteral("1:1"), QStringLiteral("4:3"), QStringLiteral("3:2"),
                            QStringLiteral("16:9"), QStringLiteral("5:4"), i18n("Custom")};
    // −2 is Custom: the ratio typed below the chips (owner, 0.3.0~dev.3).
    m_ratios = {0, -1, 1, 4.0 / 3, 3.0 / 2, 16.0 / 9, 5.0 / 4, -2};
    for (int i = 0; i < names.size(); ++i) {
        auto *chip = new PaneroChip(names.at(i), page);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        chips->addWidget(chip, i / 4, i % 4);
        m_ratioChips.append(chip);
        connect(chip, &QToolButton::clicked, this, [this, i]() { chooseRatio(i); });
    }
    layout->addLayout(chips);
    m_customRow = new QWidget(page);
    auto *custom = new QHBoxLayout(m_customRow);
    custom->setContentsMargins(0, 0, 0, 0);
    m_customWidth = new QSpinBox(m_customRow);
    m_customHeight = new QSpinBox(m_customRow);
    for (auto *spin : {m_customWidth, m_customHeight}) {
        paneroStyleField(spin);
        spin->setAlignment(Qt::AlignCenter);
        spin->setRange(1, 1000);
        spin->setKeyboardTracking(false);
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this]() {
            if (!m_updating && m_ratioChip == m_ratios.indexOf(-2))
                chooseRatio(m_ratioChip);
        });
    }
    m_customWidth->setValue(5);
    m_customHeight->setValue(7);
    m_customWidth->setAccessibleName(i18n("Custom ratio width"));
    m_customHeight->setAccessibleName(i18n("Custom ratio height"));
    custom->addWidget(new QLabel(i18n("Ratio:"), m_customRow));
    custom->addWidget(m_customWidth, 1);
    custom->addWidget(new QLabel(QStringLiteral(":"), m_customRow));
    custom->addWidget(m_customHeight, 1);
    m_customRow->hide();
    layout->addWidget(m_customRow);
    // Landscape or portrait for the chosen ratio.
    m_orientation = new PaneroSegmented(page);
    m_orientation->addOption(i18n("Landscape"));
    m_orientation->addOption(i18n("Portrait"));
    layout->addWidget(m_orientation);
    connect(m_orientation, &PaneroSegmented::currentChanged, this, [this](int index) {
        m_portrait = index == 1;
        chooseRatio(m_ratioChip);
    });

    // Straighten, rotate, flip and the grid: shared with the print crop (D-053).
    auto *tools = new PaneroCropTools(page);
    layout->addWidget(tools);
    m_straighten = tools->angle();
    m_grid = tools->gridBox();
    connect(tools, &PaneroCropTools::angleChanged, this, [this](int value, bool committed) {
        if (m_updating)
            return;
        // The photo turns under the frame; the frame shrinks only as much as
        // needed to stay on the photo and keeps its centre and proportions.
        auto recipe = m_session->recipe();
        if (m_straightenBase.isEmpty())
            m_straightenBase = recipe.crop;
        recipe.straighten = value;
        recipe.crop = PaneroImageOps::fitInside(orientedSize(), value, m_straightenBase);
        m_straightening = !committed;
        m_changingAngle = true;
        change(recipe, committed);
        m_changingAngle = false;
    });
    connect(tools, &PaneroCropTools::rotateRequested, this, &PaneroEditorPanel::rotate);
    connect(tools, &PaneroCropTools::flipRequested, this, &PaneroEditorPanel::flip);
    connect(tools, &PaneroCropTools::gridToggled, this, &PaneroEditorPanel::changed);
    m_cropInfo = new QLabel(page);
    m_cropInfo->setWordWrap(true);
    layout->addWidget(m_cropInfo);
    auto *hint = new QLabel(i18n("Drag the frame or its handles. Enter or a double-click in the frame applies the crop; Esc undoes "
                                 "the changes made here."), page);
    hint->setWordWrap(true);
    QPalette quiet = hint->palette();
    quiet.setColor(QPalette::WindowText, hint->palette().color(QPalette::PlaceholderText));
    hint->setPalette(quiet);
    layout->addWidget(hint);
    auto *reset = new QPushButton(i18n("Reset"), page);
    paneroFlatTextButton(reset);
    reset->setToolTip(i18n("Undo the crop, the angle, the turns and the flips"));
    auto *apply = new QPushButton(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")), i18n("Apply Crop"), page);
    apply->setToolTip(i18n("Crop the photo and go back to Adjust (Enter)"));
    apply->setDefault(true);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(reset);
    buttons->addStretch();
    buttons->addWidget(apply);
    layout->addLayout(buttons);
    connect(apply, &QPushButton::clicked, this, &PaneroEditorPanel::applyCrop);
    connect(reset, &QPushButton::clicked, this, [this]() {
        auto recipe = PaneroEditRecipe();
        recipe.tone = m_session->recipe().tone;
        recipe.resizeWidth = m_session->recipe().resizeWidth;
        recipe.dpi = m_session->recipe().dpi;
        recipe.sharpen = m_session->recipe().sharpen;
        recipe.noise = m_session->recipe().noise;
        recipe.colourNoise = m_session->recipe().colourNoise;
        m_ratioChip = 0;
        m_portrait = m_source.height() > m_source.width();
        change(recipe);
    });
    layout->addStretch();
    return page;
}

QWidget *PaneroEditorPanel::createResizePage()
{
    auto *page = new QWidget;
    auto *layout = pageLayout(page);
    layout->addWidget(paneroSectionTitle(i18n("Size of the saved photo"), page));
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_unit = new QComboBox(page);
    m_unit->addItems({i18n("Pixels"), i18n("Percent"), i18n("Centimetres"), i18n("Millimetres"), i18n("Inches")});
    m_width = new QDoubleSpinBox(page);
    m_height = new QDoubleSpinBox(page);
    // In percent both sides scale alike, so there is one field (owner, V4 test).
    m_scale = new QDoubleSpinBox(page);
    m_scale->setDecimals(1);
    m_scale->setSingleStep(5);
    m_scale->setSuffix(QStringLiteral(" %"));
    m_scale->setToolTip(i18n("The saved photo's size in percent of the crop; the proportions stay."));
    for (auto *spin : {m_width, m_height, m_scale}) {
        paneroStyleField(spin);
        spin->setRange(0.01, 99999);
        spin->setKeyboardTracking(false);
        spin->setAccelerated(true);
    }
    m_resolution = new QSpinBox(page);
    m_resolution->setRange(1, 2400);
    m_resolution->setValue(300);
    m_resolution->setSuffix(i18nc("@item:valuesuffix pixels per inch", " ppi"));
    m_resolution->setKeyboardTracking(false);
    paneroStyleField(m_resolution);
    m_resolution->setToolTip(i18n("Pixels per inch: how large the photo prints. It is saved in the file."));
    form->addRow(i18n("Unit:"), m_unit);
    auto *widthLabel = new QLabel(i18n("Width:"), page);
    auto *heightLabel = new QLabel(i18n("Height:"), page);
    auto *scaleLabel = new QLabel(i18n("Scale:"), page);
    form->addRow(widthLabel, m_width);
    form->addRow(heightLabel, m_height);
    form->addRow(scaleLabel, m_scale);
    m_sizeRows = {widthLabel, m_width, heightLabel, m_height};
    m_scaleRow = {scaleLabel, m_scale};
    auto *resolutionLabel = new QLabel(i18n("Resolution:"), page);
    form->addRow(resolutionLabel, m_resolution);
    m_resolutionRow = resolutionLabel;
    layout->addLayout(form);
    auto *keep = new QLabel(i18n("The width and height keep the crop's proportions."), page);
    keep->setWordWrap(true);
    QPalette quiet = keep->palette();
    quiet.setColor(QPalette::WindowText, keep->palette().color(QPalette::PlaceholderText));
    keep->setPalette(quiet);
    layout->addWidget(keep);
    m_resizeInfo = new QLabel(page);
    m_resizeInfo->setWordWrap(true);
    layout->addWidget(m_resizeInfo);
    auto *original = new QPushButton(i18n("Original Size"), page);
    paneroFlatTextButton(original);
    original->setToolTip(i18n("Save the photo at the size of the crop"));
    auto *row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(original);
    layout->addLayout(row);
    layout->addStretch();
    connect(m_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_updating)
            updateResize();
    });
    connect(m_width, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (!m_updating)
            applyResize(value, 0, false);
    });
    connect(m_height, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (!m_updating)
            applyResize(0, value, true);
    });
    connect(m_scale, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (!m_updating)
            applyScale(value);
    });
    connect(m_resolution, QOverload<int>::of(&QSpinBox::valueChanged), this, [this]() {
        if (m_updating)
            return;
        // A print size stays the same; the pixels follow the resolution.
        applyResize(m_width->value(), 0, false);
    });
    connect(original, &QPushButton::clicked, this, [this]() {
        auto recipe = m_session->recipe();
        recipe.resizeWidth = 0;
        recipe.dpi = 0;
        change(recipe);
    });
    return page;
}

void PaneroEditorPanel::start(const QSize &source, const PaneroEditRecipe &recipe)
{
    m_source = source;
    m_ratioChip = 0;
    const QSize oriented = PaneroImageOps::orientedSize(source, recipe);
    m_portrait = oriented.height() > oriented.width();
    auto fitted = recipe;
    // A frame from an older sidecar or another photo is made to fit.
    fitted.crop = PaneroImageOps::fitInside(oriented, recipe.straighten, recipe.crop);
    m_straightenBase = QRectF();
    m_straightening = false;
    m_session->start(fitted);
    m_cropStart = fitted;
    m_cropStartStep = 0;
    m_updating = true;
    m_unit->setCurrentIndex(Pixels);
    if (recipe.dpi > 0)
        m_resolution->setValue(recipe.dpi);
    m_updating = false;
    updateControls();
}

void PaneroEditorPanel::selectTool(Tool tool)
{
    if (tool == Tool::Crop && this->tool() != Tool::Crop) {
        m_cropStart = m_session->recipe();
        m_cropStartStep = m_session->position();
    }
    m_straightening = false;
    m_pages->setCurrentIndex(int(tool));
    Q_EMIT toolChanged(tool);
    Q_EMIT changed();
}

PaneroEditorPanel::Tool PaneroEditorPanel::tool() const
{
    return Tool(m_pages->currentIndex());
}

void PaneroEditorPanel::applyCrop()
{
    if (tool() != Tool::Crop)
        return;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: crop applied %dx%d", cropSize().width(), cropSize().height());
    selectTool(Tool::Adjust);
}

void PaneroEditorPanel::cancelCrop()
{
    if (tool() != Tool::Crop)
        return;
    // The tool's steps are forgotten, as if it had not been opened; after an
    // undo past its start, only its geometry is set back.
    m_straightenBase = QRectF();
    if (m_session->position() >= m_cropStartStep && m_session->revertTo(m_cropStartStep)
        && m_session->recipe() == m_cropStart) {
        updateControls();
        Q_EMIT changed();
    } else {
        auto recipe = m_session->recipe();
        recipe.crop = m_cropStart.crop;
        recipe.turns = m_cropStart.turns;
        recipe.flipHorizontal = m_cropStart.flipHorizontal;
        recipe.flipVertical = m_cropStart.flipVertical;
        recipe.straighten = m_cropStart.straighten;
        if (!(recipe == m_session->recipe()))
            change(recipe);
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: crop cancelled %dx%d", cropSize().width(), cropSize().height());
    selectTool(Tool::Adjust);
}

bool PaneroEditorPanel::grid() const
{
    return m_grid->isChecked();
}

double PaneroEditorPanel::ratio() const
{
    double ratio = m_ratios.value(m_ratioChip);
    if (ratio == 0)
        return 0;
    // Custom: as typed, width to height.
    if (ratio < -1.5)
        return double(m_customWidth->value()) / m_customHeight->value();
    if (ratio < 0) {
        const QSize photo = m_source;
        ratio = double(qMax(photo.width(), photo.height())) / qMax(1, qMin(photo.width(), photo.height()));
    }
    // Ratios are landscape (≥ 1); Portrait turns them.
    return m_portrait ? 1 / ratio : ratio;
}

void PaneroEditorPanel::chooseRatio(int chip)
{
    m_ratioChip = chip;
    for (int i = 0; i < m_ratioChips.size(); ++i)
        m_ratioChips.at(i)->setChecked(i == chip);
    auto recipe = m_session->recipe();
    // The largest frame of that ratio on the turned photo, centred.
    if (ratio() > 0)
        recipe.crop = PaneroImageOps::largestCrop(orientedSize(), recipe.straighten, ratio());
    change(recipe);
}

void PaneroEditorPanel::markSaved()
{
    m_session->markSaved();
    Q_EMIT changed();
}

void PaneroEditorPanel::undo()
{
    m_straightenBase = QRectF();
    if (m_session->undo()) {
        updateControls();
        Q_EMIT changed();
    }
}

void PaneroEditorPanel::redo()
{
    m_straightenBase = QRectF();
    if (m_session->redo()) {
        updateControls();
        Q_EMIT changed();
    }
}

void PaneroEditorPanel::paste(const PaneroEditRecipe &recipe)
{
    change(recipe);
}

void PaneroEditorPanel::rotate(int step)
{
    // A fixed ratio turns with the photo.
    if (step % 2)
        m_portrait = !m_portrait;
    change(PaneroImageOps::turned(m_session->recipe(), step));
}

void PaneroEditorPanel::flip(bool horizontal)
{
    change(PaneroImageOps::flipped(m_session->recipe(), horizontal));
}

void PaneroEditorPanel::setCrop(const QRectF &crop, bool committed)
{
    auto recipe = m_session->recipe();
    recipe.crop = crop;
    change(recipe, committed);
}

void PaneroEditorPanel::setHistogramImage(const QImage &image)
{
    m_histogram->setImage(image);
}

void PaneroEditorPanel::change(const PaneroEditRecipe &recipe, bool committed)
{
    // A frame changed by anything but the angle is the new base for turning.
    if (!m_changingAngle && recipe.crop != m_session->recipe().crop)
        m_straightenBase = QRectF();
    m_session->change(recipe, committed);
    updateControls();
    Q_EMIT changed();
}

QSize PaneroEditorPanel::cropSize() const
{
    return PaneroImageOps::cropArea(m_source, recipe()).size();
}

QSize PaneroEditorPanel::orientedSize() const
{
    return PaneroImageOps::orientedSize(m_source, recipe());
}

void PaneroEditorPanel::updateControls()
{
    m_updating = true;
    for (const auto &slider : qAsConst(m_toneSliders))
        slider.first->setValue(recipe().tone.*(slider.second));
    m_straighten->setValue(recipe().straighten);
    for (int i = 0; i < m_ratioChips.size(); ++i)
        m_ratioChips.at(i)->setChecked(i == m_ratioChip);
    m_orientation->setCurrent(m_portrait ? 1 : 0);
    const double chosen = m_ratios.value(m_ratioChip);
    m_orientation->setEnabled(m_ratioChip != 0 && chosen != 1 && chosen > -1.5);
    m_customRow->setVisible(chosen < -1.5);
    m_sharpen->setValue(recipe().sharpen);
    m_noise->setValue(recipe().noise);
    m_colourNoise->setValue(recipe().colourNoise);
    m_histogram->setTone(recipe().tone);
    m_markupClear->setEnabled(!recipe().markup.isEmpty());
    m_updating = false;
    if (!m_source.isEmpty()) {
        const QSize crop = cropSize();
        m_cropInfo->setText(i18n("Crop: %1 × %2 px", crop.width(), crop.height()));
    }
    updateResize();
}

void PaneroEditorPanel::updateResize()
{
    if (m_source.isEmpty())
        return;
    m_updating = true;
    const int unit = m_unit->currentIndex();
    const QSize crop = cropSize();
    const QSize output = PaneroImageOps::outputSize(m_source, recipe());
    const bool physical = unit >= Centimetres;
    m_resolution->setVisible(physical);
    m_resolutionRow->setVisible(physical);
    for (QWidget *row : qAsConst(m_sizeRows))
        row->setVisible(unit != Percent);
    for (QWidget *row : qAsConst(m_scaleRow))
        row->setVisible(unit == Percent);
    const int decimals = unit == Pixels ? 0 : unit == Millimetres || unit == Percent ? 1 : 2;
    for (auto *spin : {m_width, m_height}) {
        spin->setDecimals(decimals);
        spin->setSingleStep(unit == Pixels ? 10 : unit == Percent ? 5 : unit == Millimetres ? 1 : 0.1);
    }
    if (unit == Percent) {
        m_scale->setValue(100.0 * output.width() / qMax(1, crop.width()));
    } else {
        const double perUnit = pixelsPerUnit(unit, m_resolution->value());
        m_width->setValue(output.width() / perUnit);
        m_height->setValue(output.height() / perUnit);
    }
    m_updating = false;
    QString text = i18n("Saved size: %1 × %2 px", output.width(), output.height());
    if (recipe().dpi > 0)
        text += QLatin1Char('\n') + i18n("Prints at %1 × %2 cm (%3 ppi)", QLocale().toString(output.width() * 2.54 / recipe().dpi, 'f', 1),
                                          QLocale().toString(output.height() * 2.54 / recipe().dpi, 'f', 1), recipe().dpi);
    if (output.width() > crop.width())
        text += QLatin1Char('\n') + i18n("Larger than the cropped photo: the extra pixels are interpolated.");
    if (!PaneroImageOps::savableSize(output))
        text = i18n("This size is too large to save.");
    m_resizeInfo->setText(text);
}

void PaneroEditorPanel::applyResize(double width, double height, bool fromHeight)
{
    const int unit = m_unit->currentIndex();
    const QSize crop = cropSize();
    if (crop.isEmpty())
        return;
    const double perUnit = pixelsPerUnit(unit, m_resolution->value());
    const double pixels = fromHeight ? height * perUnit * crop.width() / crop.height() : width * perUnit;
    auto recipe = m_session->recipe();
    const int resized = qMax(1, qRound(pixels));
    recipe.resizeWidth = resized == crop.width() ? 0 : resized;
    if (unit >= Centimetres)
        recipe.dpi = m_resolution->value();
    change(recipe);
}

void PaneroEditorPanel::applyScale(double percent)
{
    const QSize crop = cropSize();
    if (crop.isEmpty())
        return;
    auto recipe = m_session->recipe();
    const int resized = qMax(1, qRound(percent / 100.0 * crop.width()));
    recipe.resizeWidth = resized == crop.width() ? 0 : resized;
    change(recipe);
}

QWidget *PaneroEditorPanel::createMarkupPage()
{
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("markupPage"));
    auto *layout = pageLayout(page);
    layout->addWidget(paneroSectionTitle(i18n("Draw"), page));
    // Select, then one tile per PaneroMarkupItem::Kind, in its order
    struct Tile {
        int tool;
        const char *icon;
        QString name;
        QString tip;
    };
    const QVector<Tile> tiles{
        {PaneroMarkupLayer::Select, "panero-markup-select", i18n("Select"), i18n("Select an item to move it, change its color or size, or remove it (Delete)")},
        {int(PaneroMarkupItem::Kind::Arrow), "panero-markup-arrow", i18n("Arrow"), i18n("Drag from where the arrow starts to where it points")},
        {int(PaneroMarkupItem::Kind::Rectangle), "panero-markup-rectangle", i18n("Rectangle"), i18n("Drag to draw a rectangle")},
        {int(PaneroMarkupItem::Kind::Ellipse), "panero-markup-ellipse", i18n("Ellipse"), i18n("Drag to draw an ellipse")},
        {int(PaneroMarkupItem::Kind::Text), "panero-markup-text", i18n("Text"), i18n("Click where the text goes, type, then press Enter")},
        {int(PaneroMarkupItem::Kind::Highlight), "panero-markup-highlight", i18n("Highlight"), i18n("Drag to highlight, like with a marker pen")},
        {int(PaneroMarkupItem::Kind::Blur), "panero-markup-blur", i18n("Blur"), i18n("Drag over an area to blur it (faces, names)")},
        {int(PaneroMarkupItem::Kind::Pixelate), "panero-markup-pixelate", i18n("Pixelate"), i18n("Drag over an area to cover it with blocks (number plates, addresses)")},
    };
    auto *grid = new QGridLayout;
    grid->setSpacing(4);
    m_markupTools = new QButtonGroup(page);
    m_markupTools->setExclusive(true);
    for (int i = 0; i < tiles.size(); ++i) {
        auto *tile = new PaneroToolTile(PaneroToolIcons::icon(QString::fromLatin1(tiles.at(i).icon)), tiles.at(i).name, page);
        tile->setToolTip(tiles.at(i).tip);
        tile->setObjectName(QStringLiteral("markupTool%1").arg(i));
        grid->addWidget(tile, i / 4, i % 4);
        // the group's ids are the tools plus one: −1 would ask for an automatic id
        m_markupTools->addButton(tile, tiles.at(i).tool + 1);
    }
    connect(m_markupTools, &QButtonGroup::idClicked, this, [this](int id) { chooseMarkupTool(id - 1); });
    m_markupTools->button(m_markupTool + 1)->setChecked(true);
    layout->addLayout(grid);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Color"), page));
    auto *colours = new QHBoxLayout;
    colours->setSpacing(2);
    const QVector<QPair<QColor, QString>> palette{
        {QColor(230, 40, 40), i18n("Red")},     {QColor(255, 204, 0), i18n("Yellow")}, {QColor(40, 170, 80), i18n("Green")},
        {QColor(30, 120, 230), i18n("Blue")},   {QColor(255, 255, 255), i18n("White")}, {QColor(20, 20, 20), i18n("Black")},
    };
    for (int i = 0; i < palette.size(); ++i) {
        auto *swatch = new PaneroSwatch(palette.at(i).first, palette.at(i).second, page);
        swatch->setObjectName(QStringLiteral("markupColour%1").arg(i));
        m_swatches.append(swatch);
        colours->addWidget(swatch);
        connect(swatch, &QToolButton::clicked, this, [this, swatch]() {
            m_markupColour = swatch->colour();
            updateMarkupStyle();
            Q_EMIT markupStyleChanged();
        });
    }
    colours->addStretch();
    layout->addLayout(colours);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Size"), page));
    m_markupSize = new PaneroSegmented(page);
    m_markupSize->setObjectName(QStringLiteral("markupSize"));
    m_markupSize->addOption(i18n("Small"), i18n("Thin lines and small text"));
    m_markupSize->addOption(i18n("Medium"));
    m_markupSize->addOption(i18n("Large"), i18n("Thick lines and large text"));
    connect(m_markupSize, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (m_updating)
            return;
        m_markupWidth = index + 1;
        Q_EMIT markupStyleChanged();
    });
    layout->addWidget(m_markupSize);

    layout->addSpacing(8);
    auto *hint = new QLabel(i18n("Drag on the photo to draw. With Select, drag an item to move it; Delete removes it. "
                                 "The markup is saved into the photo."),
                            page);
    hint->setWordWrap(true);
    QPalette dim = hint->palette();
    QColor text = dim.color(QPalette::WindowText);
    text.setAlphaF(0.7);
    dim.setColor(QPalette::WindowText, text);
    hint->setPalette(dim);
    layout->addWidget(hint);
    m_markupClear = new QPushButton(i18n("Remove All Markup"), page);
    m_markupClear->setObjectName(QStringLiteral("markupClear"));
    m_markupClear->setToolTip(i18n("Removes every arrow, shape, text and area (Undo brings them back)"));
    connect(m_markupClear, &QPushButton::clicked, this, [this]() { setMarkup(PaneroMarkup()); });
    layout->addWidget(m_markupClear, 0, Qt::AlignLeft);
    layout->addStretch();
    updateMarkupStyle();
    return page;
}

void PaneroEditorPanel::chooseMarkupTool(int tool)
{
    m_markupTool = tool;
    Q_EMIT markupStyleChanged();
}

void PaneroEditorPanel::updateMarkupStyle()
{
    const bool updating = m_updating;
    m_updating = true;
    for (PaneroSwatch *swatch : qAsConst(m_swatches))
        swatch->setChecked(swatch->colour() == m_markupColour);
    m_markupSize->setCurrent(m_markupWidth - 1);
    if (QAbstractButton *button = m_markupTools->button(m_markupTool + 1))
        button->setChecked(true);
    m_updating = updating;
}

void PaneroEditorPanel::setMarkup(const PaneroMarkup &markup)
{
    if (markup == recipe().markup)
        return;
    auto next = recipe();
    next.markup = markup;
    change(next);
}

void PaneroEditorPanel::showMarkupStyle(const QColor &colour, int width)
{
    m_markupColour = colour;
    m_markupWidth = qBound(1, width, 3);
    updateMarkupStyle();
}
