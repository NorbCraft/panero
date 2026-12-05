/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintmode.h"

#include "paneroeditwidgets.h"
#include "paneroviewerchrome.h"

#include "paneroimagedecoder.h"

#include "../FileSystem/paneroslowpaths.h"
#include "../Print/paneroprintcropview.h"
#include "../Print/paneroprintrender.h"
#include "../Print/paneroprintsheetview.h"

#include <KAcceleratorManager>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <cmath>
#include <cstdio>

namespace
{
constexpr double mmPerInch = 25.4;
const char *configGroup = "Panero Print";
/// Preview sides: small for the sheet (every photo), large for the crop.
constexpr int smallSide = 720;
constexpr int largeSide = 2560;
constexpr int largeKept = 3;

struct PrinterList {
    QStringList names;
    QString defaultName;
};

/// Papers a printer offers, with their minimum margins. Call from a worker
/// (CUPS may ask the network).
QVector<PaneroPrintPaper> printerPapers(const QString &name, QString *defaultKey)
{
    QVector<PaneroPrintPaper> papers;
    const QPrinterInfo info = QPrinterInfo::printerInfo(name);
    if (info.isNull())
        return papers;
    QPrinter printer(info, QPrinter::HighResolution);
    for (const QPageSize &size : info.supportedPageSizes()) {
        printer.setPageSize(size);
        QPageLayout layout = printer.pageLayout();
        layout.setUnits(QPageLayout::Millimeter);
        papers.append(PaneroPrintSizes::paperFor(size, layout.minimumMargins()));
    }
    if (defaultKey)
        *defaultKey = info.defaultPageSize().key();
    return papers;
}

bool fitsIn(const QSizeF &size, const QSizeF &area)
{
    const double t = PaneroPrintLayout::toleranceMm;
    return (size.width() <= area.width() + t && size.height() <= area.height() + t)
        || (size.height() <= area.width() + t && size.width() <= area.height() + t);
}

QSizeF portrait(const QSizeF &size)
{
    return size.width() <= size.height() ? size : size.transposed();
}

/// "410 ppi · sharp"
QString ppiWords(const PaneroPrintItem &item)
{
    const int ppi = int(std::lround(item.ppi()));
    if (ppi <= 0)
        return QString();
    if (ppi < PaneroPrintLayout::blurryPpi)
        return i18nc("@info resolution of a photo at its print size", "%1 ppi · will look blurry", ppi);
    if (ppi < PaneroPrintLayout::softPpi)
        return i18nc("@info resolution of a photo at its print size", "%1 ppi · may look soft", ppi);
    return i18nc("@info resolution of a photo at its print size", "%1 ppi · sharp", ppi);
}

QScrollArea *scrollable(QWidget *page)
{
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(page);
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

/// A flat text button in the accent colour (a link-like action).
QToolButton *linkButton(const QString &text, const QString &toolTip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setText(text);
    button->setToolTip(toolTip);
    button->setAutoRaise(true);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QPalette accent = button->palette();
    accent.setColor(QPalette::ButtonText, accent.color(QPalette::Highlight));
    button->setPalette(accent);
    return button;
}

/// [−] field [+]: the field has no arrows (Panero's fields), the buttons step.
QWidget *stepper(QAbstractSpinBox *field, QWidget *parent)
{
    auto *box = new QWidget(parent);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    paneroStyleField(field);
    field->setAlignment(Qt::AlignCenter);
    field->setKeyboardTracking(false);
    field->setParent(box);
    auto button = [box](const QString &text, const QString &name) {
        auto *b = new QToolButton(box);
        b->setText(text);
        b->setAccessibleName(name);
        b->setAutoRaise(true);
        b->setAutoRepeat(true);
        b->setFixedSize(28, 28);
        return b;
    };
    auto *less = button(QStringLiteral("−"), i18n("Less"));
    auto *more = button(QStringLiteral("+"), i18n("More"));
    QObject::connect(less, &QToolButton::clicked, field, &QAbstractSpinBox::stepDown);
    QObject::connect(more, &QToolButton::clicked, field, &QAbstractSpinBox::stepUp);
    row->addWidget(less);
    row->addWidget(field, 1);
    row->addWidget(more);
    return box;
}

QString centreOf(const QWidget *w)
{
    if (!w || !w->isVisible())
        return QStringLiteral("-");
    const QPoint c = w->mapToGlobal(w->rect().center());
    return QStringLiteral("%1,%2").arg(c.x()).arg(c.y());
}
}

/// A notice under the panel: a tinted bar with an icon, the text and buttons
/// for its actions. (KMessageWidget follows the highlight colour in Panero,
/// so errors and successes looked alike.)
class PaneroPrintNotice : public QFrame
{
public:
    enum Type { Information, Positive, Warning, Error };

    explicit PaneroPrintNotice(QWidget *parent)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("paneroPrintNotice"));
        auto *column = new QVBoxLayout(this);
        column->setContentsMargins(10, 8, 10, 8);
        auto *row = new QHBoxLayout;
        m_icon = new QLabel(this);
        m_icon->setAlignment(Qt::AlignTop);
        m_text = new QLabel(this);
        m_text->setWordWrap(true);
        m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        row->addWidget(m_icon);
        row->addWidget(m_text, 1);
        column->addLayout(row);
        m_buttons = new QHBoxLayout;
        m_buttons->addStretch();
        column->addLayout(m_buttons);
        setType(Information);
        hide();
    }

    Type type() const
    {
        return m_type;
    }

    void setType(Type type)
    {
        m_type = type;
        static const char *icons[] = {"dialog-information", "dialog-positive", "dialog-warning", "dialog-error"};
        // The window's palette: this widget's own follows its style sheet,
        // so the previous tint would mix into the next.
        const QPalette base = parentWidget() ? parentWidget()->palette() : QPalette();
        const QColor colours[] = {base.color(QPalette::Highlight), QColor(39, 174, 96), QColor(246, 116, 0), QColor(218, 68, 83)};
        const QColor edge = colours[type];
        const QColor window = base.color(QPalette::Window);
        const auto mix = [&](double amount) {
            return QColor::fromRgbF(window.redF() * (1 - amount) + edge.redF() * amount, window.greenF() * (1 - amount) + edge.greenF() * amount,
                                    window.blueF() * (1 - amount) + edge.blueF() * amount);
        };
        setStyleSheet(QStringLiteral("#paneroPrintNotice { background: %1; border: 1px solid %2; border-radius: 8px; }")
                          .arg(mix(0.15).name(), mix(0.6).name()));
        const int size = style()->pixelMetric(QStyle::PM_SmallIconSize);
        m_icon->setPixmap(QIcon::fromTheme(QString::fromLatin1(icons[type])).pixmap(size, size));
    }

    void setText(const QString &text)
    {
        m_text->setText(text);
    }

    QString text() const
    {
        return m_text->text();
    }

    void clearActions()
    {
        // Later: a button's own click may have led here.
        while (m_buttons->count() > 1) {
            QLayoutItem *item = m_buttons->takeAt(1);
            if (QWidget *button = item->widget()) {
                button->hide();
                button->deleteLater();
            }
            delete item;
        }
    }

    void addButton(const QString &text, const std::function<void()> &action)
    {
        auto *button = new QPushButton(text, this);
        connect(button, &QPushButton::clicked, this, action);
        m_buttons->addWidget(button);
    }

private:
    Type m_type = Information;
    QLabel *m_icon;
    QLabel *m_text;
    QHBoxLayout *m_buttons;
};

PaneroPrintMode::PaneroPrintMode(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
    // The page: Crop and Sheet views in the viewer's central area.
    m_views = new QStackedWidget(window);
    m_crop = new PaneroPrintCropView(&m_layout, m_views);
    m_views->addWidget(m_crop);
    auto *sheetPage = new QWidget(m_views);
    auto *sheetLayout = new QVBoxLayout(sheetPage);
    sheetLayout->setContentsMargins(0, 0, 0, 0);
    sheetLayout->setSpacing(0);
    m_sheet = new PaneroPrintSheetView(&m_layout, sheetPage);
    sheetLayout->addWidget(m_sheet, 1);
    auto *nav = new QWidget(sheetPage);
    nav->setAutoFillBackground(true);
    nav->setBackgroundRole(QPalette::Window);
    auto *navRow = new QHBoxLayout(nav);
    navRow->setContentsMargins(0, 2, 0, 4);
    navRow->addStretch();
    m_previousSheet = new QToolButton(nav);
    m_previousSheet->setIcon(QIcon::fromTheme(QStringLiteral("go-previous")));
    m_previousSheet->setAutoRaise(true);
    m_previousSheet->setAccessibleName(i18n("Previous sheet"));
    m_sheetLabel = new QLabel(nav);
    m_nextSheet = new QToolButton(nav);
    m_nextSheet->setIcon(QIcon::fromTheme(QStringLiteral("go-next")));
    m_nextSheet->setAutoRaise(true);
    m_nextSheet->setAccessibleName(i18n("Next sheet"));
    navRow->addWidget(m_previousSheet);
    navRow->addWidget(m_sheetLabel);
    navRow->addWidget(m_nextSheet);
    navRow->addStretch();
    sheetLayout->addWidget(nav);
    m_views->addWidget(sheetPage);
    KAcceleratorManager::setNoAccel(m_views);

    buildBar(window);

    // The panel on the right, like the editor's.
    m_dock = new QDockWidget(i18n("Print"), window);
    m_dock->setObjectName(QStringLiteral("printDock"));
    m_dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_dock->setTitleBarWidget(new QWidget(m_dock));
    auto *panel = new QWidget(m_dock);
    panel->setMinimumWidth(300);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(0, 10, 0, 10);
    panelLayout->setSpacing(6);
    m_panels = new QStackedWidget(panel);
    m_panels->addWidget(scrollable(buildCropPanel()));
    m_panels->addWidget(scrollable(buildSheetPanel()));
    panelLayout->addWidget(m_panels, 1);
    auto *bottom = new QVBoxLayout;
    bottom->setContentsMargins(14, 0, 14, 0);
    m_notice = new PaneroPrintNotice(panel);
    bottom->addWidget(m_notice);
    m_status = new QLabel(panel);
    m_status->setWordWrap(true);
    bottom->addWidget(m_status);
    auto *progressRow = new QHBoxLayout;
    m_progress = new QProgressBar(panel);
    m_progress->setTextVisible(false);
    m_progress->hide();
    m_cancelButton = linkButton(i18n("Stop"), i18n("Stop printing or saving"), panel);
    m_cancelButton->hide();
    progressRow->addWidget(m_progress, 1);
    progressRow->addWidget(m_cancelButton);
    bottom->addLayout(progressRow);
    panelLayout->addLayout(bottom);
    m_dock->setWidget(panel);
    KAcceleratorManager::setNoAccel(panel);
    window->addDockWidget(Qt::RightDockWidgetArea, m_dock);
    m_dock->hide();

    connect(m_cancelButton, &QToolButton::clicked, this, [this]() { m_cancel.storeRelease(1); });
    connect(m_previousSheet, &QToolButton::clicked, this, [this]() {
        m_sheet->setSheet(m_sheet->sheet() - 1);
        refresh();
    });
    connect(m_nextSheet, &QToolButton::clicked, this, [this]() {
        m_sheet->setSheet(m_sheet->sheet() + 1);
        refresh();
    });
    connect(m_sheet, &PaneroPrintSheetView::selectionChanged, this, [this](int id) {
        if (const PaneroPrintItem *item = m_layout.item(id))
            Q_EMIT photoRequested(item->path);
    });
    connect(m_sheet, &PaneroPrintSheetView::moved, this, &PaneroPrintMode::refresh);
    connect(m_sheet, &PaneroPrintSheetView::cropRequested, this, [this](int id) {
        if (const PaneroPrintItem *item = m_layout.item(id))
            Q_EMIT photoRequested(item->path);
        selectTab(Tab::Crop);
    });
    connect(m_crop, &PaneroPrintCropView::cropChanged, this, [this](int, bool) {
        refreshCropPanel();
        m_sheet->update();
        if (!m_busy)
            refreshStatus();
    });
    connect(m_crop, &PaneroPrintCropView::addRequested, this, [this]() { include({m_currentPath}); });

    loadSettings();
}

PaneroPrintMode::~PaneroPrintMode()
{
    m_cancel.storeRelease(1);
}

QWidget *PaneroPrintMode::page() const
{
    return m_views;
}

void PaneroPrintMode::buildBar(QMainWindow *window)
{
    // As the edit header (layout B, D-040): Close on the left, the tabs in
    // the middle, the main button on the right.
    m_bar = new QToolBar(i18n("Print"), window);
    m_bar->setObjectName(QStringLiteral("imagePrintBar"));
    m_bar->setMovable(false);
    m_bar->setFloatable(false);
    m_bar->setContextMenuPolicy(Qt::PreventContextMenu);
    m_bar->setContentsMargins(6, 2, 6, 2);
    window->addToolBar(Qt::TopToolBarArea, m_bar);
    m_bar->hide();
    auto stretch = [this]() {
        auto *gap = new QWidget(m_bar);
        gap->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        return gap;
    };
    auto *close = new QAction(QIcon::fromTheme(QStringLiteral("window-close")), i18n("Close"), this);
    close->setToolTip(i18n("Leave Print (Esc); the photos and sizes stay until the viewer closes"));
    auto *closeButton = new QToolButton(m_bar);
    closeButton->setDefaultAction(close);
    closeButton->setAutoRaise(true);
    closeButton->setIconSize(QSize(20, 20));
    closeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_bar->addWidget(closeButton);
    m_bar->addWidget(stretch());
    m_tabs = new PaneroSegmented(m_bar);
    m_tabs->addOption(i18n("Crop"), i18n("The size, crop and copies of each photo"));
    m_tabs->addOption(i18n("Sheet"), i18n("The printer, the paper and the photos on it"));
    m_tabs->setMinimumWidth(220);
    m_bar->addWidget(m_tabs);
    m_bar->addWidget(stretch());
    m_goAction = new QAction(QIcon::fromTheme(QStringLiteral("document-print")), i18n("Print…"), this);
    m_goButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_bar);
    m_goButton->setDefaultAction(m_goAction);
    m_goButton->setIconSize(QSize(20, 20));
    m_goButton->applyStyle(Qt::ToolButtonTextOnly);
    m_bar->addWidget(m_goButton);
    KAcceleratorManager::setNoAccel(m_bar);
    connect(close, &QAction::triggered, this, &PaneroPrintMode::leaveRequested);
    connect(m_tabs, &PaneroSegmented::currentChanged, this, [this](int index) { selectTab(Tab(index)); });
    connect(m_goAction, &QAction::triggered, this, &PaneroPrintMode::go);
}

QWidget *PaneroPrintMode::buildCropPanel()
{
    auto *page = new QWidget;
    auto *layout = pageLayout(page);
    m_cropEmpty = new QLabel(i18n("This photo is not in the print. Add it with the button on the photo or with + in the strip below."), page);
    m_cropEmpty->setWordWrap(true);
    m_cropEmpty->setContentsMargins(0, 10, 0, 0);
    layout->addWidget(m_cropEmpty);
    m_cropControls = new QWidget(page);
    auto *controls = new QVBoxLayout(m_cropControls);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(6);
    layout->addWidget(m_cropControls);

    controls->addWidget(paneroSectionTitle(i18n("Size"), m_cropControls));
    auto *chips = new QGridLayout;
    chips->setSpacing(6);
    const auto presets = PaneroPrintSizes::photoSizes();
    int index = 0;
    for (const auto &preset : presets) {
        auto *chip = new PaneroChip(preset.label, m_cropControls);
        chip->setToolTip(preset.detail);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        // The four lab sizes in a row, then A4 page, Passport and Custom.
        if (index < 4)
            chips->addWidget(chip, 0, index);
        else
            chips->addWidget(chip, 1, (index - 4) * 4 / 3, 1, index == 5 ? 2 : 1);
        m_sizeChips.append(chip);
        m_sizeKeys.append(preset.key);
        const QString key = preset.key;
        connect(chip, &QToolButton::clicked, this, [this, key]() { chooseSize(key); });
        ++index;
    }
    auto *custom = new PaneroChip(i18nc("@item photo size", "Custom"), m_cropControls);
    custom->setToolTip(i18n("Your own width and height"));
    custom->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    chips->addWidget(custom, 1, 3);
    m_sizeChips.append(custom);
    m_sizeKeys.append(QStringLiteral("custom"));
    connect(custom, &QToolButton::clicked, this, [this]() { chooseSize(QStringLiteral("custom")); });
    controls->addLayout(chips);
    m_sizeDetail = new QLabel(m_cropControls);
    m_sizeDetail->setForegroundRole(QPalette::PlaceholderText);
    m_sizeDetail->setWordWrap(true);
    controls->addWidget(m_sizeDetail);

    m_customRow = new QWidget(m_cropControls);
    auto *customRow = new QHBoxLayout(m_customRow);
    customRow->setContentsMargins(0, 0, 0, 0);
    m_customWidth = new QDoubleSpinBox(m_customRow);
    m_customHeight = new QDoubleSpinBox(m_customRow);
    for (auto *spin : {m_customWidth, m_customHeight}) {
        paneroStyleField(spin);
        spin->setAlignment(Qt::AlignCenter);
        spin->setDecimals(1);
        spin->setKeyboardTracking(false);
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() {
            if (!m_updating)
                applyCustomSize();
        });
    }
    m_customWidth->setAccessibleName(i18n("Custom width"));
    m_customHeight->setAccessibleName(i18n("Custom height"));
    m_unit = new QComboBox(m_customRow);
    m_unit->addItem(i18nc("@item unit", "cm"), 10.0);
    m_unit->addItem(i18nc("@item unit", "mm"), 1.0);
    m_unit->addItem(i18nc("@item unit", "in"), mmPerInch);
    customRow->addWidget(m_customWidth, 1);
    customRow->addWidget(new QLabel(QStringLiteral("×"), m_customRow));
    customRow->addWidget(m_customHeight, 1);
    customRow->addWidget(m_unit);
    m_customRow->hide();
    controls->addWidget(m_customRow);
    connect(m_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_updating)
            refreshCropPanel();
    });

    m_orientation = new PaneroSegmented(m_cropControls);
    m_orientation->addOption(i18n("Landscape"));
    m_orientation->addOption(i18n("Portrait"));
    controls->addWidget(m_orientation);
    connect(m_orientation, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (m_updating)
            return;
        if (PaneroPrintItem *item = currentItem()) {
            item->landscape = index == 0;
            trace(QStringLiteral("orientation %1").arg(item->landscape ? QStringLiteral("landscape") : QStringLiteral("portrait")));
            relayout();
        }
    });

    controls->addWidget(paneroSectionTitle(i18n("Frame"), m_cropControls));
    m_fit = new PaneroSegmented(m_cropControls);
    m_fit->addOption(i18n("Fill the frame"), i18n("No white edges; the photo is cropped to the frame"));
    m_fit->addOption(i18n("Whole photo"), i18n("Nothing is cut off; white edges where the shapes differ"));
    controls->addWidget(m_fit);
    connect(m_fit, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (m_updating)
            return;
        if (PaneroPrintItem *item = currentItem()) {
            item->fit = index == 1;
            trace(QStringLiteral("fit %1").arg(item->fit));
            relayout();
        }
    });
    m_zoom = new PaneroSlider(i18n("Zoom"), 100, int(PaneroPrintCropView::maximumZoom * 100), m_cropControls);
    m_zoom->setDefaultValue(100);
    m_zoom->setSteps(5, 25);
    m_zoom->setFormat(0, QStringLiteral("%"), false);
    m_zoom->setToolTip(i18n("Zoom into the photo; drag the photo to choose the part. Double-click to reset."));
    controls->addWidget(m_zoom);
    connect(m_zoom, &PaneroSlider::valueChanged, this, [this](int value, bool) {
        if (m_updating)
            return;
        m_crop->setZoom(value / 100.0);
        m_sheet->update();
        refreshCropPanel();
    });

    controls->addWidget(paneroSectionTitle(i18n("Copies"), m_cropControls));
    auto *copiesRow = new QHBoxLayout;
    copiesRow->addWidget(new QLabel(i18n("Prints of this photo"), m_cropControls), 1);
    m_copies = new QSpinBox;
    m_copies->setRange(1, 99);
    m_copies->setAccessibleName(i18n("Copies"));
    auto *copiesBox = stepper(m_copies, m_cropControls);
    copiesBox->setFixedWidth(120);
    copiesRow->addWidget(copiesBox);
    controls->addLayout(copiesRow);
    connect(m_copies, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int copies) {
        if (m_updating)
            return;
        if (PaneroPrintItem *item = currentItem()) {
            item->copies = copies;
            trace(QStringLiteral("copies %1").arg(copies));
            relayout();
            Q_EMIT includedChanged();
        }
    });

    m_quality = new QLabel(m_cropControls);
    m_quality->setWordWrap(true);
    m_quality->setContentsMargins(0, 8, 0, 0);
    controls->addWidget(m_quality);
    m_forAll = linkButton(i18n("Use This Size for All Photos"), i18n("The same size and frame for every photo in the print"),
                          m_cropControls);
    controls->addWidget(m_forAll, 0, Qt::AlignLeft);
    m_remove = linkButton(i18n("Remove from the Print"), i18n("Take this photo out of the print (the photo itself stays)"),
                          m_cropControls);
    controls->addWidget(m_remove, 0, Qt::AlignLeft);
    connect(m_forAll, &QToolButton::clicked, this, &PaneroPrintMode::useForAll);
    connect(m_remove, &QToolButton::clicked, this, [this]() { toggle(m_currentPath); });
    layout->addStretch();
    return page;
}

QWidget *PaneroPrintMode::buildSheetPanel()
{
    auto *page = new QWidget;
    auto *layout = pageLayout(page);
    layout->addWidget(paneroSectionTitle(i18n("Print to"), page));
    m_target = new QComboBox(page);
    m_target->setAccessibleName(i18n("Print to"));
    m_target->addItem(QIcon::fromTheme(QStringLiteral("application-pdf")), i18n("Save as PDF"), QStringLiteral("pdf"));
    m_target->addItem(QIcon::fromTheme(QStringLiteral("image-jpeg")), i18n("Files for a Photo Lab"), QStringLiteral("images"));
    layout->addWidget(m_target);
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_updating)
            targetChanged();
    });

    m_imagesBox = new QWidget(page);
    auto *images = new QVBoxLayout(m_imagesBox);
    images->setContentsMargins(0, 4, 0, 0);
    m_imagesMode = new PaneroSegmented(m_imagesBox);
    m_imagesMode->addOption(i18n("Each photo"), i18n("One JPEG per photo at its print size: upload them and order the size there"));
    m_imagesMode->addOption(i18n("Whole sheets"), i18n("One JPEG per sheet, with the photos arranged on it"));
    images->addWidget(m_imagesMode);
    auto *imagesNote = new QLabel(i18n("JPEG files at their exact print sizes and 300 ppi, ready to upload to a photo lab."), m_imagesBox);
    imagesNote->setWordWrap(true);
    imagesNote->setForegroundRole(QPalette::PlaceholderText);
    images->addWidget(imagesNote);
    layout->addWidget(m_imagesBox);
    connect(m_imagesMode, &PaneroSegmented::currentChanged, this, [this]() {
        if (!m_updating)
            refresh();
    });

    m_paperBox = new QWidget(page);
    auto *paper = new QVBoxLayout(m_paperBox);
    paper->setContentsMargins(0, 0, 0, 0);
    paper->setSpacing(6);
    paper->addWidget(paneroSectionTitle(i18n("Paper"), m_paperBox));
    auto *chips = new QGridLayout;
    chips->setSpacing(6);
    const QList<QPair<QString, QSizeF>> common{{i18nc("@item paper", "A4"), QSizeF(210, 297)},
                                              {i18nc("@item paper", "10 × 15"), QSizeF(4 * mmPerInch, 6 * mmPerInch)},
                                              {i18nc("@item paper", "13 × 18"), QSizeF(5 * mmPerInch, 7 * mmPerInch)},
                                              {i18nc("@item paper", "A5"), QSizeF(148, 210)},
                                              {i18nc("@item paper", "Letter"), QSizeF(215.9, 279.4)}};
    for (int i = 0; i < common.size(); ++i) {
        auto *chip = new PaneroChip(common[i].first, m_paperBox);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        chip->setToolTip(PaneroPrintSizes::label(common[i].second));
        chips->addWidget(chip, i / 3, i % 3);
        m_paperChips.append(chip);
        m_paperChipSizes.append(common[i].second);
        connect(chip, &QToolButton::clicked, this, [this, i]() {
            // The paper of this size the target offers (printers name them their way).
            const QSizeF wanted = m_paperChipSizes[i];
            QString best;
            double bestDiff = 2.5;
            for (const auto &p : qAsConst(m_papers)) {
                if (p.borderless)
                    continue;
                const QSizeF mm = portrait(p.mm);
                const double diff = std::fabs(mm.width() - wanted.width()) + std::fabs(mm.height() - wanted.height());
                if (diff < bestDiff) {
                    bestDiff = diff;
                    best = p.key;
                }
            }
            if (!best.isEmpty())
                choosePaper(best);
            else
                refreshSheetPanel();
        });
    }
    m_morePapers = new PaneroChip(i18nc("@item paper", "More…"), m_paperBox);
    m_morePapers->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_morePapers->setToolTip(i18n("All papers"));
    chips->addWidget(m_morePapers, 1, 2);
    paper->addLayout(chips);
    connect(m_morePapers, &QToolButton::clicked, this, [this]() {
        QMenu menu(m_morePapers);
        for (const auto &p : qAsConst(m_papers)) {
            if (p.borderless)
                continue;
            QAction *action = menu.addAction(QStringLiteral("%1  (%2)").arg(p.label, PaneroPrintSizes::label(p.mm)));
            action->setData(p.key);
            action->setCheckable(true);
            action->setChecked(p.key == m_paperKey);
        }
        QAction *chosen = menu.exec(m_morePapers->mapToGlobal(QPoint(0, m_morePapers->height())));
        if (chosen)
            choosePaper(chosen->data().toString());
        else
            refreshSheetPanel();
    });
    m_paperOrientation = new PaneroSegmented(m_paperBox);
    m_paperOrientation->addOption(i18n("Portrait"));
    m_paperOrientation->addOption(i18n("Landscape"));
    paper->addWidget(m_paperOrientation);
    connect(m_paperOrientation, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (m_updating)
            return;
        m_layout.landscapePaper = index == 1;
        m_layout.manual = false;
        relayout();
    });
    m_borderless = new QCheckBox(i18n("Borderless when a photo fills the paper"), m_paperBox);
    m_borderless->setToolTip(i18n("The printer then prints to the edges: it enlarges the photo slightly past them, so a thin strip "
                                  "is cut off. Photo paper is recommended."));
    paper->addWidget(m_borderless);
    connect(m_borderless, &QCheckBox::toggled, this, [this]() {
        if (!m_updating)
            relayout();
    });
    m_paperNote = new QLabel(m_paperBox);
    m_paperNote->setWordWrap(true);
    m_paperNote->setForegroundRole(QPalette::PlaceholderText);
    paper->addWidget(m_paperNote);
    layout->addWidget(m_paperBox);

    m_arrangeBox = new QWidget(page);
    auto *arrange = new QVBoxLayout(m_arrangeBox);
    arrange->setContentsMargins(0, 0, 0, 0);
    arrange->setSpacing(6);
    arrange->addWidget(paneroSectionTitle(i18n("Arrange"), m_arrangeBox));
    auto *gapRow = new QHBoxLayout;
    gapRow->addWidget(new QLabel(i18n("Space between photos"), m_arrangeBox), 1);
    m_gap = new QDoubleSpinBox;
    m_gap->setDecimals(0);
    m_gap->setRange(0, 20);
    m_gap->setSuffix(i18nc("@item unit suffix", " mm"));
    m_gap->setAccessibleName(i18n("Space between photos"));
    auto *gapBox = stepper(m_gap, m_arrangeBox);
    gapBox->setFixedWidth(130);
    gapRow->addWidget(gapBox);
    arrange->addLayout(gapRow);
    connect(m_gap, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double mm) {
        if (m_updating)
            return;
        m_layout.spacingMm = mm;
        m_layout.manual = false;
        trace(QStringLiteral("gap %1").arg(mm));
        relayout();
    });
    m_guides = new QCheckBox(i18n("Cut guides"), m_arrangeBox);
    m_guides->setToolTip(i18n("Thin marks at the corners of each photo, where to cut"));
    arrange->addWidget(m_guides);
    connect(m_guides, &QCheckBox::toggled, this, [this](bool on) {
        m_layout.cutGuides = on;
        refresh();
    });
    m_arrange = linkButton(i18n("Arrange Again"), i18n("Place all photos again, on as few sheets as possible"), m_arrangeBox);
    arrange->addWidget(m_arrange, 0, Qt::AlignLeft);
    connect(m_arrange, &QToolButton::clicked, this, [this]() {
        m_layout.manual = false;
        m_layout.arrange();
        trace(QStringLiteral("arranged"));
        refresh();
    });
    layout->addWidget(m_arrangeBox);
    m_test = linkButton(i18n("Print a Test Sheet…"), i18n("A sheet with 10 cm rulers, to check that the printer prints at the exact size"),
                        page);
    layout->addWidget(m_test, 0, Qt::AlignLeft);
    connect(m_test, &QToolButton::clicked, this, &PaneroPrintMode::printTestSheet);
    layout->addStretch();
    return page;
}

void PaneroPrintMode::loadSettings()
{
    const KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    m_updating = true;
    m_rememberedTarget = group.readEntry("Target", QString());
    m_rememberedPaper = group.readEntry("Paper", QStringLiteral("A4"));
    m_layout.landscapePaper = group.readEntry("Landscape Paper", false);
    m_paperOrientation->setCurrent(m_layout.landscapePaper ? 1 : 0);
    // New keys in 0.5.0~dev.2 (D-052): no gap by default.
    m_layout.spacingMm = group.readEntry("Gap", 0.0);
    m_gap->setValue(m_layout.spacingMm);
    m_layout.marginMm = 0;
    m_layout.cutGuides = group.readEntry("Cut Guides", true);
    m_guides->setChecked(m_layout.cutGuides);
    m_imagesMode->setCurrent(group.readEntry("Images As Sheets", false) ? 1 : 0);
    m_borderless->setChecked(group.readEntry("Auto Borderless", true));
    const QString size = group.readEntry("Size", QStringLiteral("10x15"));
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == size)
            m_defaultSize = size;
    const int target = m_target->findData(m_rememberedTarget);
    if (target >= 0)
        m_target->setCurrentIndex(target);
    m_updating = false;
    targetChanged();
}

void PaneroPrintMode::saveSettings()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    group.writeEntry("Target", m_target->currentData().toString());
    group.writeEntry("Paper", m_paperKey);
    group.writeEntry("Landscape Paper", m_layout.landscapePaper);
    group.writeEntry("Gap", m_layout.spacingMm);
    group.writeEntry("Cut Guides", m_layout.cutGuides);
    group.writeEntry("Images As Sheets", m_imagesMode->current() == 1);
    group.writeEntry("Auto Borderless", m_borderless->isChecked());
    group.writeEntry("Size", m_defaultSize);
    group.sync();
}

void PaneroPrintMode::loadPrinters()
{
    m_printersLoaded = true;
    // In the background: CUPS can take a moment.
    auto *watcher = new QFutureWatcher<PrinterList>(this);
    connect(watcher, &QFutureWatcher<PrinterList>::finished, this, [this, watcher]() {
        const PrinterList list = watcher->result();
        watcher->deleteLater();
        m_updating = true;
        const QString wanted = m_rememberedTarget;
        QStringList names = list.names;
        // The default printer first.
        if (names.removeOne(list.defaultName))
            names.prepend(list.defaultName);
        int at = 0;
        for (const QString &name : qAsConst(names)) {
            const QPrinterInfo info = QPrinterInfo::printerInfo(name);
            const QString label = info.description().isEmpty() ? name : info.description();
            m_target->insertItem(at++, QIcon::fromTheme(QStringLiteral("printer")), label, QStringLiteral("printer:") + name);
        }
        if (at > 0)
            m_target->insertSeparator(at);
        int index = m_target->findData(wanted);
        if (index < 0 && at > 0)
            index = 0;
        if (index >= 0)
            m_target->setCurrentIndex(index);
        m_updating = false;
        trace(QStringLiteral("printers %1").arg(list.names.size()));
        targetChanged();
    });
    watcher->setFuture(QtConcurrent::run([]() {
        PrinterList list;
        if (!qEnvironmentVariableIsSet("PANERO_PRINT_NO_PRINTERS")) {
            list.names = QPrinterInfo::availablePrinterNames();
            list.defaultName = QPrinterInfo::defaultPrinterName();
        }
        return list;
    }));
}

void PaneroPrintMode::begin(const QStringList &include, const QString &current)
{
    m_active = true;
    if (!m_printersLoaded)
        loadPrinters();
    m_currentPath = current;
    this->include(include);
    m_bar->show();
    m_dock->show();
    selectTab(Tab::Crop);
    showCurrent();
    trace(QStringLiteral("mode on photos=%1").arg(m_layout.items.size()));
    refresh();
}

void PaneroPrintMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    saveSettings();
    m_bar->hide();
    m_dock->hide();
    trace(QStringLiteral("mode off"));
}

void PaneroPrintMode::cancelWork()
{
    m_cancel.storeRelease(1);
}

void PaneroPrintMode::selectTab(Tab tab)
{
    m_tabs->setCurrent(int(tab));
    m_views->setCurrentIndex(int(tab));
    m_panels->setCurrentIndex(int(tab));
    if (tab == Tab::Sheet)
        m_sheet->selectItem(itemFor(m_currentPath));
    trace(tab == Tab::Crop ? QStringLiteral("tab crop") : QStringLiteral("tab sheet"));
    refresh();
}

int PaneroPrintMode::itemFor(const QString &path) const
{
    for (const auto &item : m_layout.items)
        if (item.path == path)
            return item.id;
    return 0;
}

PaneroPrintItem *PaneroPrintMode::currentItem()
{
    const int id = itemFor(m_currentPath);
    return id ? m_layout.item(id) : nullptr;
}

bool PaneroPrintMode::isIncluded(const QString &path) const
{
    return itemFor(path) != 0;
}

QSet<QString> PaneroPrintMode::included() const
{
    QSet<QString> paths;
    for (const auto &item : m_layout.items)
        paths.insert(item.path);
    return paths;
}

QHash<QString, int> PaneroPrintMode::copies() const
{
    QHash<QString, int> copies;
    for (const auto &item : m_layout.items)
        copies.insert(item.path, item.copies);
    return copies;
}

void PaneroPrintMode::include(const QStringList &paths)
{
    if (m_busy)
        return;
    QSizeF sizeMm(101.6, 152.4);
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == m_defaultSize)
            sizeMm = preset.mm;
    int added = 0;
    for (const QString &path : paths) {
        // By name only: no file access here (cloud and network folders, D-018).
        if (path.isEmpty() || itemFor(path) || !PaneroImageDecoder::supportsPath(path))
            continue;
        const int id = m_layout.addItem(path, QSize(), m_defaultSize, sizeMm);
        ++added;
        if (m_pixels.contains(path)) {
            // Read before: its size is known.
            PaneroPrintItem *item = m_layout.item(id);
            item->pixels = m_pixels.value(path);
            item->landscape = item->pixels.width() > item->pixels.height();
            m_sheet->setPreviewImage(id, m_small.value(path));
        }
        requestPreview(path, false);
    }
    if (!added)
        return;
    trace(QStringLiteral("included %1 photos=%2").arg(added).arg(m_layout.items.size()));
    relayout();
    showCurrent();
    Q_EMIT includedChanged();
}

void PaneroPrintMode::toggle(const QString &path)
{
    if (m_busy)
        return;
    const int id = itemFor(path);
    if (!id) {
        include({path});
        return;
    }
    m_layout.removeItem(id);
    trace(QStringLiteral("removed photos=%1").arg(m_layout.items.size()));
    relayout();
    showCurrent();
    Q_EMIT includedChanged();
}

void PaneroPrintMode::requestPreview(const QString &path, bool large)
{
    const QString key = (large ? QStringLiteral("L:") : QStringLiteral("S:")) + path;
    if (m_loading.contains(key) || (large ? m_large.contains(path) : m_small.contains(path)))
        return;
    m_loading.insert(key);
    const QPointer<PaneroPrintMode> self(this);
    auto *watcher = new QFutureWatcher<PaneroPrintRender::Photo>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, path, key, large]() {
        PaneroPrintRender::Photo photo = watcher->result();
        watcher->deleteLater();
        m_loading.remove(key);
        const int id = itemFor(path);
        if (photo.image.isNull()) {
            if (id && !large) {
                m_layout.removeItem(id);
                showProblem(photo.error.isEmpty() ? i18n("%1 could not be read and was left out.", QFileInfo(path).fileName()) : photo.error);
                trace(QStringLiteral("unreadable %1").arg(QFileInfo(path).fileName()));
                relayout();
                Q_EMIT includedChanged();
            }
            return;
        }
        m_pixels.insert(path, photo.pixels);
        if (large) {
            m_large.insert(path, photo.image);
            m_largeOrder.removeAll(path);
            m_largeOrder.append(path);
            while (m_largeOrder.size() > largeKept)
                m_large.remove(m_largeOrder.takeFirst());
        } else {
            m_small.insert(path, photo.image);
        }
        if (PaneroPrintItem *item = id ? m_layout.item(id) : nullptr) {
            if (item->pixels.isEmpty()) {
                item->pixels = photo.pixels;
                item->landscape = photo.pixels.width() > photo.pixels.height();
                relayout();
            }
            if (!large)
                m_sheet->setPreviewImage(id, photo.image);
        }
        if (path == m_currentPath)
            showCurrent();
        else
            refresh();
    });
    watcher->setFuture(QtConcurrent::run([path, large]() {
        return PaneroPrintRender::load(path, QSize(large ? largeSide : smallSide, large ? largeSide : smallSide));
    }));
}

void PaneroPrintMode::showPhoto(const QString &path)
{
    if (path == m_currentPath)
        return;
    m_currentPath = path;
    trace(QStringLiteral("photo %1 in-print=%2").arg(QFileInfo(path).fileName()).arg(isIncluded(path)));
    showCurrent();
    if (m_views->currentIndex() == int(Tab::Sheet))
        m_sheet->selectItem(itemFor(path));
    refresh();
}

void PaneroPrintMode::showCurrent()
{
    if (!m_active)
        return;
    const PaneroPrintItem *item = currentItem();
    QImage image = m_large.value(m_currentPath);
    if (image.isNull()) {
        image = m_small.value(m_currentPath);
        if (!m_currentPath.isEmpty())
            requestPreview(m_currentPath, true);
    }
    if (item && item->pixels.isEmpty())
        image = QImage(); // "Reading the photo…"
    m_crop->setPhoto(item ? item->id : 0, image);
    refreshCropPanel();
}

void PaneroPrintMode::chooseSize(const QString &key)
{
    PaneroPrintItem *item = currentItem();
    if (!item)
        return;
    if (key == QLatin1String("custom")) {
        // The current size to start from, in the chosen unit.
        item->sizeKey = key;
        trace(QStringLiteral("size custom"));
        relayout();
        return;
    }
    for (const auto &preset : PaneroPrintSizes::photoSizes()) {
        if (preset.key != key)
            continue;
        item->sizeKey = key;
        item->sizeMm = preset.mm;
        item->zoom = 1;
        // The A4 page is usually upright; others follow the photo.
        m_defaultSize = key;
        trace(QStringLiteral("size %1").arg(key));
        relayout();
        return;
    }
}

void PaneroPrintMode::applyCustomSize()
{
    PaneroPrintItem *item = currentItem();
    if (!item || item->sizeKey != QLatin1String("custom"))
        return;
    const double unit = m_unit->currentData().toDouble();
    const QSizeF mm(m_customWidth->value() * unit, m_customHeight->value() * unit);
    if (mm.isEmpty())
        return;
    item->sizeMm = portrait(mm);
    item->landscape = mm.width() > mm.height();
    trace(QStringLiteral("custom %1x%2").arg(mm.width(), 0, 'f', 1).arg(mm.height(), 0, 'f', 1));
    relayout();
}

void PaneroPrintMode::useForAll()
{
    const PaneroPrintItem *current = currentItem();
    if (!current)
        return;
    const PaneroPrintItem model = *current;
    for (auto &other : m_layout.items) {
        if (other.id == model.id)
            continue;
        other.sizeKey = model.sizeKey;
        other.sizeMm = model.sizeMm;
        other.fit = model.fit;
        other.zoom = 1;
        other.centre = QPointF(0.5, 0.5);
        if (model.sizeKey == QLatin1String("custom"))
            other.landscape = model.landscape;
    }
    m_layout.manual = false;
    trace(QStringLiteral("size for all %1").arg(model.sizeKey));
    relayout();
}

PaneroPrintMode::Target PaneroPrintMode::target() const
{
    Target t;
    const QString data = m_target->currentData().toString();
    t.pdf = data == QLatin1String("pdf");
    t.images = data == QLatin1String("images");
    if (data.startsWith(QLatin1String("printer:")))
        t.printer = data.mid(8);
    return t;
}

void PaneroPrintMode::targetChanged()
{
    const Target t = target();
    if (t.printer.isEmpty()) {
        setPapers(PaneroPrintSizes::papers(), QStringLiteral("A4"));
    } else if (m_printerPapers.contains(t.printer)) {
        setPapers(m_printerPapers.value(t.printer), QString());
    } else {
        m_paperBox->setEnabled(false);
        const QString printer = t.printer;
        auto *watcher = new QFutureWatcher<QPair<QVector<PaneroPrintPaper>, QString>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, printer]() {
            const auto result = watcher->result();
            watcher->deleteLater();
            m_printerPapers.insert(printer, result.first);
            m_paperBox->setEnabled(true);
            if (target().printer == printer)
                setPapers(result.first.isEmpty() ? PaneroPrintSizes::papers() : result.first, result.second);
        });
        watcher->setFuture(QtConcurrent::run([printer]() {
            QString defaultKey;
            const auto papers = printerPapers(printer, &defaultKey);
            return qMakePair(papers, defaultKey);
        }));
    }
    m_goAction->setText(t.pdf ? i18n("Save PDF…") : (t.images ? i18n("Export…") : i18n("Print…")));
    m_goAction->setToolTip(t.pdf ? i18n("Save the sheets as a PDF (Ctrl+P)")
                                 : (t.images ? i18n("Save JPEG files for a photo lab (Ctrl+P)") : i18n("Print the sheets (Ctrl+P)")));
    m_goButton->applyStyle(Qt::ToolButtonTextOnly);
    trace(QStringLiteral("target %1").arg(m_target->currentData().toString()));
    refresh();
}

void PaneroPrintMode::setPapers(const QVector<PaneroPrintPaper> &papers, const QString &defaultKey)
{
    m_papers = papers;
    QString key;
    for (const QString &wanted : {m_rememberedPaper, defaultKey, QStringLiteral("A4")}) {
        for (const auto &p : papers)
            if (!p.borderless && !wanted.isEmpty() && p.key == wanted)
                key = p.key;
        if (!key.isEmpty())
            break;
    }
    if (key.isEmpty()) {
        for (const auto &p : papers)
            if (!p.borderless) {
                key = p.key;
                break;
            }
    }
    m_paperKey = key;
    relayout();
}

void PaneroPrintMode::choosePaper(const QString &key)
{
    m_paperKey = key;
    m_rememberedPaper = key;
    m_layout.manual = false;
    trace(QStringLiteral("paper chosen %1").arg(key));
    relayout();
}

PaneroPrintPaper PaneroPrintMode::selectedPaper() const
{
    for (const auto &paper : m_papers)
        if (paper.key == m_paperKey)
            return paper;
    return PaneroPrintSizes::papers().first();
}

QString PaneroPrintMode::borderlessTwin(const PaneroPrintPaper &paper) const
{
    if (paper.borderless)
        return paper.key;
    for (const auto &p : m_papers)
        if (p.borderless && p.key.section(QLatin1Char('.'), 0, 0) == paper.key.section(QLatin1Char('.'), 0, 0)
            && std::fabs(p.mm.width() - paper.mm.width()) < 1)
            return p.key;
    return QString();
}

void PaneroPrintMode::applyPaper()
{
    const PaneroPrintPaper paper = selectedPaper();
    m_layout.paper = paper;
    const Target t = target();
    const QString twin = t.printer.isEmpty() ? QString() : borderlessTwin(paper);
    // D-052 R5: a photo meant to fill the paper (larger than what the printer
    // reaches, not larger than the paper) prints borderless when it can.
    bool fills = false;
    const QSizeF area = m_layout.printableMm().size();
    const QSizeF sheet = m_layout.paperMm();
    for (const auto &item : qAsConst(m_layout.items))
        fills = fills || (!fitsIn(item.frameMm(), area) && fitsIn(item.frameMm(), sheet));
    bool borderless = false;
    if (fills && m_borderless->isChecked() && !twin.isEmpty()) {
        for (const auto &p : qAsConst(m_papers))
            if (p.key == twin)
                m_layout.paper = p;
        borderless = true;
    }
    m_borderless->setVisible(!t.printer.isEmpty());
    m_borderless->setEnabled(!twin.isEmpty());
    const QMarginsF edge = paper.minimumMargins;
    const double minimum = std::max({edge.left(), edge.top(), edge.right(), edge.bottom()});
    QString note;
    if (t.printer.isEmpty())
        note = t.pdf ? i18n("The PDF has the exact paper size. Print it at 100 % (actual size), not “Fit to page”.") : QString();
    else if (borderless)
        note = i18n("Borderless: the photo fills the paper. The printer enlarges it slightly past the edges, so a thin strip is cut "
                    "off. Use photo paper.");
    else if (twin.isEmpty() && fills)
        note = i18n("This printer cannot print borderless on this paper.");
    else if (minimum > 0.05)
        note = i18n("The printer cannot print the outer %1 mm of the paper (shaded).", QLocale().toString(std::ceil(minimum * 10) / 10, 'f', 1));
    m_paperNote->setText(note);
    m_paperNote->setVisible(!note.isEmpty());
    trace(QStringLiteral("paper %1 borderless=%2").arg(m_layout.paper.key).arg(m_layout.paper.borderless));
}

void PaneroPrintMode::relayout()
{
    // A result ("Saved …") is about the print before this change.
    if (!m_busy && m_notice->type() == PaneroPrintNotice::Positive) {
        m_notice->clearActions();
        m_notice->setType(PaneroPrintNotice::Information);
        m_notice->hide();
    }
    applyPaper();
    m_layout.updatePageItems();
    m_layout.syncPlacements();
    m_sheet->setSheet(m_sheet->sheet());
    refresh();
}

void PaneroPrintMode::refresh()
{
    if (!m_active)
        return;
    refreshCropPanel();
    refreshSheetPanel();
    const int sheets = m_layout.sheets;
    m_sheetLabel->setText(i18nc("@info", "Sheet %1 of %2", m_sheet->sheet() + 1, sheets));
    m_previousSheet->setEnabled(m_sheet->sheet() > 0);
    m_nextSheet->setEnabled(m_sheet->sheet() + 1 < sheets);
    m_previousSheet->parentWidget()->setVisible(sheets > 1);
    refreshStatus();
    m_crop->update();
    m_sheet->update();
}

void PaneroPrintMode::refreshCropPanel()
{
    const PaneroPrintItem *item = currentItem();
    m_cropEmpty->setVisible(!item);
    m_cropControls->setVisible(item);
    if (!item)
        return;
    m_updating = true;
    for (int i = 0; i < m_sizeChips.size(); ++i)
        m_sizeChips[i]->setChecked(m_sizeKeys[i] == item->sizeKey);
    const bool custom = item->sizeKey == QLatin1String("custom");
    QString detail;
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == item->sizeKey)
            detail = preset.detail;
    m_sizeDetail->setText(detail);
    m_sizeDetail->setVisible(!detail.isEmpty());
    m_customRow->setVisible(custom);
    const double unit = m_unit->currentData().toDouble();
    const QSizeF frame = item->frameMm();
    m_customWidth->setRange(unit >= 10 ? 0.5 : 5, 2000 / unit);
    m_customHeight->setRange(unit >= 10 ? 0.5 : 5, 2000 / unit);
    m_customWidth->setValue(frame.width() / unit);
    m_customHeight->setValue(frame.height() / unit);
    m_orientation->setCurrent(item->landscape ? 0 : 1);
    m_fit->setCurrent(item->fit ? 1 : 0);
    m_zoom->setValue(int(std::lround(item->zoom * 100)));
    m_zoom->setEnabled(!item->fit);
    m_copies->setValue(item->copies);
    const QString ppi = ppiWords(*item);
    m_quality->setText(ppi.isEmpty() ? QString() : i18n("Quality: %1", ppi));
    m_forAll->setEnabled(m_layout.items.size() > 1);
    m_updating = false;
    QString name;
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == item->sizeKey)
            name = preset.label;
    QStringList caption;
    if (!name.isEmpty())
        caption << name;
    caption << QStringLiteral("%1 × %2 cm")
                   .arg(QLocale().toString(frame.width() / 10, 'f', 1), QLocale().toString(frame.height() / 10, 'f', 1));
    if (!ppi.isEmpty())
        caption << ppi;
    m_crop->setCaption(caption.join(QStringLiteral(" · ")));
}

void PaneroPrintMode::refreshSheetPanel()
{
    const Target t = target();
    const bool eachPhoto = t.images && m_imagesMode->current() == 0;
    m_imagesBox->setVisible(t.images);
    m_paperBox->setVisible(!eachPhoto);
    m_arrangeBox->setVisible(!eachPhoto);
    m_test->setVisible(!t.images);
    m_arrange->setEnabled(m_layout.manual);
    m_updating = true;
    m_paperOrientation->setCurrent(m_layout.landscapePaper ? 1 : 0);
    const QSizeF current = portrait(selectedPaper().mm);
    bool onChip = false;
    for (int i = 0; i < m_paperChips.size(); ++i) {
        const QSizeF size = m_paperChipSizes[i];
        bool offered = false;
        for (const auto &p : qAsConst(m_papers)) {
            const QSizeF mm = portrait(p.mm);
            offered = offered || (!p.borderless && std::fabs(mm.width() - size.width()) + std::fabs(mm.height() - size.height()) < 2.5);
        }
        const bool chosen = std::fabs(current.width() - size.width()) + std::fabs(current.height() - size.height()) < 2.5;
        m_paperChips[i]->setEnabled(offered);
        m_paperChips[i]->setChecked(chosen);
        onChip = onChip || chosen;
    }
    m_morePapers->setChecked(!onChip);
    m_morePapers->setText(onChip ? i18nc("@item paper", "More…") : selectedPaper().label);
    m_updating = false;
}

void PaneroPrintMode::showProblem(const QString &text)
{
    m_notice->clearActions();
    m_notice->setType(PaneroPrintNotice::Warning);
    m_notice->setText(text);
    m_notice->show();
}

void PaneroPrintMode::refreshStatus()
{
    if (m_busy || !m_active)
        return;
    const Target t = target();
    m_goAction->setEnabled(false);
    if (m_layout.items.isEmpty()) {
        m_status->setText(i18n("Add photos with + in the strip below."));
        if (m_notice->type() != PaneroPrintNotice::Warning)
            m_notice->hide();
        trace(QStringLiteral("status items=0 sheets=0 printable=0 low=0 problem=empty"));
        return;
    }
    for (const auto &item : qAsConst(m_layout.items)) {
        if (item.pixels.isEmpty()) {
            m_status->setText(i18n("Reading the photos…"));
            return;
        }
    }
    const bool eachPhoto = t.images && m_imagesMode->current() == 0;
    QStringList tooLarge, misplaced;
    for (int i = 0; i < m_layout.placements.size() && !eachPhoto; ++i) {
        const int problems = m_layout.problems(i);
        const PaneroPrintItem *item = m_layout.item(m_layout.placements[i].item);
        if (problems & PaneroPrintLayout::TooLarge) {
            if (!tooLarge.contains(item->name))
                tooLarge << item->name;
        } else if (problems != PaneroPrintLayout::None && !misplaced.contains(item->name)) {
            misplaced << item->name;
        }
    }
    QString problem;
    const QRectF area = m_layout.printableMm();
    if (!tooLarge.isEmpty() || !misplaced.isEmpty())
        m_notice->clearActions();
    if (!tooLarge.isEmpty()) {
        problem = tooLarge.size() == 1
            ? i18n("%1 is larger than the printer can print on this paper (%2). Nothing was made smaller.", tooLarge.first(),
                   PaneroPrintSizes::label(area.size()))
            : i18n("%1 photos are larger than the printer can print on this paper (%2). Nothing was made smaller.", tooLarge.size(),
                   PaneroPrintSizes::label(area.size()));
        if (!m_borderless->isChecked() && !borderlessTwin(m_layout.paper).isEmpty() && !t.printer.isEmpty())
            m_notice->addButton(i18n("Print Borderless"), [this]() { m_borderless->setChecked(true); });
        m_notice->addButton(i18n("Make It Fit"), [this]() {
            m_layout.shrinkToFit();
            trace(QStringLiteral("shrunk"));
            relayout();
        });
    } else if (!misplaced.isEmpty()) {
        problem = misplaced.size() == 1 ? i18n("%1 overlaps another photo or reaches into the printer's edge.", misplaced.first())
                                        : i18n("%1 photos overlap others or reach into the printer's edge.", misplaced.size());
        m_notice->addButton(i18n("Arrange Again"), [this]() {
            m_layout.manual = false;
            m_layout.arrange();
            refresh();
        });
    }
    if (!problem.isEmpty()) {
        m_notice->setType(PaneroPrintNotice::Error);
        m_notice->setText(problem);
        m_notice->show();
    } else {
        QStringList soft;
        int blurry = 0;
        for (const auto &item : qAsConst(m_layout.items)) {
            if (item.ppi() > 0 && item.ppi() < PaneroPrintLayout::softPpi) {
                soft << item.name;
                blurry += item.ppi() < PaneroPrintLayout::blurryPpi;
            }
        }
        if (!soft.isEmpty() && m_notice->type() != PaneroPrintNotice::Positive) {
            m_notice->clearActions();
            m_notice->setType(PaneroPrintNotice::Warning);
            if (soft.size() == 1)
                m_notice->setText(blurry ? i18n("%1 has too few pixels for this size and will look blurry. A smaller size prints sharper.", soft.first())
                                         : i18n("%1 has few pixels for this size and may look soft. A smaller size prints sharper.", soft.first()));
            else
                m_notice->setText(blurry ? i18n("%1 photos have too few pixels for their sizes and may look blurry. Smaller sizes print sharper.", soft.size())
                                         : i18n("%1 photos have few pixels for their sizes and may look soft. Smaller sizes print sharper.", soft.size()));
            m_notice->show();
        } else if (soft.isEmpty() && m_notice->type() != PaneroPrintNotice::Positive) {
            m_notice->hide();
        }
    }
    int prints = 0;
    for (const auto &item : qAsConst(m_layout.items))
        prints += item.copies;
    QString status;
    if (eachPhoto) {
        status = i18np("One photo, saved at its exact size.", "%1 photos, each saved at its exact size.", m_layout.items.size());
    } else {
        status = i18ncp("@info photos in the print", "%1 photo", "%1 photos", m_layout.items.size()) + QStringLiteral(" · ")
            + i18ncp("@info prints with copies", "%1 print", "%1 prints", prints) + QStringLiteral(" · ")
            + i18ncp("@info sheets of a paper", "%1 sheet of %2", "%1 sheets of %2", m_layout.sheets, selectedPaper().label);
    }
    m_status->setText(status);
    m_goAction->setEnabled(problem.isEmpty() && (eachPhoto || !m_layout.placements.isEmpty()));
    traceGeometry();
    trace(QStringLiteral("status items=%1 sheets=%2 printable=%3 low=%4 problem=%5")
              .arg(m_layout.items.size())
              .arg(m_layout.sheets)
              .arg(problem.isEmpty())
              .arg(m_layout.lowResolution().size())
              .arg(problem.isEmpty() ? QStringLiteral("none") : problem));
}

void PaneroPrintMode::setBusy(bool busy)
{
    m_busy = busy;
    m_progress->setVisible(busy);
    m_cancelButton->setVisible(busy);
    m_goAction->setEnabled(!busy);
    m_panels->setEnabled(!busy);
    m_views->setEnabled(!busy);
    m_tabs->setEnabled(!busy);
    if (!busy)
        refresh();
}

void PaneroPrintMode::runOutput(const QString &what, const std::function<QString(const std::function<bool(int, int)> &)> &work,
                                const std::function<void()> &done)
{
    setBusy(true);
    m_cancel.storeRelease(0);
    m_notice->hide();
    m_status->setText(what);
    m_progress->setRange(0, std::max(1, int(m_layout.items.size())));
    m_progress->setValue(0);
    const QPointer<PaneroPrintMode> self(this);
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, done]() {
        const QString error = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        if (!error.isEmpty()) {
            m_notice->clearActions();
            m_notice->setType(PaneroPrintNotice::Error);
            m_notice->setText(error);
            m_notice->show();
            trace(QStringLiteral("output failed: %1").arg(error));
            return;
        }
        done();
    });
    QAtomicInt *cancel = &m_cancel;
    watcher->setFuture(QtConcurrent::run([work, self, cancel]() {
        return work([self, cancel](int value, int) {
            if (!self)
                return false;
            QMetaObject::invokeMethod(
                self.data(),
                [self, value]() {
                    if (self)
                        self->m_progress->setValue(value);
                },
                Qt::QueuedConnection);
            return cancel->loadAcquire() == 0;
        });
    }));
}

void PaneroPrintMode::showResult(const QString &text, const QString &openPath)
{
    m_notice->clearActions();
    m_notice->setType(PaneroPrintNotice::Positive);
    m_notice->setText(text);
    if (!openPath.isEmpty())
        m_notice->addButton(i18n("Open"), [openPath]() { QDesktopServices::openUrl(QUrl::fromLocalFile(openPath)); });
    m_notice->show();
}

void PaneroPrintMode::go()
{
    if (!m_active || m_busy || !m_goAction->isEnabled())
        return;
    const Target t = target();
    const bool eachPhoto = t.images && m_imagesMode->current() == 0;
    if (!eachPhoto && !m_layout.printable())
        return;
    const PaneroPrintLayout layout = m_layout; // the work uses its own copy
    const QString folder = QFileInfo(m_layout.items.first().path).absolutePath();
    // Next to the photos, unless they are on a slow drive (no file access in
    // the GUI thread there, D-018) or the folder is read-only.
    const bool writable = !PaneroSlowPaths::isSlowPath(folder) && QFileInfo(folder).isWritable();
    const QString startFolder = writable ? folder : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString testFile = qEnvironmentVariable("PANERO_PRINT_TEST_FILE");

    if (t.pdf) {
        const QString suggested = PaneroPrintRender::freeName(startFolder, i18nc("@info file name", "Photos to print"), QStringLiteral("pdf"));
        const QString file = !testFile.isEmpty() ? testFile
                                                 : QFileDialog::getSaveFileName(m_window, i18n("Save PDF"), suggested, i18n("PDF files (*.pdf)"));
        if (file.isEmpty())
            return;
        runOutput(i18n("Saving the PDF…"), [layout, file](const PaneroPrintRender::Progress &progress) {
            return PaneroPrintRender::writePdf(layout, file, progress);
        }, [this, file]() {
            trace(QStringLiteral("saved pdf %1").arg(file));
            showResult(i18n("Saved %1. Print it at the actual size (100 %, not “Fit to page”).", QFileInfo(file).fileName()), file);
        });
        return;
    }
    if (t.images) {
        const QString testFolder = qEnvironmentVariable("PANERO_PRINT_TEST_FOLDER");
        const QString chosen = !testFolder.isEmpty() ? testFolder : QFileDialog::getExistingDirectory(m_window, i18n("Save Images In"), startFolder);
        if (chosen.isEmpty())
            return;
        const bool sheets = !eachPhoto;
        auto written = QSharedPointer<QStringList>::create();
        runOutput(i18n("Saving the images…"), [layout, chosen, sheets, written](const PaneroPrintRender::Progress &progress) {
            return PaneroPrintRender::writeImages(layout, chosen, sheets, progress, written.data());
        }, [this, chosen, written]() {
            trace(QStringLiteral("saved images %1").arg(written->join(QLatin1Char('|'))));
            showResult(i18np("Saved one image in %2.", "Saved %1 images in %2.", written->size(), chosen), chosen);
        });
        return;
    }

    // A printer: its own dialog for quality, paper type and copies.
    auto printer = QSharedPointer<QPrinter>::create(QPrinter::HighResolution);
    printer->setPrinterName(t.printer);
    PaneroPrintRender::setUpPrinter(printer.data(), layout);
    QPrintDialog dialog(printer.data(), m_window);
    dialog.setWindowTitle(i18nc("@title:window", "Print"));
    dialog.setOption(QAbstractPrintDialog::PrintToFile, false);
    dialog.setOption(QAbstractPrintDialog::PrintPageRange, false);
    dialog.setOption(QAbstractPrintDialog::PrintSelection, false);
    if (dialog.exec() != QDialog::Accepted)
        return;
    // Another paper or printer chosen there: the sheet follows, and the
    // user checks it before printing.
    const QString chosenKey = printer->pageLayout().pageSize().key();
    const bool chosenLandscape = printer->pageLayout().orientation() == QPageLayout::Landscape;
    if (printer->printerName() != t.printer || chosenKey != layout.paper.pageSize().key() || chosenLandscape != layout.landscapePaper) {
        m_updating = true;
        const int index = m_target->findData(QStringLiteral("printer:") + printer->printerName());
        if (index >= 0)
            m_target->setCurrentIndex(index);
        m_rememberedPaper = chosenKey.section(QStringLiteral(".Borderless"), 0, 0);
        m_layout.landscapePaper = chosenLandscape;
        m_updating = false;
        targetChanged();
        m_notice->clearActions();
        m_notice->setType(PaneroPrintNotice::Information);
        m_notice->setText(i18n("The print settings use another paper. The sheet was arranged for it: check it and press Print again."));
        m_notice->show();
        selectTab(Tab::Sheet);
        return;
    }
    PaneroPrintRender::setUpPrinter(printer.data(), layout);
    const QString printerName = m_target->currentText();
    runOutput(i18n("Sending to the printer…"), [layout, printer](const PaneroPrintRender::Progress &progress) {
        return PaneroPrintRender::print(printer.data(), layout, progress);
    }, [this, printerName]() {
        trace(QStringLiteral("printed"));
        showResult(i18n("Sent to %1.", printerName), QString());
    });
}

void PaneroPrintMode::printTestSheet()
{
    const Target t = target();
    const PaneroPrintLayout layout = m_layout;
    if (t.printer.isEmpty()) {
        const QString start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString suggested = PaneroPrintRender::freeName(start, i18nc("@info file name", "Print test"), QStringLiteral("pdf"));
        const QString testFile = qEnvironmentVariable("PANERO_PRINT_TEST_FILE");
        const QString file = !testFile.isEmpty() ? testFile
                                                 : QFileDialog::getSaveFileName(m_window, i18n("Save Test Sheet"), suggested, i18n("PDF files (*.pdf)"));
        if (file.isEmpty())
            return;
        QSaveFile out(file);
        if (out.open(QIODevice::WriteOnly)) {
            {
                QPdfWriter pdf(&out);
                pdf.setCreator(QStringLiteral("Panero"));
                pdf.setResolution(600);
                pdf.setPageLayout(QPageLayout(layout.paper.pageSize(), layout.landscapePaper ? QPageLayout::Landscape : QPageLayout::Portrait,
                                              QMarginsF(), QPageLayout::Millimeter));
                QPainter painter(&pdf);
                PaneroPrintRender::paintTestSheet(painter, layout, pdf.resolution() / mmPerInch);
            }
            if (out.commit()) {
                showResult(i18n("Saved %1. Print it at the actual size and measure the rulers.", QFileInfo(file).fileName()), file);
                return;
            }
        }
        showProblem(i18n("Could not write %1.", file));
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    printer.setPrinterName(t.printer);
    PaneroPrintRender::setUpPrinter(&printer, layout);
    QPrintDialog dialog(&printer, m_window);
    dialog.setWindowTitle(i18nc("@title:window", "Print a Test Sheet"));
    if (dialog.exec() != QDialog::Accepted)
        return;
    PaneroPrintRender::setUpPrinter(&printer, layout);
    QPainter painter;
    if (!painter.begin(&printer))
        return;
    PaneroPrintRender::paintTestSheet(painter, layout, printer.resolution() / mmPerInch);
    painter.end();
    showResult(i18n("The test sheet was sent to %1. Measure the rulers: each should be exactly 10 cm.", m_target->currentText()), QString());
}

void PaneroPrintMode::traceGeometry() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE") || !m_active || !m_views->isVisible())
        return;
    // Screen positions of the controls and photos, for the window test.
    QStringList chips;
    for (int i = 0; i < m_sizeChips.size(); ++i)
        chips << m_sizeKeys[i] + QLatin1Char('=') + centreOf(m_sizeChips[i]);
    QStringList papers;
    for (int i = 0; i < m_paperChips.size(); ++i)
        papers << QString::number(i) + QLatin1Char('=') + centreOf(m_paperChips[i]);
    QStringList photos;
    for (int i = 0; i < m_layout.placements.size(); ++i) {
        if (m_layout.placements[i].sheet != m_sheet->sheet() || !m_sheet->isVisible())
            continue;
        const QRect r = m_sheet->widgetRect(i).toAlignedRect();
        const QPoint at = m_sheet->mapToGlobal(r.topLeft());
        photos << QStringLiteral("%1:%2,%3,%4,%5").arg(m_layout.placements[i].item).arg(at.x()).arg(at.y()).arg(r.width()).arg(r.height());
    }
    QString frame = QStringLiteral("-");
    if (m_crop->isVisible()) {
        const QRect r = m_crop->frameRect().toAlignedRect();
        const QPoint at = m_crop->mapToGlobal(r.topLeft());
        frame = QStringLiteral("%1,%2,%3,%4").arg(at.x()).arg(at.y()).arg(r.width()).arg(r.height());
    }
    const QRect tabs(m_tabs->mapToGlobal(QPoint(0, 0)), m_tabs->size());
    trace(QStringLiteral("geometry crop-tab=%1,%2 sheet-tab=%3,%4 go=%5 target=%6 gap=%7 portrait=%8 fit=%9 frame=%10 arrange=%11 sizes=%12 papers=%13 photos=%14")
              .arg(tabs.left() + tabs.width() / 4)
              .arg(tabs.center().y())
              .arg(tabs.left() + tabs.width() * 3 / 4)
              .arg(tabs.center().y())
              .arg(centreOf(m_goButton), centreOf(m_target), centreOf(m_gap), centreOf(m_orientation), centreOf(m_fit), frame,
                   centreOf(m_arrange), chips.join(QLatin1Char('|')), papers.join(QLatin1Char('|')))
              .arg(photos.join(QLatin1Char('|'))));
}

void PaneroPrintMode::trace(const QString &what) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: print %s\n", qPrintable(what));
}
