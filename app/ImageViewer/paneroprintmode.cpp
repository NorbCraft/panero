/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintmode.h"

#include "paneroeditwidgets.h"
#include "paneromodebar.h"
#include "panerotoolicons.h"
#include "paneroimagecanvas.h"
#include "paneronewfiles.h"
#include "panerosavepopup.h"
#include "panerotoolchrome.h"

#include "paneroimagedecoder.h"

#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../ToolKit/paneroaccess.h"
#include "../Print/paneroprintjob.h"
#include "../Print/paneroprintrender.h"
#include "../Print/paneroprintsheetview.h"

#include <KAcceleratorManager>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFrame>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QLineEdit>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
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
/// Preview sides: small for the sheets (every photo), large for the crop.
constexpr int smallSide = 720;
/// With so many photos the small pictures are smaller: they are all kept.
constexpr int manyPhotos = 100;
constexpr int smallSideOfMany = 480;
constexpr int largeSide = 3072;
constexpr int largeKept = 2;

struct PrinterList {
    QStringList names; ///< the default printer first
    QStringList labels;
};

/// Call from a worker: CUPS asks each printer, and a network printer may take seconds (review 6-14).
PrinterList readPrinters()
{
    PrinterList list;
    if (qEnvironmentVariableIsSet("PANERO_PRINT_NO_PRINTERS"))
        return list;
    list.names = QPrinterInfo::availablePrinterNames();
    const QString first = QPrinterInfo::defaultPrinterName();
    if (list.names.removeOne(first))
        list.names.prepend(first);
    for (const QString &name : qAsConst(list.names)) {
        const QString description = QPrinterInfo::printerInfo(name).description();
        list.labels << (description.isEmpty() ? name : description);
    }
    return list;
}

/// Papers a printer offers, with their minimum margins.
struct PaperList {
    QVector<PaneroPrintPaper> papers;
    QString defaultKey;
#ifdef Q_OS_WIN
    PaneroWinPrinter::Settings settings;
#endif
};

#ifdef Q_OS_WIN
/// Call from a worker: the driver may ask the network.
PaperList printerPapers(const QString &name)
{
    PaperList list;
    list.settings = PaneroWinPrinter::Settings::of(name);
    const PaneroWinPrinter::Printer printer = PaneroWinPrinter::read(name, true);
    for (const auto &p : printer.papers) {
        PaneroPrintPaper paper = PaneroPrintSizes::windowsPaper(p.id, p.name, p.mm, p.margins);
        // a paper without edges beside one of the same size with them
        if (p.margins.isNull()) {
            for (const auto &other : printer.papers)
                paper.borderless = paper.borderless || (!other.margins.isNull() && other.mm == p.mm);
        }
        if (p.id == printer.defaultPaper)
            list.defaultKey = paper.key;
        list.papers.append(paper);
    }
    return list;
}
#else
/// Call from a worker (CUPS may ask the network).
PaperList printerPapers(const QString &name)
{
    PaperList list;
    const QPrinterInfo info = QPrinterInfo::printerInfo(name);
    if (info.isNull())
        return list;
    QPrinter printer(info, QPrinter::HighResolution);
    for (const QPageSize &size : info.supportedPageSizes()) {
        printer.setPageSize(size);
        QPageLayout layout = printer.pageLayout();
        layout.setUnits(QPageLayout::Millimeter);
        list.papers.append(PaneroPrintSizes::paperFor(size, layout.minimumMargins()));
    }
    list.defaultKey = info.defaultPageSize().key();
    return list;
}
#endif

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
    paneroThinScrollBars(area);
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
    accent.setColor(QPalette::ButtonText, accent.color(QPalette::Link));
    button->setPalette(accent);
    return button;
}

QString centreOf(const QWidget *w)
{
    if (!w || !w->isVisible())
        return QStringLiteral("-");
    const QPoint c = w->mapToGlobal(w->rect().center());
    return QStringLiteral("%1,%2").arg(c.x()).arg(c.y());
}
}

namespace
{
bool isTyping()
{
    QWidget *focus = QApplication::focusWidget();
    return qobject_cast<QLineEdit *>(focus) || qobject_cast<QAbstractSpinBox *>(focus) || qobject_cast<QComboBox *>(focus);
}

QString sizeName(const QString &key, PaneroPrintMode::Kind kind)
{
    if (key == QLatin1String("page"))
        return kind == PaneroPrintMode::Kind::Print ? i18nc("@item photo size", "Fill the paper") : i18nc("@item photo size", "Whole sheet");
    if (key == QLatin1String("custom"))
        return i18nc("@item photo size", "Custom");
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == key)
            return preset.label;
    return QString();
}

bool validSize(const QString &key)
{
    return !sizeName(key, PaneroPrintMode::Kind::Print).isEmpty();
}

QSizeF presetMm(const QString &key)
{
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == key)
            return preset.mm;
    return QSizeF();
}
}

PaneroPrintMode::PaneroPrintMode(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
    // The page: the sheets, or the photo in the crop step.
    m_views = new QStackedWidget(window);
    m_sheet = new PaneroPrintSheetView(&m_layout, m_views);
    m_views->addWidget(m_sheet);
    m_cropCanvas = new PaneroImageCanvas(m_views, PaneroImageCanvas::WheelMode::Scroll);
    m_cropCanvas->setFitMargin(40);
    m_views->addWidget(m_cropCanvas);
    KAcceleratorManager::setNoAccel(m_views);

    buildBars(window);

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
    m_panels->addWidget(scrollable(buildPanel()));
    m_panels->addWidget(scrollable(buildCropPanel()));
    panelLayout->addWidget(m_panels, 1);
    auto *bottom = new QVBoxLayout;
    bottom->setContentsMargins(14, 0, 14, 0);
    m_notice = new PaneroPanelNotice(panel);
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
    connect(m_sheet, &PaneroPrintSheetView::selectionChanged, this, [this](int id) {
        if (const PaneroPrintItem *item = m_layout.item(id))
            Q_EMIT photoRequested(item->path);
    });
    connect(m_sheet, &PaneroPrintSheetView::moved, this, [this]() {
        markChanged();
        refresh();
    });
    connect(m_sheet, &PaneroPrintSheetView::sheetChanged, this, [this](int sheet) {
        trace(QStringLiteral("sheet shown %1/%2").arg(sheet + 1).arg(m_layout.sheets));
        traceGeometry();
    });
    connect(m_sheet, &PaneroPrintSheetView::cropRequested, this, [this](int id) { openCrop(id); });
    connect(m_cropCanvas, &PaneroImageCanvas::cropMoved, this, [this](const QRectF &rect, bool committed) {
        PaneroPrintItem *item = m_layout.item(m_cropItem);
        if (!item)
            return;
        item->userCrop = rect;
        m_straightenBase = QRectF();
        updateCropFrame();
        refreshCropPanel();
        if (committed)
            trace(QStringLiteral("crop moved %1,%2,%3,%4")
                      .arg(rect.x(), 0, 'f', 3)
                      .arg(rect.y(), 0, 'f', 3)
                      .arg(rect.width(), 0, 'f', 3)
                      .arg(rect.height(), 0, 'f', 3));
    });
    connect(m_cropCanvas, &PaneroImageCanvas::cropApplied, this, &PaneroPrintMode::finishCrop);
    connect(m_cropCanvas, &PaneroImageCanvas::zoomChanged, this, [this]() {
        m_zoomLabel->setText(m_cropCanvas->isFitted() ? i18nc("@action zoom", "Fit") : QStringLiteral("%1%").arg(m_cropCanvas->zoomPercent()));
    });
}

PaneroPrintMode::~PaneroPrintMode()
{
    m_cancel.storeRelease(1);
}

QWidget *PaneroPrintMode::page() const
{
    return m_views;
}

void PaneroPrintMode::buildBars(QMainWindow *window)
{
    // As the edit header (layout B, D-040): Close on the left, the title in
    // the middle, the main button on the right. The crop step has its own:
    // the title and zoom, then Cancel beside Done.
    m_bar = new PaneroModeBar(i18n("Print"), QStringLiteral("imagePrintBar"), window);
    auto *close = new QAction(PaneroToolIcons::icon(QStringLiteral("window-close")), i18n("Close"), this);
    close->setToolTip(i18n("Leave (Esc); the photos and crops stay until the viewer closes"));
    m_bar->addFixed(close);
    m_bar->addStretch();
    m_title = m_bar->addTitle();
    m_bar->addStretch();
    m_goAction = new QAction(PaneroToolIcons::icon(QStringLiteral("document-print")), i18n("Print…"), this);
    m_goButton = m_bar->addPrimary(m_goAction);
    connect(close, &QAction::triggered, this, &PaneroPrintMode::leaveRequested);
    connect(m_goAction, &QAction::triggered, this, [this]() { output({}); });

    m_cropBar = new PaneroModeBar(i18n("Crop for Printing"), QStringLiteral("imagePrintCropBar"), window);
    auto *cancel = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    cancel->setToolTip(i18n("Leave the crop as it was (Esc)"));
    m_cropBar->addStretch();
    m_cropTitle = m_cropBar->addTitle();
    m_cropBar->addStretch();
    const auto zoomButton = [this](const QString &text, const QString &name) {
        auto *button = new QToolButton(m_cropBar);
        button->setText(text);
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setAutoRaise(true);
        button->setMinimumWidth(32);
        m_cropBar->addWidget(button);
        return button;
    };
    m_zoomOut = zoomButton(QStringLiteral("−"), i18n("Zoom out (Ctrl+wheel)"));
    m_zoomLabel = zoomButton(i18nc("@action zoom", "Fit"), i18n("Fit the photo in the window"));
    m_zoomLabel->setMinimumWidth(m_zoomLabel->fontMetrics().horizontalAdvance(QStringLiteral("1600%")) + 16);
    m_zoomIn = zoomButton(QStringLiteral("+"), i18n("Zoom in (Ctrl+wheel)"));
    m_cropBar->addGap();
    // Cancel beside the main button, as in every mode (D-066)
    m_cropBar->addFixed(cancel);
    auto *done = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-ok-apply")), i18n("Done"), this);
    done->setToolTip(i18n("Keep this crop for printing (Enter)"));
    m_doneButton = m_cropBar->addPrimary(done);
    connect(cancel, &QAction::triggered, this, &PaneroPrintMode::cancelCrop);
    connect(done, &QAction::triggered, this, &PaneroPrintMode::finishCrop);
    connect(m_zoomOut, &QToolButton::clicked, this, [this]() { m_cropCanvas->zoomBy(0.8); });
    connect(m_zoomIn, &QToolButton::clicked, this, [this]() { m_cropCanvas->zoomBy(1.25); });
    connect(m_zoomLabel, &QToolButton::clicked, m_cropCanvas, &PaneroImageCanvas::setFit);
}

QWidget *PaneroPrintMode::buildPanel()
{
    auto *page = new QWidget;
    m_sections = pageLayout(page);

    // Print to / Save to
    m_targetBox = new QWidget(page);
    auto *target = new QVBoxLayout(m_targetBox);
    target->setContentsMargins(0, 0, 0, 0);
    target->setSpacing(6);
    m_targetTitle = paneroSectionTitle(i18n("Print to"), m_targetBox);
    target->addWidget(m_targetTitle);
    m_target = new QComboBox(m_targetBox);
    PaneroPopupParts::styleField(m_target);
    m_target->setAccessibleName(i18n("Print to"));
    target->addWidget(m_target);
#ifdef Q_OS_WIN
    m_printerButton = linkButton(i18n("Printer Settings…"), i18n("The printer's own settings: quality, kind of paper, copies"), m_targetBox);
    m_printerButton->setObjectName(QStringLiteral("printPrinterSettings"));
    m_printerButton->hide();
    target->addWidget(m_printerButton, 0, Qt::AlignLeft);
    connect(m_printerButton, &QToolButton::clicked, this, &PaneroPrintMode::askPrinter);
#endif
    m_targetNote = new QLabel(m_targetBox);
    m_targetNote->setWordWrap(true);
    m_targetNote->setForegroundRole(QPalette::PlaceholderText);
    target->addWidget(m_targetNote);
    // DOC-4: the PDF's quality (only when saving a PDF)
    m_pdfQualityBox = new QWidget(m_targetBox);
    auto *quality = new QVBoxLayout(m_pdfQualityBox);
    quality->setContentsMargins(0, 4, 0, 0);
    quality->setSpacing(6);
    quality->addWidget(paneroSectionTitle(i18n("Quality"), m_pdfQualityBox));
    m_pdfQuality = new PaneroSegmented(m_pdfQualityBox);
    m_pdfQuality->setObjectName(QStringLiteral("printPdfQuality"));
    m_pdfQuality->addOption(i18n("Original"), i18n("The photos at 300 ppi, as printed"));
    m_pdfQuality->addOption(i18n("Smaller"), i18n("The photos at 150 ppi: a much smaller file, for e-mail"));
    m_pdfQuality->setCurrent(KConfigGroup(KSharedConfig::openConfig(), configGroup).readEntry("PDF Quality", 0));
    quality->addWidget(m_pdfQuality);
    // DOC-4 (C1 of the Phase 26 page): a PDF's pages may have an edge; printers keep none (D-052)
    // (Create PDF only: Print's "Save as PDF" is for printing elsewhere at the actual size)
    m_pdfMarginsTitle = paneroSectionTitle(i18n("Margins"), m_pdfQualityBox);
    quality->addWidget(m_pdfMarginsTitle);
    m_pdfMargins = new PaneroSegmented(m_pdfQualityBox);
    m_pdfMargins->setObjectName(QStringLiteral("printPdfMargins"));
    m_pdfMargins->addOption(i18nc("@item PDF page margins", "None"), i18n("The photos up to the page's edges"));
    m_pdfMargins->addOption(i18nc("@item PDF page margins", "Small"), i18n("A white edge of 1 cm around the photos"));
    m_pdfMargins->setCurrent(KConfigGroup(KSharedConfig::openConfig(), configGroup).readEntry("PDF Margins", 0));
    quality->addWidget(m_pdfMargins);
    target->addWidget(m_pdfQualityBox);
    m_pdfQualityBox->hide();
    connect(m_pdfQuality, &PaneroSegmented::currentChanged, this, [this](int index) {
        KConfigGroup group(KSharedConfig::openConfig(), configGroup);
        group.writeEntry("PDF Quality", index);
        trace(QStringLiteral("pdf quality %1").arg(index == 1 ? QStringLiteral("smaller") : QStringLiteral("original")));
    });
    connect(m_pdfMargins, &PaneroSegmented::currentChanged, this, [this](int index) {
        KConfigGroup group(KSharedConfig::openConfig(), configGroup);
        group.writeEntry("PDF Margins", index);
        trace(QStringLiteral("pdf margins %1").arg(index == 1 ? QStringLiteral("small") : QStringLiteral("none")));
        if (applyPdfMargins())
            relayout();
    });
    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (m_updating)
            return;
        m_rememberedTarget = m_target->currentData().toString();
        targetChanged();
    });

    // Paper / Sheet
    m_paperBox = new QWidget(page);
    auto *paper = new QVBoxLayout(m_paperBox);
    paper->setContentsMargins(0, 0, 0, 0);
    paper->setSpacing(6);
    m_paperTitle = paneroSectionTitle(i18n("Paper"), m_paperBox);
    paper->addWidget(m_paperTitle);
    m_paperGrid = new QGridLayout;
    m_paperGrid->setSpacing(6);
    paper->addLayout(m_paperGrid);
    m_morePapers = new PaneroChip(i18nc("@item paper", "More…"), m_paperBox);
    m_morePapers->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_morePapers->setToolTip(i18n("All papers"));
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
            refreshPanel();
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
        markChanged();
        trace(QStringLiteral("sheet orientation %1").arg(index == 1 ? QStringLiteral("landscape") : QStringLiteral("portrait")));
        relayout();
    });
    m_borderless = new QCheckBox(i18n("Borderless when a photo fills the paper"), m_paperBox);
    m_borderless->setToolTip(i18n("The printer then prints to the edges: it enlarges the photo slightly past them, so a thin strip "
                                  "is cut off. Photo paper is recommended."));
    paper->addWidget(m_borderless);
    connect(m_borderless, &QCheckBox::toggled, this, [this]() {
        if (m_updating)
            return;
        markChanged();
        relayout();
    });
    m_paperNote = new QLabel(m_paperBox);
    m_paperNote->setWordWrap(true);
    m_paperNote->setForegroundRole(QPalette::PlaceholderText);
    paper->addWidget(m_paperNote);

    // Arrange (Photo Sheet)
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
    auto *gapBox = paneroStepper(m_gap, m_arrangeBox);
    gapBox->setFixedWidth(130);
    gapRow->addWidget(gapBox);
    arrange->addLayout(gapRow);
    connect(m_gap, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double mm) {
        if (m_updating)
            return;
        m_layout.spacingMm = mm;
        m_layout.manual = false;
        markChanged();
        trace(QStringLiteral("gap %1").arg(mm));
        relayout();
    });
    m_guides = new QCheckBox(i18n("Cut guides"), m_arrangeBox);
    m_guides->setToolTip(i18n("Thin marks at the corners of each photo, where to cut"));
    auto *arrangeRow = new QHBoxLayout; // (one row: the panel fits a screen of 1000 pixels)
    arrangeRow->addWidget(m_guides, 1);
    arrange->addLayout(arrangeRow);
    connect(m_guides, &QCheckBox::toggled, this, [this](bool on) {
        if (m_updating)
            return;
        m_layout.cutGuides = on;
        markChanged();
        refreshPreviews();
        refresh();
    });
    m_arrange = new QPushButton(QIcon::fromTheme(QStringLiteral("view-grid")), i18n("Arrange Again"), m_arrangeBox);
    m_arrange->setToolTip(i18n("Place all photos again, on as few sheets as possible"));
    arrangeRow->addWidget(m_arrange);
    connect(m_arrange, &QPushButton::clicked, this, [this]() {
        m_layout.manual = false;
        m_layout.arrange();
        markChanged();
        trace(QStringLiteral("arranged"));
        m_sheet->layoutChanged();
        refresh();
    });

    // The photo: in Print all photos, in Photo Sheet the selected one.
    m_photoBox = new QWidget(page);
    auto *photo = new QVBoxLayout(m_photoBox);
    photo->setContentsMargins(0, 0, 0, 0);
    photo->setSpacing(6);
    m_photoTitle = paneroSectionTitle(i18n("Photo size"), m_photoBox);
    photo->addWidget(m_photoTitle);
    m_photoName = new QLabel(m_photoBox);
    m_photoName->setWordWrap(true);
    photo->addWidget(m_photoName);
    m_notOnSheet = new QLabel(m_photoBox);
    m_notOnSheet->setWordWrap(true);
    m_notOnSheet->setForegroundRole(QPalette::PlaceholderText);
    photo->addWidget(m_notOnSheet);
    m_addButton = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")), QString(), m_photoBox);
    photo->addWidget(m_addButton, 0, Qt::AlignLeft);
    connect(m_addButton, &QPushButton::clicked, this, [this]() {
        m_follow = false;
        include({m_currentPath});
    });
    m_photoControls = new QWidget(m_photoBox);
    m_photoLayout = new QVBoxLayout(m_photoControls);
    auto *controls = m_photoLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(6);
    photo->addWidget(m_photoControls);

    // The size chips, their detail and Custom's fields: one box, which the
    // crop step borrows (D-054). Fill the paper (Whole sheet) and the lab
    // sizes in the first row, then 3.5 × 4.5 and Custom.
    m_sizeBox = new QWidget(m_photoControls);
    auto *sizeLayout = new QVBoxLayout(m_sizeBox);
    sizeLayout->setContentsMargins(0, 0, 0, 0);
    sizeLayout->setSpacing(6);
    auto *chips = new QGridLayout;
    chips->setSpacing(6);
    QStringList keys{QStringLiteral("page")};
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        keys << preset.key;
    keys << QStringLiteral("custom");
    for (int index = 0; index < keys.size(); ++index) {
        const QString key = keys[index];
        auto *chip = new PaneroChip(sizeName(key, Kind::Print), m_sizeBox);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        for (const auto &preset : PaneroPrintSizes::photoSizes())
            if (preset.key == key)
                chip->setToolTip(preset.detail);
        if (key == QLatin1String("custom"))
            chip->setToolTip(i18n("Your own width and height"));
        // 0: page (two columns), 1–2 beside it; 3–6 in the second row.
        if (index == 0)
            chips->addWidget(chip, 0, 0, 1, 2);
        else if (index < 3)
            chips->addWidget(chip, 0, index + 1);
        else
            chips->addWidget(chip, 1, index - 3);
        m_sizeChips.append(chip);
        m_sizeKeys.append(key);
        connect(chip, &QToolButton::clicked, this, [this, key]() { chooseSize(key); });
    }
    sizeLayout->addLayout(chips);
    m_sizeDetail = new QLabel(m_sizeBox);
    m_sizeDetail->setForegroundRole(QPalette::PlaceholderText);
    m_sizeDetail->setWordWrap(true);
    sizeLayout->addWidget(m_sizeDetail);

    // Custom's fields are always shown, grayed until Custom is chosen; a
    // click on them chooses Custom (D-054).
    m_customRow = new QWidget(m_sizeBox);
    m_customRow->installEventFilter(this);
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
    PaneroPopupParts::styleField(m_unit);
    m_unit->addItem(i18nc("@item unit", "cm"), 10.0);
    m_unit->addItem(i18nc("@item unit", "mm"), 1.0);
    m_unit->addItem(i18nc("@item unit", "in"), mmPerInch);
    customRow->addWidget(m_customWidth, 1);
    m_customTimes = new QLabel(QStringLiteral("×"), m_customRow);
    customRow->addWidget(m_customTimes);
    customRow->addWidget(m_customHeight, 1);
    customRow->addWidget(m_unit);
    sizeLayout->addWidget(m_customRow);
    controls->addWidget(m_sizeBox);
    connect(m_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_updating)
            refreshPanel();
    });

    m_fit = new PaneroSegmented(m_photoControls);
    m_fit->addOption(i18n("Fill the frame"), i18n("No white edges; the photo is cropped to the frame"));
    m_fit->addOption(i18n("Whole photo"), i18n("Nothing is cut off; white edges where the shapes differ"));
    controls->addWidget(m_fit);
    connect(m_fit, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (!m_updating)
            setFit(index == 1);
    });

    auto *cropRow = new QHBoxLayout;
    m_cropButton = new QPushButton(QIcon::fromTheme(QStringLiteral("transform-crop")), i18n("Crop…"), m_photoControls);
    m_cropButton->setToolTip(i18n("Choose the part of the photo to print, straighten or turn it (C). The photo itself is not changed."));
    cropRow->addWidget(m_cropButton);
    m_cropState = new QLabel(m_photoControls);
    m_cropState->setWordWrap(true);
    m_cropState->setForegroundRole(QPalette::PlaceholderText);
    cropRow->addWidget(m_cropState, 1);
    controls->addLayout(cropRow);
    connect(m_cropButton, &QPushButton::clicked, this, &PaneroPrintMode::beginCrop);

    auto *copiesRow = new QHBoxLayout;
    m_copiesLabel = new QLabel(m_photoControls);
    copiesRow->addWidget(m_copiesLabel, 1);
    m_copies = new QSpinBox;
    m_copies->setRange(1, 99);
    m_copies->setAccessibleName(i18n("Copies"));
    auto *copiesBox = paneroStepper(m_copies, m_photoControls);
    copiesBox->setFixedWidth(120);
    m_copies->setKeyboardTracking(true); // Print right after typing prints that many
    copiesRow->addWidget(copiesBox);
    controls->addLayout(copiesRow);
    connect(m_copies, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int copies) {
        if (!m_updating)
            setCopies(copies);
    });

    m_quality = new QLabel(m_photoControls);
    m_quality->setWordWrap(true);
    m_quality->setContentsMargins(0, 4, 0, 0);
    controls->addWidget(m_quality);
    m_remove = linkButton(i18n("Remove from the Sheet"), i18n("Take this photo off the sheet (the photo itself stays; its crop is kept)"),
                          m_photoControls);
    controls->addWidget(m_remove, 0, Qt::AlignLeft);
    connect(m_remove, &QToolButton::clicked, this, [this]() { toggle(m_currentPath); });

    m_sheetLink = linkButton(i18n("Several photos or sizes on one sheet: Photo Sheet…"),
                             i18n("Arrange photos of any sizes on sheets, for printing or for a photo kiosk (Ctrl+Shift+P)"), page);
    connect(m_sheetLink, &QToolButton::clicked, this, [this]() {
        QStringList paths;
        for (const auto &item : qAsConst(m_layout.items))
            paths << item.path;
        begin(Kind::Sheet, paths, m_currentPath);
        Q_EMIT includedChanged();
    });

    for (QWidget *section : {m_targetBox, m_paperBox, m_arrangeBox, m_photoBox, static_cast<QWidget *>(m_sheetLink)})
        m_sections->addWidget(section);
    m_sections->addStretch();
    return page;
}

QWidget *PaneroPrintMode::buildCropPanel()
{
    auto *page = new QWidget;
    auto *layout = pageLayout(page);
    m_cropLayout = layout;
    // The size chips of the main panel come here during the step (D-054).
    layout->addWidget(paneroSectionTitle(i18n("Size"), page));
    m_cropFrameInfo = new QLabel(page);
    m_cropFrameInfo->setWordWrap(true);
    layout->addWidget(m_cropFrameInfo);
    m_cropOrientation = new PaneroSegmented(page);
    m_cropOrientation->addOption(i18n("Portrait"));
    m_cropOrientation->addOption(i18n("Landscape"));
    layout->addWidget(m_cropOrientation);
    connect(m_cropOrientation, &PaneroSegmented::currentChanged, this, [this](int index) {
        PaneroPrintItem *item = m_layout.item(m_cropItem);
        if (m_updating || !item)
            return;
        item->landscape = index == 1;
        m_straightenBase = QRectF();
        trace(QStringLiteral("crop orientation %1").arg(item->landscape ? QStringLiteral("landscape") : QStringLiteral("portrait")));
        updateCropFrame();
        refreshCropPanel();
    });

    // The same tools as Edit › Crop (D-053 S3: one crop).
    m_cropTools = new PaneroCropTools(page);
    layout->addWidget(m_cropTools);
    connect(m_cropTools, &PaneroCropTools::angleChanged, this, [this](int value, bool committed) {
        PaneroPrintItem *item = m_layout.item(m_cropItem);
        if (m_updating || !item || item->pixels.isEmpty())
            return;
        // The photo turns under the frame; the frame shrinks only as much as
        // needed to stay on the photo and keeps its centre and proportions.
        if (m_straightenBase.isEmpty())
            m_straightenBase = item->crop();
        item->straighten = value;
        item->userCrop = PaneroImageOps::fitInside(item->orientedPixels(), value, m_straightenBase);
        m_straightening = !committed;
        updateCropFrame();
        refreshCropPanel();
        if (committed)
            trace(QStringLiteral("crop angle %1").arg(value));
    });
    connect(m_cropTools, &PaneroCropTools::rotateRequested, this, [this](int step) {
        PaneroPrintItem *item = m_layout.item(m_cropItem);
        if (!item || item->pixels.isEmpty())
            return;
        const PaneroEditRecipe turned = PaneroImageOps::turned(item->recipe(), step);
        item->turns = turned.turns;
        item->flipHorizontal = turned.flipHorizontal;
        item->flipVertical = turned.flipVertical;
        item->userCrop = turned.crop;
        // The frame turns with the photo.
        item->landscape = !item->landscape;
        m_straightenBase = QRectF();
        trace(QStringLiteral("crop turned %1").arg(item->turns));
        showCropImage();
        refreshCropPanel();
    });
    connect(m_cropTools, &PaneroCropTools::flipRequested, this, [this](bool horizontal) {
        PaneroPrintItem *item = m_layout.item(m_cropItem);
        if (!item || item->pixels.isEmpty())
            return;
        const PaneroEditRecipe flipped = PaneroImageOps::flipped(item->recipe(), horizontal);
        item->flipHorizontal = flipped.flipHorizontal;
        item->flipVertical = flipped.flipVertical;
        item->straighten = flipped.straighten;
        item->userCrop = flipped.crop;
        m_straightenBase = QRectF();
        trace(QStringLiteral("crop flipped %1").arg(horizontal ? QStringLiteral("horizontal") : QStringLiteral("vertical")));
        showCropImage();
        refreshCropPanel();
    });
    connect(m_cropTools, &PaneroCropTools::gridToggled, this, [this]() { updateCropFrame(); });

    auto *reset = new QPushButton(i18n("Reset"), page);
    paneroFlatTextButton(reset);
    reset->setToolTip(i18n("The whole photo again, centered, level and unturned"));
    layout->addWidget(reset, 0, Qt::AlignLeft);
    connect(reset, &QPushButton::clicked, this, [this]() {
        PaneroPrintItem *item = m_layout.item(m_cropItem);
        if (!item)
            return;
        item->turns = 0;
        item->flipHorizontal = false;
        item->flipVertical = false;
        item->straighten = 0;
        item->userCrop = QRectF();
        if (!item->pixels.isEmpty() && item->sizeKey != QLatin1String("custom"))
            item->landscape = item->pixels.width() > item->pixels.height();
        m_straightenBase = QRectF();
        trace(QStringLiteral("crop reset"));
        showCropImage();
        refreshCropPanel();
    });

    m_cropQuality = new QLabel(page);
    m_cropQuality->setWordWrap(true);
    m_cropQuality->setContentsMargins(0, 8, 0, 0);
    layout->addWidget(m_cropQuality);
    m_cropNote = new QLabel(page);
    m_cropNote->setWordWrap(true);
    m_cropNote->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(m_cropNote);
    auto *hint = new QLabel(i18n("Drag the frame or its handles; Ctrl+wheel zooms. Enter or a double-click in the frame keeps the crop."),
                            page);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    layout->addStretch();
    return page;
}

void PaneroPrintMode::arrangeSections()
{
    // Print: where, paper, the photos' size, the way to Photo Sheet.
    // Photo Sheet: where, the sheet, arranging, then the selected photo.
    const QList<QWidget *> order = m_kind == Kind::Print
        ? QList<QWidget *>{m_targetBox, m_paperBox, m_photoBox, m_sheetLink, m_arrangeBox}
        : QList<QWidget *>{m_targetBox, m_paperBox, m_arrangeBox, m_photoBox, m_sheetLink};
    for (QWidget *section : order)
        m_sections->removeWidget(section);
    for (int i = 0; i < order.size(); ++i)
        m_sections->insertWidget(i, order[i], 0, order[i] == m_sheetLink ? Qt::AlignLeft : Qt::Alignment());
}

void PaneroPrintMode::setPaperChips()
{
    for (PaneroChip *chip : qAsConst(m_paperChips))
        delete chip;
    m_paperChips.clear();
    m_paperChipSizes.clear();
    m_paperGrid->removeWidget(m_morePapers);
    const QSizeF a4(210, 297), a5(148, 210), letter(215.9, 279.4);
    const QSizeF p10x15(4 * mmPerInch, 6 * mmPerInch), p13x18(5 * mmPerInch, 7 * mmPerInch), p15x20(6 * mmPerInch, 8 * mmPerInch);
    const QList<QPair<QString, QSizeF>> common = m_kind == Kind::Print
        ? QList<QPair<QString, QSizeF>>{{i18nc("@item paper", "A4"), a4},
                                        {i18nc("@item paper", "10 × 15"), p10x15},
                                        {i18nc("@item paper", "13 × 18"), p13x18},
                                        {i18nc("@item paper", "Letter"), letter},
                                        {i18nc("@item paper", "A5"), a5}}
        : QList<QPair<QString, QSizeF>>{{i18nc("@item paper", "10 × 15"), p10x15},
                                        {i18nc("@item paper", "13 × 18"), p13x18},
                                        {i18nc("@item paper", "15 × 20"), p15x20},
                                        {i18nc("@item paper", "A4"), a4}};
    for (int i = 0; i < common.size(); ++i) {
        auto *chip = new PaneroChip(common[i].first, m_paperBox);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        chip->setToolTip(PaneroPrintSizes::label(common[i].second));
        m_paperGrid->addWidget(chip, i / 3, i % 3);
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
                refreshPanel();
        });
    }
    m_paperGrid->addWidget(m_morePapers, common.size() / 3, common.size() % 3);
}

void PaneroPrintMode::loadSettings()
{
    const KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    m_updating = true;
    m_layout.marginMm = 0;
    if (m_kind == Kind::Print) {
        m_rememberedTarget = group.readEntry("Target", QString());
        m_rememberedPaper = group.readEntry("Paper", QStringLiteral("A4"));
        const QString size = group.readEntry("Size", QStringLiteral("page"));
        m_printSize = validSize(size) ? size : QStringLiteral("page");
        m_printFit = group.readEntry("Fit", false);
        m_printCustomMm = QSizeF(group.readEntry("Custom Width", 100.0), group.readEntry("Custom Height", 150.0));
        m_printCopies = 1;
        m_borderless->setChecked(group.readEntry("Auto Borderless", true));
        // Each photo on its own paper; copies of a small size share one
        // (D-053 S2), touching, with cut guides.
        m_layout.separatePhotos = true;
        m_layout.spacingMm = 0;
        m_layout.cutGuides = true;
    } else {
        m_rememberedTarget = group.readEntry("Sheet Target", QStringLiteral("sheets"));
        m_rememberedPaper = group.readEntry("Sheet Paper", QStringLiteral("4x6"));
        m_layout.landscapePaper = group.readEntry("Sheet Landscape", true);
        const QString size = group.readEntry("Sheet Size", QStringLiteral("10x15"));
        m_sheetSize = validSize(size) ? size : QStringLiteral("10x15");
        m_layout.separatePhotos = false;
        m_layout.spacingMm = group.readEntry("Gap", 0.0);
        m_layout.cutGuides = group.readEntry("Cut Guides", true);
        m_borderless->setChecked(group.readEntry("Auto Borderless", true));
        m_paperOrientation->setCurrent(m_layout.landscapePaper ? 1 : 0);
        m_gap->setValue(m_layout.spacingMm);
        m_guides->setChecked(m_layout.cutGuides);
    }
    m_updating = false;
}

void PaneroPrintMode::saveSettings()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    const QString target = m_target->currentData().toString();
    if (m_kind == Kind::Print) {
        // Create PDF… leaves Print's printer as it was
        if (!target.isEmpty() && !(m_pdfStart && target == QLatin1String("pdf")))
            group.writeEntry("Target", target);
        group.writeEntry("Paper", m_paperKey);
        group.writeEntry("Size", m_printSize);
        group.writeEntry("Fit", m_printFit);
        group.writeEntry("Custom Width", m_printCustomMm.width());
        group.writeEntry("Custom Height", m_printCustomMm.height());
    } else {
        if (!target.isEmpty())
            group.writeEntry("Sheet Target", target);
        group.writeEntry("Sheet Paper", m_paperKey);
        group.writeEntry("Sheet Landscape", m_layout.landscapePaper);
        group.writeEntry("Sheet Size", m_sheetSize);
        group.writeEntry("Gap", m_layout.spacingMm);
        group.writeEntry("Cut Guides", m_layout.cutGuides);
    }
    group.writeEntry("Auto Borderless", m_borderless->isChecked());
    group.sync();
}

void PaneroPrintMode::loadPrinters()
{
    if (m_printersLoading)
        return;
    m_printersLoading = true;
    // In the background: CUPS can take a moment.
    auto *watcher = new QFutureWatcher<PrinterList>(this);
    connect(watcher, &QFutureWatcher<PrinterList>::finished, this, [this, watcher]() {
        const PrinterList list = watcher->result();
        watcher->deleteLater();
        m_printersLoading = false;
        trace(QStringLiteral("printers %1").arg(list.names.size()));
        QStringList printers;
        for (const QString &name : list.names)
            printers << QStringLiteral("printer:") + name;
        if (printers == m_printers && list.labels == m_printerLabels)
            return; // the list is as it was
        m_printers = printers;
        m_printerLabels = list.labels;
        fillTargets();
        targetChanged();
    });
    watcher->setFuture(QtConcurrent::run(&readPrinters));
}

void PaneroPrintMode::fillTargets()
{
    m_updating = true;
    m_target->clear();
    const auto addPrinters = [this]() {
        for (int i = 0; i < m_printers.size(); ++i)
            m_target->addItem(QIcon::fromTheme(QStringLiteral("printer")), m_printerLabels[i], m_printers[i]);
        if (!m_printers.isEmpty())
            m_target->insertSeparator(m_target->count());
    };
    const auto addPdf = [this]() {
        m_target->addItem(QIcon::fromTheme(QStringLiteral("application-pdf")), i18n("Save as PDF"), QStringLiteral("pdf"));
    };
    if (m_kind == Kind::Print) {
        addPrinters();
        addPdf();
        m_target->addItem(QIcon::fromTheme(QStringLiteral("image-jpeg")), i18n("JPEG Files for a Photo Lab"), QStringLiteral("images"));
        // D-058 J1: the photos on the chosen paper, as JPEG files.
        m_target->addItem(QIcon::fromTheme(QStringLiteral("image-jpeg")), i18n("Sheets as JPEG Files"), QStringLiteral("sheets"));
    } else {
        // D-053: sheets as JPEG files for a photo kiosk (dm, BIPA, …) first.
        m_target->addItem(QIcon::fromTheme(QStringLiteral("image-jpeg")), i18n("Sheets as JPEG Files"), QStringLiteral("sheets"));
        m_target->insertSeparator(m_target->count());
        addPrinters();
        addPdf();
    }
    int index = m_target->findData(m_rememberedTarget);
    if (index < 0)
        index = 0;
    m_target->setCurrentIndex(index);
    m_updating = false;
}

void PaneroPrintMode::begin(Kind kind, const QStringList &include, const QString &current, bool pdf)
{
    if (m_cropItem)
        finishCrop();
    const bool switched = !m_begun || kind != m_kind;
    if (m_begun && switched)
        saveSettings();
    m_leftOut.clear();
    // Print starts again with the photos asked for; Photo Sheet keeps its
    // photos. The crops are kept either way (m_memory).
    if (switched || kind == Kind::Print) {
        while (!m_layout.items.isEmpty())
            removeItem(m_layout.items.first().id);
        m_layout.placements.clear();
    }
    m_begun = true;
    m_kind = kind;
    m_active = true;
    if (switched) {
        loadSettings();
        setPaperChips();
        arrangeSections();
    }
    m_currentPath = current;
    m_follow = kind == Kind::Print && include.size() <= 1;
    // A sheet with photos is work to save; a print only after a change.
    m_unsaved = kind == Kind::Sheet;
    m_layout.manual = false;
    addItems(include);
    loadPrinters();
    // Create PDF… (DOC-4): Print with "Save as PDF", each photo on its own page.
    // The target stays "pdf" while it lasts (the printers, read later, fill the
    // list again); Print… afterwards starts with its own target, which
    // saveSettings() leaves as it was.
    const bool wasPdf = m_pdfStart;
    m_pdfStart = pdf && kind == Kind::Print;
    if (m_pdfStart)
        m_rememberedTarget = QStringLiteral("pdf");
    else if (wasPdf && kind == Kind::Print && !switched)
        m_rememberedTarget = KConfigGroup(KSharedConfig::openConfig(), configGroup).readEntry("Target", QString());
    fillTargets();
    m_title->setText(kind == Kind::Print ? i18n("Print") : i18n("Photo Sheet"));
    m_dock->setWindowTitle(m_title->text());
    m_views->setCurrentWidget(m_sheet);
    m_panels->setCurrentIndex(0);
    m_cropBar->hide();
    m_bar->show();
    m_dock->show();
    m_sheet->setEmptyText(i18n("Add photos with + in the strip below."));
    trace(QStringLiteral("mode on kind=%1 photos=%2")
              .arg(m_pdfStart ? QStringLiteral("pdf") : kind == Kind::Print ? QStringLiteral("print") : QStringLiteral("sheet"))
              .arg(m_layout.items.size()));
    targetChanged();
    m_sheet->selectItem(itemFor(m_currentPath));
    m_sheet->setFocus();
}

void PaneroPrintMode::end()
{
    if (!m_active)
        return;
    if (m_cropItem)
        finishCrop();
    m_active = false;
    saveSettings();
    m_bar->hide();
    m_cropBar->hide();
    m_dock->hide();
    trace(QStringLiteral("mode off"));
}

void PaneroPrintMode::cancelWork()
{
    m_cancel.storeRelease(1);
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

PaneroPrintItem *PaneroPrintMode::shownItem()
{
    if (PaneroPrintItem *item = currentItem())
        return item;
    if (m_kind == Kind::Print && !m_layout.items.isEmpty())
        return &m_layout.items.first();
    return nullptr;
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

QSet<QString> PaneroPrintMode::cropped() const
{
    QSet<QString> paths;
    for (const auto &item : m_layout.items)
        if (item.cropped)
            paths.insert(item.path);
    return paths;
}

void PaneroPrintMode::remember(const PaneroPrintItem &item)
{
    m_memory.insert(item.path, item);
}

void PaneroPrintMode::addItems(const QStringList &paths)
{
    for (const QString &path : paths) {
        // By name only: no file access here (cloud and network folders, D-018).
        if (path.isEmpty() || itemFor(path) || !PaneroImageDecoder::supportsPath(path))
            continue;
        const QString key = m_kind == Kind::Print ? m_printSize : m_sheetSize;
        QSizeF mm = presetMm(key);
        if (key == QLatin1String("custom"))
            mm = portrait(m_kind == Kind::Print ? m_printCustomMm : QSizeF(100, 150));
        const int id = m_layout.addItem(path, QSize(), key, mm.isEmpty() ? QSizeF(101.6, 152.4) : mm);
        PaneroPrintItem *item = m_layout.item(id);
        if (m_pixels.contains(path)) {
            // Read before: its size is known.
            item->pixels = m_pixels.value(path);
            item->landscape = item->pixels.width() > item->pixels.height();
        }
        if (key == QLatin1String("custom") && m_kind == Kind::Print && m_printCustomMm.width() != m_printCustomMm.height())
            item->landscape = m_printCustomMm.width() > m_printCustomMm.height();
        if (m_memory.contains(path)) {
            // Taken out before: its crop comes back, on a sheet its size too.
            const PaneroPrintItem kept = m_memory.take(path);
            item->turns = kept.turns;
            item->flipHorizontal = kept.flipHorizontal;
            item->flipVertical = kept.flipVertical;
            item->straighten = kept.straighten;
            item->userCrop = kept.userCrop;
            item->cropped = kept.cropped;
            if (!kept.pixels.isEmpty())
                item->pixels = kept.pixels;
            if (kept.cropped || kept.turns % 2)
                item->landscape = kept.landscape;
            if (m_kind == Kind::Sheet) {
                item->sizeKey = kept.sizeKey;
                item->sizeMm = kept.sizeMm;
                item->landscape = kept.landscape;
                item->fit = kept.fit;
                item->copies = kept.copies;
            }
        }
        if (m_kind == Kind::Print) {
            item->fit = m_printFit;
            item->copies = m_printCopies;
        }
        if (m_small.contains(path))
            refreshPreviews();
        requestPreview(path, false);
        trace(QStringLiteral("included %1").arg(item->name));
    }
}

void PaneroPrintMode::removeItem(int id)
{
    const PaneroPrintItem *item = m_layout.item(id);
    if (!item)
        return;
    remember(*item);
    if (m_small.size() > manyPhotos)
        m_small.remove(item->path); // read again when it comes back
    m_layout.removeItem(id);
    m_previewKeys.remove(id);
    m_sheet->setPreviewImage(id, QImage());
}

void PaneroPrintMode::include(const QStringList &paths)
{
    if (m_busy || !m_active)
        return;
    const int before = m_layout.items.size();
    // Added by hand: Print no longer follows the photo shown.
    if (m_kind == Kind::Print && !(paths.size() == 1 && m_layout.items.isEmpty()))
        m_follow = false;
    addItems(paths);
    if (m_layout.items.size() == before)
        return;
    // D-053: every change of the photos arranges the sheets again.
    m_layout.manual = false;
    if (!m_follow)
        markChanged();
    trace(QStringLiteral("photos=%1").arg(m_layout.items.size()));
    relayout();
    m_sheet->selectItem(itemFor(m_currentPath));
    Q_EMIT includedChanged();
}

void PaneroPrintMode::toggle(const QString &path)
{
    if (m_busy || !m_active)
        return;
    if (m_cropItem)
        finishCrop();
    const int id = itemFor(path);
    if (!id) {
        m_follow = false;
        include({path});
        return;
    }
    m_follow = false;
    removeItem(id);
    m_layout.manual = false;
    markChanged();
    trace(QStringLiteral("removed photos=%1").arg(m_layout.items.size()));
    relayout();
    Q_EMIT includedChanged();
}

void PaneroPrintMode::requestPreview(const QString &path, bool large)
{
    const QString key = (large ? QStringLiteral("L:") : QStringLiteral("S:")) + path;
    if (m_loading.contains(key) || (large ? m_large.contains(path) : m_small.contains(path)))
        return;
    m_loading.insert(key);
    auto *watcher = new QFutureWatcher<PaneroPrintRender::Photo>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, path, key, large]() {
        PaneroPrintRender::Photo photo = watcher->result();
        watcher->deleteLater();
        m_loading.remove(key);
        const int id = itemFor(path);
        if (photo.image.isNull()) {
            if (id && !large) {
                if (m_cropItem == id)
                    cancelCrop();
                removeItem(id);
                m_memory.remove(path);
                leftOut(path, photo.error);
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
        PaneroPrintItem *item = id ? m_layout.item(id) : nullptr;
        if (item && item->pixels.isEmpty()) {
            item->pixels = photo.pixels;
            if (!(item->sizeKey == QLatin1String("custom") && m_kind == Kind::Print))
                item->landscape = photo.pixels.width() > photo.pixels.height();
            m_layout.manual = false;
            trace(QStringLiteral("read %1 %2x%3").arg(item->name).arg(photo.pixels.width()).arg(photo.pixels.height()));
            relayout();
        } else if (!large) {
            refreshPreviews();
            refresh();
        }
        if (m_cropItem && id == m_cropItem)
            showCropImage();
    });
    const int side = large ? largeSide : m_layout.items.size() > manyPhotos ? smallSideOfMany : smallSide;
    watcher->setFuture(QtConcurrent::run([path, side]() {
        return PaneroPrintRender::load(path, QSize(side, side));
    }));
}

void PaneroPrintMode::refreshPreviews()
{
    // The sheets show each photo as it prints: turned, straightened and cut
    // to its frame. Cut again only when that changed.
    QSet<int> ids;
    for (const auto &item : qAsConst(m_layout.items)) {
        ids.insert(item.id);
        const QImage small = m_small.value(item.path);
        if (small.isNull() || item.pixels.isEmpty())
            continue;
        const QRectF crop = item.crop();
        const QSizeF frame = item.frameMm();
        const QString key = QStringLiteral("%1/%2/%3/%4/%5,%6,%7,%8/%9/%10x%11")
                                .arg(item.turns)
                                .arg(item.flipHorizontal)
                                .arg(item.flipVertical)
                                .arg(item.straighten)
                                .arg(crop.x(), 0, 'f', 4)
                                .arg(crop.y(), 0, 'f', 4)
                                .arg(crop.width(), 0, 'f', 4)
                                .arg(crop.height(), 0, 'f', 4)
                                .arg(item.fit)
                                .arg(frame.width(), 0, 'f', 1)
                                .arg(frame.height(), 0, 'f', 1);
        if (m_previewKeys.value(item.id) == key)
            continue;
        m_previewKeys.insert(item.id, key);
        m_sheet->setPreviewImage(item.id, PaneroPrintRender::cut(small, item, PaneroPrintLayout::outputPpi));
    }
    const QList<int> shown = m_previewKeys.keys();
    for (int id : shown) {
        if (!ids.contains(id)) {
            m_previewKeys.remove(id);
            m_sheet->setPreviewImage(id, QImage());
        }
    }
}

void PaneroPrintMode::showPhoto(const QString &path)
{
    if (path == m_currentPath || !m_active)
        return;
    // Another photo chosen in the crop step: this crop is kept, the next
    // photo's crop opens.
    const bool wasCropping = m_cropItem != 0;
    if (wasCropping)
        finishCrop();
    m_currentPath = path;
    if (m_follow && m_kind == Kind::Print && !m_busy && PaneroImageDecoder::supportsPath(path)) {
        // One photo, nothing added by hand: the print follows the photo shown.
        while (!m_layout.items.isEmpty())
            removeItem(m_layout.items.first().id);
        addItems({path});
        m_layout.manual = false;
        relayout();
        Q_EMIT includedChanged();
    }
    trace(QStringLiteral("photo %1 in-print=%2").arg(QFileInfo(path).fileName()).arg(isIncluded(path)));
    if (wasCropping) {
        beginCrop();
        return;
    }
    m_sheet->selectItem(itemFor(path));
    refresh();
}

void PaneroPrintMode::setSize(PaneroPrintItem &item, const QString &key, const QSizeF &customMm)
{
    item.sizeKey = key;
    if (key == QLatin1String("custom")) {
        item.sizeMm = portrait(customMm);
        if (customMm.width() != customMm.height())
            item.landscape = customMm.width() > customMm.height();
    } else if (key != QLatin1String("page")) {
        item.sizeMm = presetMm(key);
    }
}

void PaneroPrintMode::chooseSize(const QString &key)
{
    if (m_kind == Kind::Print) {
        m_printSize = key;
        for (auto &item : m_layout.items)
            setSize(item, key, m_printCustomMm);
    } else {
        PaneroPrintItem *item = currentItem();
        if (!item)
            return;
        // Custom starts from the frame it has.
        setSize(*item, key, item->frameMm());
        m_sheetSize = key;
    }
    m_layout.manual = false;
    markChanged();
    trace(QStringLiteral("size %1").arg(key));
    relayout();
    if (m_cropItem) {
        // The frame takes the new shape at once (D-054).
        m_straightenBase = QRectF();
        updateCropFrame();
        refreshCropPanel();
    }
}

void PaneroPrintMode::applyCustomSize()
{
    const double unit = m_unit->currentData().toDouble();
    const QSizeF mm(m_customWidth->value() * unit, m_customHeight->value() * unit);
    if (mm.isEmpty())
        return;
    if (m_kind == Kind::Print) {
        m_printCustomMm = mm;
        for (auto &item : m_layout.items)
            if (item.sizeKey == QLatin1String("custom"))
                setSize(item, QStringLiteral("custom"), mm);
    } else {
        PaneroPrintItem *item = currentItem();
        if (!item || item->sizeKey != QLatin1String("custom"))
            return;
        setSize(*item, QStringLiteral("custom"), mm);
    }
    m_layout.manual = false;
    markChanged();
    trace(QStringLiteral("custom %1x%2").arg(mm.width(), 0, 'f', 1).arg(mm.height(), 0, 'f', 1));
    relayout();
    if (m_cropItem) {
        m_straightenBase = QRectF();
        updateCropFrame();
        refreshCropPanel();
    }
}

void PaneroPrintMode::setFit(bool fit)
{
    if (m_kind == Kind::Print) {
        m_printFit = fit;
        for (auto &item : m_layout.items)
            item.fit = fit;
    } else if (PaneroPrintItem *item = currentItem()) {
        item->fit = fit;
    }
    markChanged();
    trace(QStringLiteral("fit %1").arg(fit));
    relayout();
}

void PaneroPrintMode::setCopies(int copies)
{
    if (m_kind == Kind::Print) {
        m_printCopies = copies;
        for (auto &item : m_layout.items)
            item.copies = copies;
    } else if (PaneroPrintItem *item = currentItem()) {
        item->copies = copies;
    }
    m_layout.manual = false;
    markChanged();
    trace(QStringLiteral("copies %1").arg(copies));
    relayout();
    Q_EMIT includedChanged();
}

PaneroPrintMode::Target PaneroPrintMode::target() const
{
    Target t;
    const QString data = m_target->currentData().toString();
    t.pdf = data == QLatin1String("pdf");
    t.images = data == QLatin1String("images");
    t.sheets = data == QLatin1String("sheets");
    if (data.startsWith(QLatin1String("printer:")))
        t.printer = data.mid(8);
    return t;
}

void PaneroPrintMode::targetChanged()
{
    if (!m_active)
        return;
    const Target t = target();
    const QString fallback = m_kind == Kind::Print ? QStringLiteral("A4") : QStringLiteral("4x6");
    if (t.printer.isEmpty()) {
        setPapers(PaneroPrintSizes::papers(), fallback);
    } else if (m_printerPapers.contains(t.printer)) {
        setPapers(m_printerPapers.value(t.printer), QString());
    } else {
        m_paperBox->setEnabled(false);
        const QString printer = t.printer;
        auto *watcher = new QFutureWatcher<PaperList>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, printer, fallback]() {
            const auto result = watcher->result();
            watcher->deleteLater();
            m_printerPapers.insert(printer, result.papers);
#ifdef Q_OS_WIN
            m_printerSettings.insert(printer, result.settings);
#endif
            m_paperBox->setEnabled(true);
            if (m_active && target().printer == printer)
                setPapers(result.papers.isEmpty() ? PaneroPrintSizes::papers() : result.papers, result.papers.isEmpty() ? fallback : result.defaultKey);
        });
        watcher->setFuture(QtConcurrent::run([printer]() { return printerPapers(printer); }));
    }
#ifdef Q_OS_WIN
    const QString print = i18n("Print"); // no dialog comes: the printer's settings have their button
    m_printerButton->setVisible(!t.printer.isEmpty());
#else
    const QString print = i18n("Print…");
#endif
    m_goAction->setText(t.pdf ? i18n("Save PDF…") : (t.images || t.sheets ? i18n("Save JPEG…") : print));
    m_goAction->setToolTip(t.pdf      ? i18n("Save the sheets as a PDF (Ctrl+P)")
                               : t.images ? i18n("Save each photo as a JPEG at its print size, for a photo lab (Ctrl+P)")
                               : t.sheets ? i18n("Save each sheet as a JPEG, for a photo kiosk (Ctrl+P)")
                                          : i18n("Print (Ctrl+P)"));
    m_goButton->applyStyle(Qt::ToolButtonTextOnly);
    QString note;
    if (t.images)
        note = i18n("Each photo as a JPEG at its exact print size and 300 ppi: upload them and order that size.");
    else if (t.sheets && m_kind == Kind::Print)
        note = i18n("Each sheet as a JPEG at the paper's size and 300 ppi, the photos on it at their print size.");
    else if (t.sheets)
        note = i18n("Each sheet as a JPEG at the sheet's size and 300 ppi, without an edge: print them at a photo kiosk or "
                    "lab in that size (10 × 15 sheet: order 10 × 15).");
    m_targetNote->setText(note);
    m_targetNote->setVisible(!note.isEmpty());
#ifdef Q_OS_WIN
    showPrinterCopies();
#endif
    m_pdfQualityBox->setVisible(t.pdf);
    m_pdfMarginsTitle->setVisible(m_pdfStart);
    m_pdfMargins->setVisible(m_pdfStart);
    if (applyPdfMargins())
        relayout();
    if (m_kind == Kind::Print)
        m_title->setText(m_pdfStart && t.pdf ? i18n("Create PDF") : i18n("Print"));
    m_dock->setWindowTitle(m_title->text());
    trace(QStringLiteral("title %1").arg(m_title->text()));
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
    markChanged();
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
    // Print: the paper turns with the (first) photo.
    if (m_kind == Kind::Print && !m_layout.items.isEmpty())
        m_layout.landscapePaper = m_layout.items.first().landscape;
    const Target t = target();
    const QString twin = t.printer.isEmpty() ? QString() : borderlessTwin(paper);
    // D-052 R5: a photo meant to fill the paper (Fill the paper, or larger
    // than what the printer reaches but not than the paper) prints
    // borderless when it can.
    bool fills = false;
    const QSizeF area = m_layout.printableMm().size();
    const QSizeF sheet = m_layout.paperMm();
    for (const auto &item : qAsConst(m_layout.items))
        fills = fills || item.sizeKey == QLatin1String("page") || (!fitsIn(item.frameMm(), area) && fitsIn(item.frameMm(), sheet));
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
    if (t.images) {
        // D-058 J1: no paper; say so, with the file's size.
        const QSizeF mm = m_layout.items.isEmpty() ? QSizeF(101.6, 152.4) : m_layout.items.first().frameMm();
        const auto pixels = [](double v) {
            return int(std::lround(v / 25.4 * PaneroPrintLayout::outputPpi));
        };
        note = i18n("No paper: each photo is saved as its own file at its print size (%1 → %2 × %3 pixels).",
                    PaneroPrintSizes::label(mm), pixels(mm.width()), pixels(mm.height()));
    } else if (t.pdf)
        note = i18n("The PDF has the exact paper size. Print it at 100 % (actual size), not “Fit to page”.");
    else if (t.printer.isEmpty())
        note = QString();
    else if (borderless)
        note = i18n("Borderless: the photo fills the paper. The printer enlarges it slightly past the edges, so a thin strip is cut "
                    "off. Use photo paper.");
    else if (twin.isEmpty() && fills)
        note = i18n("This printer cannot print borderless on this paper; it leaves its edge white.");
    else if (minimum > 0.05)
        note = i18n("The printer cannot print near the edges of the paper (shaded, up to %1 mm).",
                    QLocale().toString(std::ceil(minimum * 10) / 10, 'f', 1));
    m_paperNote->setText(note);
    m_paperNote->setVisible(!note.isEmpty());
    if (!note.isEmpty())
        trace(QStringLiteral("paper note %1").arg(note));
    trace(QStringLiteral("paper %1 borderless=%2 landscape=%3").arg(m_layout.paper.key).arg(m_layout.paper.borderless).arg(m_layout.landscapePaper));
}

bool PaneroPrintMode::applyPdfMargins()
{
    const double margin = m_pdfStart && target().pdf && m_pdfMargins->current() == 1 ? pdfSmallMarginMm : 0;
    if (qFuzzyCompare(m_layout.marginMm + 1, margin + 1))
        return false;
    m_layout.marginMm = margin;
    return true;
}

void PaneroPrintMode::relayout()
{
    // A result ("Saved …") is about the print before this change.
    if (!m_busy && m_notice->type() == PaneroPanelNotice::Positive) {
        m_notice->clearActions();
        m_notice->setType(PaneroPanelNotice::Information);
        m_notice->hide();
    }
    applyPaper();
    m_layout.updatePageItems();
    m_layout.syncPlacements();
    refreshPreviews();
    m_sheet->layoutChanged();
    refresh();
}

void PaneroPrintMode::refresh()
{
    if (!m_active)
        return;
    refreshPanel();
    refreshStatus();
    m_sheet->viewport()->update();
}

void PaneroPrintMode::refreshPanel()
{
    const Target t = target();
    const bool print = m_kind == Kind::Print;
    m_updating = true;
    m_targetTitle->setText(print ? i18n("Print to") : i18n("Save to"));
    m_paperTitle->setText(print ? i18n("Paper") : i18n("Sheet"));
    // Lab files have no paper: the section stays and says so (D-058 J1).
    m_paperBox->setVisible(true);
    for (PaneroChip *chip : qAsConst(m_paperChips))
        chip->setVisible(!t.images);
    m_morePapers->setVisible(!t.images);
    m_paperOrientation->setVisible(!print);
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
    m_arrangeBox->setVisible(!print);
    m_arrange->setEnabled(m_layout.manual);
    m_sheetLink->setVisible(print);

    // The photo section.
    m_photoTitle->setText(print ? i18n("Photo size") : i18n("Selected photo"));
    const PaneroPrintItem *item = shownItem();
    const QString currentName = QFileInfo(m_currentPath).fileName();
    m_photoControls->setVisible(item);
    m_notOnSheet->setVisible(!item);
    m_addButton->setVisible(!item && !m_currentPath.isEmpty());
    if (!item) {
        m_photoName->setText(currentName);
        m_photoName->setVisible(!print && !currentName.isEmpty());
        m_notOnSheet->setText(print ? i18n("Nothing to print. Add photos with + in the strip below.")
                                    : i18n("This photo is not on the sheet. Add it here or with + in the strip below; choose a photo "
                                           "on the sheet to change it."));
        m_addButton->setText(print ? i18n("Print This Photo") : i18n("Add to the Sheet"));
        m_updating = false;
        return;
    }
    if (print)
        m_photoName->setText(m_layout.items.size() > 1 ? i18np("One photo", "%1 photos, each on its own paper", m_layout.items.size())
                                                       : item->name);
    else
        m_photoName->setText(item->name);
    m_photoName->setVisible(true);
    for (int i = 0; i < m_sizeChips.size(); ++i) {
        m_sizeChips[i]->setChecked(m_sizeKeys[i] == item->sizeKey);
        if (m_sizeKeys[i] == QLatin1String("page"))
            m_sizeChips[i]->setText(sizeName(QStringLiteral("page"), m_kind));
    }
    const QSizeF frame = item->frameMm();
    QString detail;
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == item->sizeKey)
            detail = preset.detail;
    if (item->sizeKey == QLatin1String("page"))
        detail = PaneroPrintSizes::label(frame) + QStringLiteral(" · ")
            + (print ? i18n("as large as the paper allows") : i18n("the whole sheet"));
    m_sizeDetail->setText(detail);
    m_sizeDetail->setVisible(!detail.isEmpty());
    const bool custom = item->sizeKey == QLatin1String("custom");
    for (QWidget *field : {static_cast<QWidget *>(m_customWidth), static_cast<QWidget *>(m_customHeight), static_cast<QWidget *>(m_unit),
                           static_cast<QWidget *>(m_customTimes)})
        field->setEnabled(custom);
    m_customRow->setToolTip(custom ? QString() : i18n("Click to enter your own width and height"));
    const double unit = m_unit->currentData().toDouble();
    m_customWidth->setRange(unit >= 10 ? 0.5 : 5, 2000 / unit);
    m_customHeight->setRange(unit >= 10 ? 0.5 : 5, 2000 / unit);
    m_customWidth->setValue(frame.width() / unit);
    m_customHeight->setValue(frame.height() / unit);
    m_fit->setCurrent(item->fit ? 1 : 0);
    int croppedCount = 0;
    for (const auto &other : qAsConst(m_layout.items))
        croppedCount += other.cropped;
    if (print && m_layout.items.size() > 1)
        m_cropState->setText(croppedCount ? i18np("One photo cropped by you", "%1 photos cropped by you", croppedCount)
                                          : i18n("Centered automatically"));
    else
        m_cropState->setText(item->cropped ? i18n("Cropped by you") : i18n("Centered automatically"));
    m_cropButton->setToolTip(print && m_layout.items.size() > 1
                                 ? i18n("Crop the photo shown (C); choose another in the strip to crop it. The photos themselves are not changed.")
                                 : i18n("Choose the part of the photo to print, straighten or turn it (C). The photo itself is not changed."));
    m_copiesLabel->setText(print && m_layout.items.size() > 1 ? i18n("Copies of each photo") : i18n("Copies"));
    m_copies->setValue(item->copies);
    const QString ppi = ppiWords(*item);
    m_quality->setText(ppi.isEmpty() ? QString() : i18n("Quality: %1", ppi));
    m_quality->setVisible(!ppi.isEmpty());
    m_remove->setVisible(!print);
    m_updating = false;
}

void PaneroPrintMode::leftOut(const QString &path, const QString &reason)
{
    // Always which one (review 6-11); several come one after the other, into one message.
    m_leftOut.append(QFileInfo(path).fileName());
    const int count = m_leftOut.size();
    constexpr int named = 6;
    QStringList names;
    for (int i = 0; i < qMin(count, named); ++i)
        names << QStringLiteral("“%1”").arg(m_leftOut.at(i));
    if (count > named)
        names << i18np("one more", "%1 more", count - named);
    if (count == 1)
        showProblem(i18n("%1 could not be read and was left out.", names.first()) + (reason.isEmpty() ? QString() : QLatin1Char('\n') + reason));
    else
        showProblem(i18np("%1 photo could not be read and was left out: %2", "%1 photos could not be read and were left out: %2", count,
                          names.join(QStringLiteral(", "))));
}

void PaneroPrintMode::showProblem(const QString &text)
{
    m_notice->clearActions();
    m_notice->setType(PaneroPanelNotice::Warning);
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
        if (m_notice->type() != PaneroPanelNotice::Warning)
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
    const bool eachPhoto = t.images;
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
            m_sheet->layoutChanged();
            refresh();
        });
    }
    if (!problem.isEmpty()) {
        m_notice->setType(PaneroPanelNotice::Error);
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
        if (!soft.isEmpty() && m_notice->type() != PaneroPanelNotice::Positive) {
            m_notice->clearActions();
            m_notice->setType(PaneroPanelNotice::Warning);
            if (soft.size() == 1)
                m_notice->setText(blurry ? i18n("%1 has too few pixels for this size and will look blurry. A smaller size prints sharper.", soft.first())
                                         : i18n("%1 has few pixels for this size and may look soft. A smaller size prints sharper.", soft.first()));
            else
                m_notice->setText(blurry ? i18n("%1 photos have too few pixels for their sizes and may look blurry. Smaller sizes print sharper.", soft.size())
                                         : i18n("%1 photos have few pixels for their sizes and may look soft. Smaller sizes print sharper.", soft.size()));
            m_notice->show();
        } else if (soft.isEmpty() && m_notice->type() != PaneroPanelNotice::Positive) {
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
    // After the panel's layout has followed (sections shown or hidden).
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        QMetaObject::invokeMethod(this, [this]() { traceGeometry(); }, Qt::QueuedConnection);
    trace(QStringLiteral("status items=%1 sheets=%2 printable=%3 low=%4 problem=%5")
              .arg(m_layout.items.size())
              .arg(m_layout.sheets)
              .arg(problem.isEmpty())
              .arg(m_layout.lowResolution().size())
              .arg(problem.isEmpty() ? QStringLiteral("none") : problem));
}

void PaneroPrintMode::beginCrop()
{
    if (!m_active || m_busy || m_cropItem)
        return;
    // Cropping a photo puts it in the print (D-053 S4).
    int id = itemFor(m_currentPath);
    const bool added = !id;
    if (added) {
        m_follow = m_follow && m_layout.items.isEmpty();
        addItems({m_currentPath});
        id = itemFor(m_currentPath);
        if (!id)
            return;
        m_layout.manual = false;
        relayout();
        Q_EMIT includedChanged();
    }
    openCrop(id);
    m_cropWasIncluded = !added;
}

void PaneroPrintMode::openCrop(int id)
{
    PaneroPrintItem *item = m_layout.item(id);
    if (!item || !m_active || m_busy)
        return;
    if (m_cropItem && m_cropItem != id)
        finishCrop();
    m_cropItem = id;
    m_cropWasIncluded = true;
    m_cropBackup = *item;
    // The size chips can change every photo's size in Print: Cancel puts
    // them back.
    m_cropSizes.clear();
    for (const auto &other : qAsConst(m_layout.items))
        m_cropSizes.insert(other.id, SizeState{other.sizeKey, other.sizeMm, other.landscape});
    m_cropPrintSize = m_printSize;
    m_cropSheetSize = m_sheetSize;
    m_cropPrintCustomMm = m_printCustomMm;
    m_straightenBase = QRectF();
    m_straightening = false;
    if (item->path != m_currentPath) {
        // The viewer shows this photo too; showPhoto() then has nothing to do.
        m_currentPath = item->path;
        Q_EMIT photoRequested(item->path);
    }
    m_views->setCurrentWidget(m_cropCanvas);
    moveSizeBox(true);
    refreshPanel();
    m_panels->setCurrentIndex(1);
    m_bar->hide();
    m_cropBar->show();
    requestPreview(item->path, true);
    showCropImage();
    refreshCropPanel();
    m_cropCanvas->setFocus();
    trace(QStringLiteral("crop open %1").arg(item->name));
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QTimer::singleShot(300, this, [this]() {
            if (!m_cropItem)
                return;
            const QPoint at = m_cropCanvas->mapToGlobal(QPoint(0, 0));
            QStringList chips;
            for (int i = 0; i < m_sizeChips.size(); ++i)
                chips << m_sizeKeys[i] + QLatin1Char('=') + centreOf(m_sizeChips[i]);
            trace(QStringLiteral("crop geometry done=%1 orientation=%2 sizes=%3 view=%4,%5,%6,%7")
                      .arg(centreOf(m_doneButton), centreOf(m_cropOrientation), chips.join(QLatin1Char('|')))
                      .arg(at.x())
                      .arg(at.y())
                      .arg(m_cropCanvas->width())
                      .arg(m_cropCanvas->height()));
        });
    }
}

void PaneroPrintMode::closeCrop()
{
    m_cropItem = 0;
    m_cropWasIncluded = true;
    m_straightening = false;
    m_cropCanvas->setCropFrame({});
    m_cropCanvas->clear();
    m_views->setCurrentWidget(m_sheet);
    moveSizeBox(false);
    m_panels->setCurrentIndex(0);
    m_cropBar->hide();
    m_bar->show();
    m_sheet->setFocus();
}

void PaneroPrintMode::finishCrop()
{
    PaneroPrintItem *item = m_layout.item(m_cropItem);
    if (!item) {
        if (m_cropItem)
            closeCrop();
        return;
    }
    if (!item->pixels.isEmpty())
        item->userCrop = item->crop();
    item->cropped = true;
    markChanged();
    trace(QStringLiteral("crop done %1 turns=%2 angle=%3").arg(item->name).arg(item->turns).arg(item->straighten));
    closeCrop();
    m_layout.manual = false;
    relayout();
    m_sheet->selectItem(itemFor(m_currentPath));
    Q_EMIT includedChanged();
}

void PaneroPrintMode::cancelCrop()
{
    const int id = m_cropItem;
    if (!id)
        return;
    const bool wasIncluded = m_cropWasIncluded;
    for (auto &other : m_layout.items) {
        const auto saved = m_cropSizes.constFind(other.id);
        if (saved == m_cropSizes.constEnd())
            continue;
        other.sizeKey = saved->key;
        other.sizeMm = saved->mm;
        other.landscape = saved->landscape;
    }
    m_printSize = m_cropPrintSize;
    m_sheetSize = m_cropSheetSize;
    m_printCustomMm = m_cropPrintCustomMm;
    if (PaneroPrintItem *item = m_layout.item(id))
        *item = m_cropBackup;
    trace(QStringLiteral("crop cancelled size=%1").arg(m_cropBackup.sizeKey));
    closeCrop();
    if (!wasIncluded)
        removeItem(id);
    m_layout.manual = false;
    relayout();
    Q_EMIT includedChanged();
}

void PaneroPrintMode::showCropImage()
{
    const PaneroPrintItem *item = m_layout.item(m_cropItem);
    if (!item)
        return;
    QImage source = m_large.value(item->path);
    if (source.isNull())
        source = m_small.value(item->path); // until the large one is read
    if (source.isNull() || item->pixels.isEmpty()) {
        m_cropCanvas->setCropFrame({});
        m_cropCanvas->clear();
        return;
    }
    // The canvas shows the whole turned photo, level; it straightens it and
    // draws the frame (as Edit › Crop).
    PaneroEditRecipe level;
    level.turns = item->turns;
    level.flipHorizontal = item->flipHorizontal;
    level.flipVertical = item->flipVertical;
    m_cropCanvas->setCropFrame({});
    m_cropCanvas->setImage(PaneroImageOps::geometry(source, level), item->orientedPixels());
    updateCropFrame();
}

void PaneroPrintMode::updateCropFrame()
{
    const PaneroPrintItem *item = m_layout.item(m_cropItem);
    PaneroCropFrame frame;
    if (item && !item->pixels.isEmpty()) {
        const QSizeF mm = item->frameMm();
        frame.crop = item->crop();
        frame.oriented = item->orientedPixels();
        frame.straighten = item->straighten;
        // Fill the frame: the print's shape. Whole photo: any shape.
        frame.ratio = item->fit ? 0 : mm.width() / mm.height();
        frame.grid = m_cropTools->gridBox()->isChecked();
        frame.fineGrid = m_straightening;
    }
    m_cropCanvas->setCropFrame(frame);
}

void PaneroPrintMode::refreshCropPanel()
{
    const PaneroPrintItem *item = m_layout.item(m_cropItem);
    if (!item)
        return;
    m_updating = true;
    m_cropTitle->setText(i18n("Crop for printing · %1", item->name));
    const QSizeF frame = item->frameMm();
    const QString size = sizeName(item->sizeKey, m_kind);
    if (item->fit)
        m_cropFrameInfo->setText(i18n("Whole photo inside %1 (%2): the frame may have any shape; white edges where the shapes differ.",
                                      size, PaneroPrintSizes::label(frame)));
    m_cropFrameInfo->setVisible(item->fit); // otherwise the chips say it
    m_cropOrientation->setCurrent(item->landscape ? 1 : 0);
    m_cropOrientation->setEnabled(std::fabs(frame.width() - frame.height()) > 0.5);
    m_cropTools->angle()->setValue(item->straighten);
    const QString ppi = ppiWords(*item);
    m_cropQuality->setText(ppi.isEmpty() ? QString() : i18n("Quality: %1", ppi));
    m_cropNote->setText(i18n("Only for printing: %1 itself is not changed.", item->name));
    m_updating = false;
}

bool PaneroPrintMode::keyEvent(QEvent *event)
{
    if (!m_active || m_busy || !m_window->isActiveWindow()
        || (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress))
        return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier) || isTyping())
        return false;
    // The zoom keys (+, −, 0, 1) belong to the sheets or the crop step, not
    // to the viewer's hidden photo.
    const QWidget *focus = QApplication::focusWidget();
    const bool zoomKey = key->key() == Qt::Key_Plus || key->key() == Qt::Key_Equal || key->key() == Qt::Key_Minus
        || key->key() == Qt::Key_0 || key->key() == Qt::Key_1;
    if (zoomKey && event->type() == QEvent::ShortcutOverride && focus && (m_sheet->isAncestorOf(focus) || focus == m_sheet
                                                                         || m_cropCanvas->isAncestorOf(focus) || focus == m_cropCanvas)) {
        // Accepted: no shortcut; the key press then goes to the focus widget.
        event->accept();
        return true;
    }
    // Enter keeps the crop; C opens it.
    const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
    const bool crop = key->key() == Qt::Key_C;
    if (!(enter && m_cropItem) && !(crop && !m_cropItem))
        return false;
    if (event->type() == QEvent::KeyPress) {
        if (enter)
            finishCrop();
        else
            beginCrop();
    }
    event->accept();
    return true;
}

void PaneroPrintMode::setBusy(bool busy)
{
    m_busy = busy;
    m_progress->setVisible(busy);
    m_cancelButton->setVisible(busy);
    m_goAction->setEnabled(!busy);
    m_panels->setEnabled(!busy);
    m_views->setEnabled(!busy);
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
            showError(error, m_cancel.loadAcquire() != 0 || error == i18n("Cancelled."));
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

void PaneroPrintMode::showError(const QString &error, bool stopped)
{
    m_notice->clearActions();
    m_notice->setType(stopped ? PaneroPanelNotice::Information : PaneroPanelNotice::Error);
    m_notice->setText(stopped ? i18n("Stopped. Nothing was printed or saved.") : error);
    m_notice->show();
    trace(QStringLiteral("output failed: %1").arg(error));
}

void PaneroPrintMode::showResult(const QString &text, const QStringList &saved, bool openFile)
{
    m_notice->clearActions();
    m_notice->setType(PaneroPanelNotice::Positive);
    m_notice->setText(text);
    trace(QStringLiteral("result %1").arg(text));
    // a PDF opens in its program; what was saved is shown in Panero (never the system's file manager)
    if (openFile && !saved.isEmpty()) {
        const QString file = saved.first();
        m_notice->addButton(i18n("Open"), [file]() { QDesktopServices::openUrl(QUrl::fromLocalFile(file)); });
    }
    QPushButton *show = nullptr;
    if (!saved.isEmpty()) {
        show = m_notice->addButton(i18n("Show in Panero"), [this, saved]() {
            trace(QStringLiteral("show saved %1").arg(saved.join(QLatin1Char('|'))));
            Q_EMIT showFilesRequested(saved.first(), QSet<QString>(saved.begin(), saved.end()));
        });
    }
    m_notice->show();
    if (show && qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QPointer<QPushButton> button(show);
        QTimer::singleShot(100, this, [this, button]() {
            if (button)
                trace(QStringLiteral("notice show-in-panero=%1").arg(centreOf(button)));
        });
    }
}

void PaneroPrintMode::go()
{
    output({});
}

void PaneroPrintMode::markChanged()
{
    m_unsaved = true;
}

bool PaneroPrintMode::unsaved() const
{
    return m_begun && m_unsaved && !m_layout.items.isEmpty();
}

bool PaneroPrintMode::confirmLeave(const std::function<void()> &afterSave)
{
    if (m_busy)
        return false;
    if (m_cropItem)
        finishCrop();
    if (!unsaved())
        return true;
    const bool sheet = m_kind == Kind::Sheet;
    const int photos = m_layout.items.size();
    enum { Cancel = 1, Discard, Save };
    PaneroPopup popup(m_window, PaneroPopup::Question,
                      sheet ? i18n("Save the photo sheet before closing?") : i18n("Save or print before closing?"),
                      sheet ? i18np("Without saving, your photo and its crop are lost.",
                                    "Without saving, your %1 photos and their crops are lost.", photos)
                            : i18n("Without saving, your print settings and crops are lost."));
    popup.setWindowTitle(sheet ? i18n("Close Photo Sheet") : i18n("Close Print"));
    popup.addButton(i18n("Cancel"), QIcon(), Cancel, PaneroPopup::Cancel);
    popup.addButton(i18n("&Don't Save"), QIcon(), Discard, PaneroPopup::Secondary);
    // Save… is the panel's own button (Save JPEG…, Save PDF…, Print…).
    if (m_active && m_goAction->isEnabled())
        popup.addButton(m_goAction->text(), QIcon(), Save, PaneroPopup::Primary);
    trace(QStringLiteral("leave asked"));
    const int answer = popup.run();
    if (answer == Discard) {
        trace(QStringLiteral("leave without saving"));
        m_unsaved = false;
        return true;
    }
    if (answer == Save) {
        trace(QStringLiteral("leave save"));
        output(afterSave);
        return false;
    }
    trace(QStringLiteral("leave cancelled"));
    return false;
}

void PaneroPrintMode::resume()
{
    if (m_active || !m_begun)
        return;
    m_active = true;
    fillTargets();
    m_views->setCurrentWidget(m_sheet);
    m_panels->setCurrentIndex(0);
    m_cropBar->hide();
    m_bar->show();
    m_dock->show();
    trace(QStringLiteral("mode resumed photos=%1").arg(m_layout.items.size()));
    targetChanged();
    m_sheet->selectItem(itemFor(m_currentPath));
    m_sheet->setFocus();
}

void PaneroPrintMode::moveSizeBox(bool toCrop)
{
    // One set of size chips: in the panel, or in the crop step under Size.
    if (toCrop)
        m_cropLayout->insertWidget(1, m_sizeBox);
    else
        m_photoLayout->insertWidget(0, m_sizeBox);
    m_sizeBox->show();
}

bool PaneroPrintMode::eventFilter(QObject *watched, QEvent *event)
{
    // A click on Custom's grayed fields chooses Custom (D-054).
    if (watched == m_customRow && event->type() == QEvent::MouseButtonPress && !m_busy) {
        const PaneroPrintItem *item = shownItem();
        if (item && item->sizeKey != QLatin1String("custom")) {
            chooseSize(QStringLiteral("custom"));
            m_customWidth->setFocus();
            m_customWidth->selectAll();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

QString PaneroPrintMode::suggestedName() const
{
    // The paper or size as a photo lab says it ("10x15"), else its name.
    const auto paperTag = [](const PaneroPrintPaper &paper) {
        const QString key = paper.key.section(QLatin1Char('.'), 0, 0);
        if (key == QLatin1String("4x6"))
            return QStringLiteral("10x15");
        if (key == QLatin1String("5x7"))
            return QStringLiteral("13x18");
        if (key == QLatin1String("6x8"))
            return QStringLiteral("15x20");
        return key;
    };
    if (m_kind == Kind::Sheet)
        return i18nc("@info file name: %1 the paper (10x15, A4), %2 the date", "Photo sheet %1 %2", paperTag(m_layout.paper),
                     QDate::currentDate().toString(Qt::ISODate));
    const PaneroPrintItem &first = m_layout.items.first();
    const bool lab = QStringList{QStringLiteral("9x13"), QStringLiteral("10x15"), QStringLiteral("13x18"), QStringLiteral("15x20")}.contains(first.sizeKey);
    const QString size = lab ? first.sizeKey
        : first.sizeKey == QLatin1String("page") ? paperTag(m_layout.paper)
                                                  : PaneroPrintSizes::fileTag(first.frameMm());
    QString name = m_layout.items.size() == 1 ? QFileInfo(first.path).completeBaseName() + QLatin1Char(' ') + size
                                              : i18nc("@info file name: %1 the size (10x15)", "Photos %1", size);
    // Sheets name their paper: "beach 10x15 on A4" (D-058 J1).
    if (target().sheets && first.sizeKey != QLatin1String("page"))
        name = i18nc("@info file name: %1 photo and size, %2 the paper", "%1 on %2", name, paperTag(m_layout.paper));
    return name;
}

void PaneroPrintMode::saveFiles(const PaneroPrintLayout &layout, const PaneroSavePopup::Result &chosen, bool pdf, bool sheets, double ppi,
                                const std::function<void()> &succeeded)
{
    // Written under hidden names first: a photo of these sheets may be the very file that is
    // replaced, and a failed or cancelled save must leave everything as it was (3-6).
    const QStringList files = chosen.files;
    const QString suffix = QFileInfo(files.first()).suffix();
    QVector<PaneroNewFiles::File> staged;
    QStringList hidden;
    for (const QString &file : files) {
        hidden << PaneroNewFiles::stagedName(QFileInfo(file).absolutePath(), QStringLiteral("print"), suffix);
        staged.append({hidden.last(), file});
    }
    auto written = QSharedPointer<QStringList>::create();
    const auto cleaned = [staged, written](QString error) {
        if (!error.isEmpty()) {
            for (const PaneroNewFiles::File &file : staged) {
                QFile::remove(file.staged);
                error.replace(file.staged, file.target);
            }
        }
        return error;
    };
    QPointer<PaneroPrintMode> self(this);
    const auto place = [self, staged, written, chosen](const std::function<void(const QStringList &)> &placed) {
        QVector<PaneroNewFiles::File> finished;
        for (const PaneroNewFiles::File &file : staged) {
            if (written->contains(file.staged))
                finished.append(file);
        }
        PaneroNewFiles::place(finished, chosen.keepExisting, chosen.replaced, self, [self, placed](const PaneroNewFiles::Placed &result) {
            if (!result.error.isEmpty())
                self->showError(result.error);
            else
                placed(result.paths());
        });
    };
    if (pdf) {
        const QString title = QFileInfo(files.first()).completeBaseName();
        trace(QStringLiteral("save pdf ppi=%1").arg(ppi));
        runOutput(i18n("Saving the PDF…"), [layout, hidden, written, cleaned, title, ppi](const PaneroPrintRender::Progress &progress) {
            *written = hidden;
            return cleaned(PaneroPrintRender::writePdf(layout, hidden.first(), progress, ppi, title));
        }, [this, place, succeeded]() {
            place([this, succeeded](const QStringList &paths) {
                trace(QStringLiteral("saved pdf %1").arg(paths.first()));
                const QString name = QFileInfo(paths.first()).fileName();
                // Create PDF… makes a PDF to keep or send; Print's PDF is for printing elsewhere
                showResult(m_pdfStart ? i18n("Saved %1.", name) : i18n("Saved %1. Print it at the actual size (100 %, not “Fit to page”).", name),
                           paths, true);
                succeeded();
            });
        });
        return;
    }
    const QString folder = chosen.folder;
    runOutput(i18n("Saving the JPEG files…"), [layout, hidden, sheets, cleaned, written](const PaneroPrintRender::Progress &progress) {
        return cleaned(PaneroPrintRender::writeImages(layout, hidden, sheets, false, progress, written.data()));
    }, [this, folder, place, succeeded]() {
        place([this, folder, succeeded](const QStringList &paths) {
            trace(QStringLiteral("saved images %1").arg(paths.join(QLatin1Char('|'))));
            showResult(i18np("Saved one JPEG file in %2.", "Saved %1 JPEG files in %2.", paths.size(), folder), paths);
            succeeded();
        });
    });
}

void PaneroPrintMode::output(const std::function<void()> &afterSave)
{
    if (!m_active || m_busy || m_cropItem || !m_goAction->isEnabled())
        return;
    const Target t = target();
    if (!t.images && !m_layout.printable())
        return;
    const PaneroPrintLayout layout = m_layout; // the work uses its own copy
    const QString folder = QFileInfo(m_layout.items.first().path).absolutePath();
    // Next to the photos, unless they are on a slow drive (no file access in
    // the GUI thread there, D-018) or the folder is read-only.
    const bool writable = !PaneroSlowPaths::isSlowPath(folder) && PaneroAccess::mayAdd(folder);
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    // Saved or printed: nothing to ask on closing until the next change.
    const auto succeeded = [this, afterSave]() {
        m_unsaved = false;
        if (afterSave)
            afterSave();
    };

    if (t.pdf || t.images || t.sheets) {
        // The kit's Save popup: the name and the folder (D-054 S2), Other Folder…
        // through Panero's file chooser in the window (W1 of the Phase 26 page)
        const bool sheet = m_kind == Kind::Sheet;
        PaneroSavePopup::Request request;
        request.suffix = t.pdf ? QStringLiteral("pdf") : QStringLiteral("jpg");
        request.count = t.pdf ? 1 : PaneroPrintRender::imageCount(layout, t.sheets);
        if (t.pdf) {
            request.title = sheet ? i18n("Save the Photo Sheet as PDF") : i18n("Save as PDF");
            request.what = i18np("One PDF page", "One PDF with %1 pages", layout.sheets);
        } else {
            request.title = sheet ? i18n("Save the Photo Sheet as JPEG") : i18n("Save as JPEG");
            request.what = t.sheets ? i18np("One sheet", "%1 sheets", request.count) : i18np("One photo", "%1 photos", request.count);
        }
        request.name = suggestedName();
        request.fileFolder = writable ? folder : QString();
        const QString testFolder = qEnvironmentVariable("PANERO_PRINT_TEST_FOLDER");
        request.startFolder = !testFolder.isEmpty() ? testFolder : writable ? folder : pictures;
        request.settingsGroup = QStringLiteral("Panero Print");
        request.pictures = true;
        trace(QStringLiteral("save dialog name=%1 files=%2").arg(request.name).arg(request.count));
        const bool pdf = t.pdf;
        const bool sheets = t.sheets;
        const double ppi = m_pdfQuality->current() == 1 ? 150 : PaneroPrintLayout::outputPpi;
        QPointer<PaneroPrintMode> self(this);
        PaneroSavePopup::ask(m_window, request, [self, layout, pdf, sheets, ppi, succeeded](const PaneroSavePopup::Result &result) {
            if (!self)
                return;
            if (result.files.isEmpty()) {
                self->trace(QStringLiteral("save cancelled"));
                return;
            }
            self->trace(QStringLiteral("save chosen %1").arg(result.files.join(QLatin1Char('|'))));
            self->saveFiles(layout, result, pdf, sheets, ppi, succeeded);
        });
        return;
    }

#ifdef Q_OS_WIN
    PaneroPrintJob::Job job;
    job.title = suggestedName();
    job.settings = m_printerSettings.value(t.printer);
#else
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
    // Another paper or printer chosen there: the sheets follow, and the
    // user checks them before printing. (In Print the paper turns with the
    // photo, so its orientation is not taken from the dialog.)
    const QString chosenKey = printer->pageLayout().pageSize().key();
    const bool chosenLandscape = printer->pageLayout().orientation() == QPageLayout::Landscape;
    if (printer->printerName() != t.printer || chosenKey != layout.paper.pageSize().key()
        || (m_kind == Kind::Sheet && chosenLandscape != layout.landscapePaper)) {
        m_updating = true;
        m_rememberedTarget = QStringLiteral("printer:") + printer->printerName();
        const int index = m_target->findData(m_rememberedTarget);
        if (index >= 0)
            m_target->setCurrentIndex(index);
        m_rememberedPaper = chosenKey.section(QStringLiteral(".Borderless"), 0, 0);
        if (m_kind == Kind::Sheet)
            m_layout.landscapePaper = chosenLandscape;
        m_layout.manual = false;
        m_updating = false;
        targetChanged();
        m_notice->clearActions();
        m_notice->setType(PaneroPanelNotice::Information);
        m_notice->setText(i18n("The print settings use another paper. The sheets were arranged for it: check them and press Print again."));
        m_notice->show();
        return;
    }
    PaneroPrintRender::setUpPrinter(printer.data(), layout);
    const PaneroPrintJob::Job job = PaneroPrintJob::jobOf(*printer, suggestedName());
#endif
    const QString printerName = m_target->currentText();
    const auto work = [layout, job](const PaneroPrintRender::Progress &progress) {
        return PaneroPrintJob::send(layout, job, progress);
    };
    const QString printerId = t.printer;
    runOutput(i18n("Sending to the printer…"), work, [this, printerName, printerId, succeeded]() {
#ifdef Q_OS_WIN
        // the copies were for this print; the quality and the kind of paper stay
        if (m_printerSettings.contains(printerId)) {
            m_printerSettings[printerId].setCopies(1);
            showPrinterCopies();
        }
#endif
        trace(QStringLiteral("printed"));
        showResult(i18n("Sent to %1.", printerName), QStringList());
        succeeded();
    });
}

#ifdef Q_OS_WIN
void PaneroPrintMode::askPrinter()
{
    const QString printer = target().printer;
    if (!m_active || m_busy || printer.isEmpty() || !m_printerSettings.contains(printer))
        return;
    PaneroWinPrinter::Settings settings = m_printerSettings.value(printer);
    const int before = m_layout.paper.windowsId;
    settings.setPaper(before);
    QString error;
    if (!settings.ask(m_window, &error)) {
        if (!error.isEmpty())
            showError(error);
        return;
    }
    m_printerSettings.insert(printer, settings);
    trace(QStringLiteral("printer settings paper=%1 copies=%2").arg(settings.paper()).arg(settings.copies()));
    // Borderless is a tick there with many printers: the same paper has other edges then
    const PaneroWinPrinter::Job look(settings, QString(), 1);
    if (look.error().isEmpty()) {
        for (QVector<PaneroPrintPaper> *papers : {&m_papers, &m_printerPapers[printer]}) {
            for (PaneroPrintPaper &p : *papers) {
                if (p.windowsId == settings.paper())
                    p.minimumMargins = PaneroPrintSizes::windowsPaper(p.windowsId, p.label, p.mm, look.marginsMm()).minimumMargins;
            }
        }
    }
    showPrinterCopies();
    if (settings.paper() == before) {
        relayout();
        return;
    }
    // another paper was chosen there: the sheets follow
    for (const PaneroPrintPaper &chosen : qAsConst(m_papers)) {
        if (chosen.windowsId != settings.paper())
            continue;
        QString key = chosen.key;
        if (chosen.borderless) {
            for (const PaneroPrintPaper &p : qAsConst(m_papers)) {
                if (!p.borderless && p.mm == chosen.mm) {
                    key = p.key;
                    break;
                }
            }
            m_updating = true;
            m_borderless->setChecked(true);
            m_updating = false;
        }
        choosePaper(key);
        break;
    }
}

void PaneroPrintMode::showPrinterCopies()
{
    const Target t = target();
    if (t.printer.isEmpty())
        return;
    const int copies = m_printerSettings.value(t.printer).copies();
    m_targetNote->setText(copies > 1 ? i18np("%1 copy of each sheet, as set for the printer.", "%1 copies of each sheet, as set for the printer.", copies) : QString());
    m_targetNote->setVisible(copies > 1);
}
#endif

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
    const QRectF visible(m_sheet->viewport()->rect());
    for (int i = 0; i < m_layout.placements.size() && m_sheet->isVisible(); ++i) {
        const QRect r = m_sheet->widgetRect(i).toAlignedRect();
        if (!visible.intersects(r))
            continue;
        const QPoint at = m_sheet->viewport()->mapToGlobal(r.topLeft());
        photos << QStringLiteral("%1:%2,%3,%4,%5").arg(m_layout.placements[i].item).arg(at.x()).arg(at.y()).arg(r.width()).arg(r.height());
    }
    QString view = QStringLiteral("-");
    if (m_cropCanvas->isVisible()) {
        const QPoint at = m_cropCanvas->mapToGlobal(QPoint(0, 0));
        view = QStringLiteral("%1,%2,%3,%4").arg(at.x()).arg(at.y()).arg(m_cropCanvas->width()).arg(m_cropCanvas->height());
    }
    trace(QStringLiteral("geometry go=%1 target=%2 gap=%3 fit=%4 crop=%5 copies=%6 arrange=%7 add=%8 remove=%9 link=%10 next=%11 "
                         "previous=%12 cropview=%13 sizes=%14 papers=%15 custom=%16 photos=%17")
              .arg(centreOf(m_goButton), centreOf(m_target), centreOf(m_gap), centreOf(m_fit), centreOf(m_cropButton), centreOf(m_copies),
                   centreOf(m_arrange), centreOf(m_addButton), centreOf(m_remove))
              .arg(centreOf(m_sheetLink), centreOf(m_sheet->nextButton()), centreOf(m_sheet->previousButton()), view,
                   chips.join(QLatin1Char('|')), papers.join(QLatin1Char('|')), centreOf(m_customWidth), photos.join(QLatin1Char('|'))));
    if (m_pdfQualityBox->isVisible()) {
        QStringList options;
        for (const QAbstractButton *option : m_pdfQuality->findChildren<QAbstractButton *>())
            options << option->text() + QLatin1Char('=') + centreOf(option);
        if (m_pdfMargins->isVisible())
            for (const QAbstractButton *option : m_pdfMargins->findChildren<QAbstractButton *>())
                options << QStringLiteral("Margins ") + option->text() + QLatin1Char('=') + centreOf(option);
        trace(QStringLiteral("pdf quality geometry %1").arg(options.join(QLatin1Char('|'))));
    }
}

void PaneroPrintMode::trace(const QString &what) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: print %s\n", qPrintable(what));
}
