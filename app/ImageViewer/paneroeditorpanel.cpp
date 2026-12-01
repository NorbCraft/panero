/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditorpanel.h"

#include <KLocalizedString>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QFormLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <functional>
#include <cmath>

class PaneroHistogram : public QWidget
{
public:
    explicit PaneroHistogram(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumHeight(98);
        setToolTip(i18n("Drag the black, midpoint and white handles to adjust levels."));
        setAccessibleName(i18n("Histogram and Levels"));
    }

    void setTone(const PaneroTone &tone)
    {
        m_tone = tone;
        update();
    }

    void setImage(const QImage &image)
    {
        m_histogram.fill(0, 100);
        if (!image.isNull()) {
            const auto pixels = image.scaled(QSize(160, 160), Qt::KeepAspectRatio).convertToFormat(QImage::Format_RGB32);
            for (int y = 0; y < pixels.height(); ++y) {
                const auto *row = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
                for (int x = 0; x < pixels.width(); ++x)
                    ++m_histogram[qGray(row[x]) * 99 / 255];
            }
        }
        update();
    }

    std::function<void(const PaneroTone &, bool)> edited;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRect graph = rect().adjusted(7, 3, -7, -15);
        painter.fillRect(graph, palette().base());
        int peak = 1;
        for (auto value : qAsConst(m_histogram))
            peak = qMax(peak, value);
        const double bin = graph.width() / 100.0;
        for (int i = 0; i < m_histogram.size(); ++i) {
            const double height = graph.height() * std::sqrt(double(m_histogram.at(i)) / peak);
            painter.fillRect(QRectF(graph.left() + i * bin, graph.bottom() - height, bin + 0.5, height),
                             palette().color(QPalette::Highlight));
        }
        int index = 0;
        for (int value : {m_tone.black, m_tone.midtone, m_tone.white}) {
            const int x = graph.left() + qRound(value * graph.width() / 100.0);
            QPolygon triangle;
            triangle << QPoint(x, graph.bottom() - 3) << QPoint(x - 6, graph.bottom() + 10) << QPoint(x + 6, graph.bottom() + 10);
            painter.setBrush(index == 0 ? Qt::black : index == 1 ? Qt::gray : Qt::white);
            painter.setPen(palette().color(QPalette::Mid));
            painter.drawPolygon(triangle);
            ++index;
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        const int position = valueAt(event);
        const QList<int> values{m_tone.black, m_tone.midtone, m_tone.white};
        m_handle = 0;
        for (int i = 1; i < values.size(); ++i) {
            if (qAbs(values.at(i) - position) < qAbs(values.at(m_handle) - position))
                m_handle = i;
        }
        mouseMoveEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_handle < 0)
            return;
        const int value = valueAt(event);
        if (m_handle == 0)
            m_tone.black = qBound(0, value, m_tone.midtone - 1);
        else if (m_handle == 1)
            m_tone.midtone = qBound(m_tone.black + 1, value, m_tone.white - 1);
        else
            m_tone.white = qBound(m_tone.midtone + 1, value, 100);
        QToolTip::showText(event->globalPos(), m_handle == 0 ? i18n("Black: %1", m_tone.black)
                           : m_handle == 1 ? i18n("Midpoint: %1", m_tone.midtone) : i18n("White: %1", m_tone.white), this);
        edited(m_tone, false);
        update();
    }

    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (m_handle >= 0) {
            m_handle = -1;
            edited(m_tone, true);
        }
    }

private:
    int valueAt(const QMouseEvent *event) const
    {
        return qBound(0, qRound((event->x() - 7) * 100.0 / qMax(1, width() - 14)), 100);
    }

    PaneroTone m_tone;
    QVector<int> m_histogram;
    int m_handle = -1;
};

namespace
{
QScrollArea *scrollable(QWidget *page)
{
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setWidget(page);
    return area;
}
}

PaneroEditorPanel::PaneroEditorPanel(QWidget *parent)
    : QWidget(parent)
    , m_tabs(new QTabWidget(this))
{
    setMinimumWidth(255);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_tabs);

    auto *tone = new QWidget;
    auto *toneLayout = new QFormLayout(tone);
    m_histogram = new PaneroHistogram(tone);
    toneLayout->addRow(m_histogram);
    m_histogram->edited = [this](const PaneroTone &tone, bool committed) {
        auto recipe = m_recipe;
        recipe.tone = tone;
        change(recipe, committed);
    };
    addToneSlider(toneLayout, i18n("Exposure"), -40, 40, &PaneroTone::exposure, true);
    addToneSlider(toneLayout, i18n("Contrast"), -100, 100, &PaneroTone::contrast);
    addToneSlider(toneLayout, i18n("Saturation"), -100, 100, &PaneroTone::saturation);
    auto *balance = new QToolButton(tone);
    balance->setText(i18n("White Balance"));
    balance->setCheckable(true);
    balance->setArrowType(Qt::RightArrow);
    balance->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toneLayout->addRow(balance);
    auto *balancePanel = new QWidget(tone);
    auto *balanceLayout = new QFormLayout(balancePanel);
    balanceLayout->setContentsMargins(0, 0, 0, 0);
    addToneSlider(balanceLayout, i18n("Warmth"), -100, 100, &PaneroTone::warmth);
    addToneSlider(balanceLayout, i18n("Tint"), -100, 100, &PaneroTone::tint);
    balancePanel->hide();
    toneLayout->addRow(balancePanel);
    connect(balance, &QToolButton::toggled, this, [balance, balancePanel](bool open) {
        balance->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        balancePanel->setVisible(open);
    });
    auto *resetTone = new QPushButton(i18n("Reset Tone"), tone);
    toneLayout->addRow(resetTone);
    connect(resetTone, &QPushButton::clicked, this, [this]() {
        auto recipe = m_recipe;
        recipe.tone = PaneroTone();
        change(recipe);
    });
    m_tabs->addTab(scrollable(tone), i18n("Tone"));

    auto *crop = new QWidget;
    auto *cropLayout = new QFormLayout(crop);
    m_ratio = new QComboBox(crop);
    m_ratio->addItem(i18n("Free"), 0.0);
    m_ratio->addItem(i18n("Original"), -1.0);
    for (const auto &ratio : {QSize(3, 2), QSize(4, 3), QSize(16, 9), QSize(5, 4), QSize(1, 1),
                             QSize(2, 3), QSize(3, 4), QSize(9, 16), QSize(4, 5)})
        m_ratio->addItem(QStringLiteral("%1:%2").arg(ratio.width()).arg(ratio.height()), double(ratio.width()) / ratio.height());
    m_ratio->addItem(i18n("Fixed Size"), -2.0);
    cropLayout->addRow(i18n("Aspect ratio"), m_ratio);
    m_fixed = new QWidget(crop);
    auto *fixedLayout = new QFormLayout(m_fixed);
    fixedLayout->setContentsMargins(0, 0, 0, 0);
    m_unit = new QComboBox(m_fixed);
    m_unit->addItems({i18n("Pixels"), i18n("Centimetres"), i18n("Millimetres")});
    m_width = new QSpinBox(m_fixed);
    m_height = new QSpinBox(m_fixed);
    m_dpi = new QSpinBox(m_fixed);
    for (auto *spin : {m_width, m_height}) {
        spin->setRange(1, 32768);
        spin->setKeyboardTracking(false);
    }
    m_dpi->setRange(1, 2400);
    m_dpi->setValue(300);
    m_dpi->setKeyboardTracking(false);
    fixedLayout->addRow(i18n("Units"), m_unit);
    fixedLayout->addRow(i18n("Width"), m_width);
    fixedLayout->addRow(i18n("Height"), m_height);
    fixedLayout->addRow(i18n("DPI"), m_dpi);
    cropLayout->addRow(m_fixed);
    m_grid = new QCheckBox(i18n("Thirds grid"), crop);
    m_grid->setChecked(true);
    cropLayout->addRow(m_grid);
    auto *rotation = new QHBoxLayout;
    auto *left = new QPushButton(i18n("90° Left"), crop);
    auto *right = new QPushButton(i18n("90° Right"), crop);
    rotation->addWidget(left);
    rotation->addWidget(right);
    cropLayout->addRow(rotation);
    m_flipHorizontal = new QCheckBox(i18n("Flip horizontally"), crop);
    m_flipVertical = new QCheckBox(i18n("Flip vertically"), crop);
    cropLayout->addRow(m_flipHorizontal);
    cropLayout->addRow(m_flipVertical);
    m_straighten = new QSlider(Qt::Horizontal, crop);
    m_straighten->setRange(-150, 150);
    cropLayout->addRow(i18n("Straighten"), m_straighten);
    m_output = new QLabel(crop);
    m_output->setWordWrap(true);
    cropLayout->addRow(m_output);
    auto *resetCrop = new QPushButton(i18n("Reset Crop and Rotation"), crop);
    cropLayout->addRow(resetCrop);
    m_tabs->addTab(scrollable(crop), i18n("Crop && Rotate"));

    connect(m_ratio, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { changeRatio(); });
    connect(m_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { changeRatio(); });
    for (auto *spin : {m_width, m_height, m_dpi})
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this]() { changeRatio(); });
    connect(m_grid, &QCheckBox::toggled, this, &PaneroEditorPanel::changed);
    connect(left, &QPushButton::clicked, this, [this]() { rotate(-1); });
    connect(right, &QPushButton::clicked, this, [this]() { rotate(1); });
    connect(m_flipHorizontal, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_updating) {
            auto recipe = m_recipe;
            recipe.flipHorizontal = on;
            change(recipe);
        }
    });
    connect(m_flipVertical, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_updating) {
            auto recipe = m_recipe;
            recipe.flipVertical = on;
            change(recipe);
        }
    });
    connect(m_straighten, &QSlider::valueChanged, this, [this](int value) {
        if (!m_updating) {
            m_straighten->setToolTip(i18n("%1°", value / 10.0));
            auto recipe = m_recipe;
            recipe.straighten = value;
            change(recipe, !m_straighten->isSliderDown());
        }
    });
    connect(m_straighten, &QSlider::sliderReleased, this, [this]() { change(m_recipe); });
    connect(resetCrop, &QPushButton::clicked, this, [this]() {
        auto recipe = PaneroEditRecipe();
        recipe.tone = m_recipe.tone;
        m_updating = true;
        m_ratio->setCurrentIndex(0);
        m_updating = false;
        change(recipe);
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, &PaneroEditorPanel::changed);
}

void PaneroEditorPanel::addToneSlider(QFormLayout *layout, const QString &name, int min, int max,
                                     int PaneroTone::*field, bool ev)
{
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setAccessibleName(name);
    slider->setRange(min, max);
    layout->addRow(name, slider);
    m_toneSliders.append(qMakePair(slider, field));
    connect(slider, &QSlider::valueChanged, this, [this, slider, name, field, ev](int value) {
        const auto label = ev ? i18n("%1: %2 EV", name, value / 10.0) : i18n("%1: %2", name, value);
        slider->setToolTip(label);
        if (m_updating)
            return;
        if (slider->isSliderDown())
            QToolTip::showText(QCursor::pos(), label, slider);
        auto recipe = m_recipe;
        recipe.tone.*field = value;
        change(recipe, !slider->isSliderDown());
    });
    connect(slider, &QSlider::sliderReleased, this, [this]() { change(m_recipe); });
}

void PaneroEditorPanel::start(const QSize &source, const PaneroEditRecipe &recipe)
{
    m_source = source;
    m_recipe = m_saved = recipe;
    m_history = {recipe};
    m_position = 0;
    m_updating = true;
    m_ratio->setCurrentIndex(recipe.fixedPixels.isEmpty() ? 0 : m_ratio->count() - 1);
    m_unit->setCurrentIndex(0);
    m_width->setValue(recipe.fixedPixels.isEmpty() ? qMin(1200, source.width()) : recipe.fixedPixels.width());
    m_height->setValue(recipe.fixedPixels.isEmpty() ? qMin(800, source.height()) : recipe.fixedPixels.height());
    if (recipe.dpi)
        m_dpi->setValue(recipe.dpi);
    m_updating = false;
    updateControls();
}

void PaneroEditorPanel::selectCrop(bool crop)
{
    m_tabs->setCurrentIndex(crop ? 1 : 0);
}

bool PaneroEditorPanel::showingCrop() const
{
    return m_tabs->currentIndex() == 1;
}

bool PaneroEditorPanel::grid() const
{
    return m_grid->isChecked();
}

double PaneroEditorPanel::ratio() const
{
    const double aspect = m_ratio->currentData().toDouble();
    if (aspect == -1)
        return double(m_source.width()) / qMax(1, m_source.height());
    if (aspect == -2) {
        const QSize pixels = fixedSize();
        return double(pixels.width()) / qMax(1, pixels.height());
    }
    return aspect;
}

void PaneroEditorPanel::markSaved()
{
    m_saved = m_recipe;
    Q_EMIT changed();
}

void PaneroEditorPanel::undo()
{
    if (canUndo()) {
        --m_position;
        restoreHistoryEntry();
    }
}

void PaneroEditorPanel::redo()
{
    if (canRedo()) {
        ++m_position;
        restoreHistoryEntry();
    }
}

void PaneroEditorPanel::paste(const PaneroEditRecipe &recipe)
{
    change(recipe);
    restoreHistoryEntry();
}

void PaneroEditorPanel::restoreHistoryEntry()
{
    m_recipe = m_history.at(m_position);
    m_updating = true;
    m_ratio->setCurrentIndex(m_recipe.fixedPixels.isEmpty() ? 0 : m_ratio->count() - 1);
    if (!m_recipe.fixedPixels.isEmpty()) {
        m_unit->setCurrentIndex(0);
        m_width->setValue(m_recipe.fixedPixels.width());
        m_height->setValue(m_recipe.fixedPixels.height());
        if (m_recipe.dpi)
            m_dpi->setValue(m_recipe.dpi);
    }
    m_updating = false;
    updateControls();
    Q_EMIT changed();
}

void PaneroEditorPanel::rotate(int step)
{
    auto recipe = m_recipe;
    recipe.turns = (recipe.turns + step + 4) % 4;
    qSwap(recipe.flipHorizontal, recipe.flipVertical);
    const auto rect = recipe.crop;
    recipe.crop = step > 0 ? QRectF(1 - rect.bottom(), rect.left(), rect.height(), rect.width())
                           : QRectF(rect.top(), 1 - rect.right(), rect.height(), rect.width());
    if (ratio() > 0)
        recipe.crop = PaneroImageOps::fitRatio(recipe.crop, PaneroImageOps::geometrySize(m_source, recipe), ratio());
    change(recipe);
}

void PaneroEditorPanel::setCrop(const QRectF &crop, bool committed)
{
    auto recipe = m_recipe;
    recipe.crop = crop;
    change(recipe, committed);
}

void PaneroEditorPanel::setHistogramImage(const QImage &image)
{
    m_histogram->setImage(image);
}

void PaneroEditorPanel::change(const PaneroEditRecipe &recipe, bool committed)
{
    m_recipe = recipe;
    if (committed && !m_history.isEmpty() && !(recipe == m_history.at(m_position))) {
        m_history.resize(m_position + 1);
        m_history.append(recipe);
        ++m_position;
    }
    updateControls();
    Q_EMIT changed();
}

void PaneroEditorPanel::updateControls()
{
    m_updating = true;
    for (const auto &slider : qAsConst(m_toneSliders))
        slider.first->setValue(m_recipe.tone.*(slider.second));
    m_histogram->setTone(m_recipe.tone);
    m_straighten->setValue(m_recipe.straighten);
    m_flipHorizontal->setChecked(m_recipe.flipHorizontal);
    m_flipVertical->setChecked(m_recipe.flipVertical);
    const bool fixed = m_ratio->currentData().toDouble() == -2;
    m_fixed->setVisible(fixed);
    const bool physicalUnits = m_unit->currentIndex() > 0;
    m_dpi->setVisible(physicalUnits);
    static_cast<QFormLayout *>(m_fixed->layout())->labelForField(m_dpi)->setVisible(physicalUnits);
    m_updating = false;
    updateCropSize();
}

void PaneroEditorPanel::updateCropSize()
{
    if (m_source.isEmpty())
        return;
    const QSize geometry = PaneroImageOps::geometrySize(m_source, m_recipe);
    const QSize crop = PaneroImageOps::cropPixels(geometry, m_recipe.crop).size();
    const QSize result = m_recipe.fixedPixels.isEmpty() ? crop : m_recipe.fixedPixels;
    if (!PaneroImageOps::validSize(result)) {
        m_output->setText(i18n("The requested output is too large."));
        return;
    }
    QString text = i18n("Output: %1 × %2 px", result.width(), result.height());
    const double upscale = qMax(double(result.width()) / crop.width(), double(result.height()) / crop.height());
    if (upscale > 1.01) {
        text += QLatin1Char('\n') + i18n("Upscale: %1×", QLocale().toString(upscale, 'f', 2));
        if (m_recipe.dpi)
            text += QLatin1Char('\n') + i18n("Effective DPI: %1", qRound(m_recipe.dpi / upscale));
    }
    m_output->setText(text);
}

void PaneroEditorPanel::changeRatio()
{
    if (m_updating)
        return;
    auto recipe = m_recipe;
    const bool fixed = m_ratio->currentData().toDouble() == -2;
    recipe.fixedPixels = fixed ? fixedSize() : QSize();
    recipe.dpi = fixed && m_unit->currentIndex() > 0 ? m_dpi->value() : 0;
    const QRectF box = fixed ? QRectF(0, 0, 1, 1) : recipe.crop;
    recipe.crop = PaneroImageOps::fitRatio(box, PaneroImageOps::geometrySize(m_source, recipe), ratio());
    change(recipe);
}

QSize PaneroEditorPanel::fixedSize() const
{
    const int unit = m_unit->currentIndex();
    const double multiplier = unit == 1 ? m_dpi->value() / 2.54 : unit == 2 ? m_dpi->value() / 25.4 : 1.0;
    return QSize(qMax(1, qRound(m_width->value() * multiplier)), qMax(1, qRound(m_height->value() * multiplier)));
}
