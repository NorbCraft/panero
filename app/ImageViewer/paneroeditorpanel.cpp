/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditorpanel.h"
#include "paneroeditwidgets.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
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

/// The photo's brightness distribution (the interactive zones follow in V5).
class PaneroHistogram : public QWidget
{
public:
    explicit PaneroHistogram(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumHeight(104);
        setAccessibleName(i18n("Histogram"));
        setToolTip(i18n("How many pixels of the edited photo have each brightness, from black on the left to white on the right."));
    }
    void setImage(const QImage &image)
    {
        m_bins.fill(0, 128);
        if (!image.isNull()) {
            const auto pixels = image.scaled(QSize(192, 192), Qt::KeepAspectRatio).convertToFormat(QImage::Format_RGB32);
            for (int y = 0; y < pixels.height(); ++y) {
                const auto *row = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
                for (int x = 0; x < pixels.width(); ++x)
                    ++m_bins[qGray(row[x]) * 127 / 255];
            }
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF graph = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QColor frame = palette().color(QPalette::WindowText);
        frame.setAlpha(40);
        QColor back = palette().color(QPalette::WindowText);
        back.setAlpha(12);
        painter.setPen(QPen(frame, 1));
        painter.setBrush(back);
        painter.drawRoundedRect(graph, 6, 6);
        int peak = 1;
        for (int value : qAsConst(m_bins))
            peak = qMax(peak, value);
        QPainterPath area;
        const QRectF inner = graph.adjusted(4, 6, -4, -2);
        area.moveTo(inner.bottomLeft());
        for (int i = 0; i < m_bins.size(); ++i) {
            const double x = inner.left() + inner.width() * i / (m_bins.size() - 1);
            area.lineTo(x, inner.bottom() - inner.height() * std::sqrt(double(m_bins.at(i)) / peak));
        }
        area.lineTo(inner.bottomRight());
        area.closeSubpath();
        QColor fill = palette().color(QPalette::WindowText);
        fill.setAlpha(110);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawPath(area);
    }

private:
    QVector<int> m_bins;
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

QToolButton *iconButton(const QString &icon, const QString &tip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setIcon(QIcon::fromTheme(icon));
    button->setIconSize(QSize(20, 20));
    button->setAutoRaise(true);
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    return button;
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
    layout->addWidget(m_pages, 1);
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
    reset->setToolTip(i18n("Set light and colour back to the original"));
    auto *topRow = new QHBoxLayout;
    topRow->addWidget(histogramToggle);
    topRow->addStretch();
    topRow->addWidget(reset);
    layout->addLayout(topRow);
    m_histogram = new PaneroHistogram(page);
    layout->addWidget(m_histogram);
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

    layout->addWidget(paneroSectionTitle(i18n("Light"), page));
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
    layout->addWidget(paneroSectionTitle(i18n("Colour"), page));
    addToneSlider(layout, i18n("Temperature"), &PaneroTone::temperature)
        ->setGradient({QColor(58, 120, 230), QColor(200, 200, 200), QColor(240, 170, 40)});
    addToneSlider(layout, i18n("Tint"), &PaneroTone::tint)->setGradient({QColor(60, 175, 80), QColor(200, 200, 200), QColor(200, 70, 200)});
    addToneSlider(layout, i18n("Vibrance"), &PaneroTone::vibrance)->setToolTip(i18n("Strengthens muted colours more than strong ones."));
    addToneSlider(layout, i18n("Saturation"), &PaneroTone::saturation)
        ->setGradient({QColor(140, 140, 140), QColor(170, 150, 140), QColor(232, 88, 52)});
    layout->addStretch();
    return page;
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
                            QStringLiteral("16:9"), QStringLiteral("5:4")};
    m_ratios = {0, -1, 1, 4.0 / 3, 3.0 / 2, 16.0 / 9, 5.0 / 4};
    for (int i = 0; i < names.size(); ++i) {
        auto *chip = new PaneroChip(names.at(i), page);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        chips->addWidget(chip, i / 4, i % 4);
        m_ratioChips.append(chip);
        connect(chip, &QToolButton::clicked, this, [this, i]() { chooseRatio(i); });
    }
    layout->addLayout(chips);
    // Landscape or portrait for the chosen ratio.
    m_orientation = new PaneroSegmented(page);
    m_orientation->addOption(i18n("Landscape"));
    m_orientation->addOption(i18n("Portrait"));
    layout->addWidget(m_orientation);
    connect(m_orientation, &PaneroSegmented::currentChanged, this, [this](int index) {
        m_portrait = index == 1;
        chooseRatio(m_ratioChip);
    });

    layout->addWidget(paneroSectionTitle(i18n("Straighten"), page));
    m_straighten = new PaneroSlider(i18n("Angle"), -450, 450, page);
    m_straighten->setSteps(1, 10);
    m_straighten->setFormat(1, QStringLiteral("°"));
    m_straighten->setToolTip(i18n("Turn the photo by up to 45° in 0.1° steps. Double-click to reset."));
    layout->addWidget(m_straighten);
    connect(m_straighten, &PaneroSlider::valueChanged, this, [this](int value, bool committed) {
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

    layout->addWidget(paneroSectionTitle(i18n("Rotate and flip"), page));
    auto *turns = new QHBoxLayout;
    auto *left = iconButton(QStringLiteral("object-rotate-left"), i18n("Rotate left (Ctrl+L)"), page);
    auto *right = iconButton(QStringLiteral("object-rotate-right"), i18n("Rotate right (Ctrl+R)"), page);
    auto *flipH = iconButton(QStringLiteral("object-flip-horizontal"), i18n("Flip horizontally"), page);
    auto *flipV = iconButton(QStringLiteral("object-flip-vertical"), i18n("Flip vertically"), page);
    for (auto *button : {left, right, flipH, flipV})
        turns->addWidget(button);
    turns->addStretch();
    layout->addLayout(turns);
    connect(left, &QToolButton::clicked, this, [this]() { rotate(-1); });
    connect(right, &QToolButton::clicked, this, [this]() { rotate(1); });
    connect(flipH, &QToolButton::clicked, this, [this]() { flip(true); });
    connect(flipV, &QToolButton::clicked, this, [this]() { flip(false); });

    m_grid = new QCheckBox(i18n("Rule-of-thirds grid"), page);
    m_grid->setChecked(true);
    layout->addWidget(m_grid);
    connect(m_grid, &QCheckBox::toggled, this, &PaneroEditorPanel::changed);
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
        spin->setRange(0.01, 99999);
        spin->setKeyboardTracking(false);
        spin->setAccelerated(true);
    }
    m_resolution = new QSpinBox(page);
    m_resolution->setRange(1, 2400);
    m_resolution->setValue(300);
    m_resolution->setSuffix(i18nc("@item:valuesuffix pixels per inch", " ppi"));
    m_resolution->setKeyboardTracking(false);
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
    auto recipe = m_session->recipe();
    recipe.turns = (recipe.turns + step + 4) % 4;
    // A fixed ratio turns with the photo.
    if (step % 2)
        m_portrait = !m_portrait;
    qSwap(recipe.flipHorizontal, recipe.flipVertical);
    const auto rect = recipe.crop;
    recipe.crop = step > 0 ? QRectF(1 - rect.bottom(), rect.left(), rect.height(), rect.width())
                           : QRectF(rect.top(), 1 - rect.right(), rect.height(), rect.width());
    change(recipe);
}

void PaneroEditorPanel::flip(bool horizontal)
{
    auto recipe = m_session->recipe();
    const auto rect = recipe.crop;
    if (horizontal) {
        recipe.flipHorizontal = !recipe.flipHorizontal;
        recipe.crop = QRectF(1 - rect.right(), rect.top(), rect.width(), rect.height());
    } else {
        recipe.flipVertical = !recipe.flipVertical;
        recipe.crop = QRectF(rect.left(), 1 - rect.bottom(), rect.width(), rect.height());
    }
    recipe.straighten = -recipe.straighten;
    change(recipe);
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
    m_orientation->setEnabled(m_ratioChip != 0 && m_ratios.value(m_ratioChip) != 1);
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
    if (!PaneroImageOps::validSize(output))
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
