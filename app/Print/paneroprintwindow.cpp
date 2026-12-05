/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintwindow.h"

#include "paneroprintrender.h"
#include "paneroprintsheetview.h"

#include "../FileSystem/paneroslowpaths.h"
#include "../ImageViewer/paneroimagedecoder.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDate>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QStyle>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QShortcut>
#include <QSpinBox>
#include <QStandardPaths>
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
    // The usual photo and office papers first, the rest as the printer lists them.
    const QStringList favourites{QStringLiteral("A4"), QStringLiteral("A5"), QStringLiteral("A6"), QStringLiteral("100x150mm"),
                                 QStringLiteral("4x6"), QStringLiteral("5x7"), QStringLiteral("Letter")};
    std::stable_sort(papers.begin(), papers.end(), [&favourites](const PaneroPrintPaper &a, const PaneroPrintPaper &b) {
        const auto rank = [&favourites](const PaneroPrintPaper &p) {
            const int i = favourites.indexOf(p.key.section(QLatin1Char('.'), 0, 0));
            return i < 0 ? favourites.size() : i;
        };
        return rank(a) < rank(b);
    });
    if (defaultKey)
        *defaultKey = info.defaultPageSize().key();
    return papers;
}

QString ppiWords(const PaneroPrintItem &item)
{
    const int ppi = int(std::lround(item.ppi()));
    if (ppi <= 0)
        return QString();
    if (ppi < PaneroPrintLayout::blurryPpi)
        return i18nc("@info resolution of a photo at its print size", "%1 ppi: will look blurry at this size", ppi);
    if (ppi < PaneroPrintLayout::softPpi)
        return i18nc("@info resolution of a photo at its print size", "%1 ppi: may look soft at this size", ppi);
    return i18nc("@info resolution of a photo at its print size", "%1 ppi: sharp", ppi);
}
}


/// An inline notice under the sheet: a tinted bar with an icon, the text
/// and buttons for its actions. (KMessageWidget follows the app's
/// highlight colour in Panero, so errors and successes looked alike.)
class PaneroPrintNotice : public QFrame
{
public:
    enum Type { Information, Positive, Warning, Error };

    explicit PaneroPrintNotice(QWidget *parent)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("paneroPrintNotice"));
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(10, 6, 6, 6);
        m_icon = new QLabel(this);
        m_text = new QLabel(this);
        m_text->setWordWrap(true);
        m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        row->addWidget(m_icon);
        row->addWidget(m_text, 1);
        m_buttons = new QHBoxLayout;
        row->addLayout(m_buttons);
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
        // The window's palette: this widget's own one follows its style sheet,
        // so the previous tint would mix into the next.
        const QPalette base = parentWidget() ? parentWidget()->palette() : QPalette();
        const QColor colours[] = {base.color(QPalette::Highlight), QColor(39, 174, 96), QColor(246, 116, 0), QColor(218, 68, 83)};
        const QColor edge = colours[type];
        const QColor window = base.color(QPalette::Window);
        const auto mix = [&](double amount) {
            return QColor::fromRgbF(window.redF() * (1 - amount) + edge.redF() * amount, window.greenF() * (1 - amount) + edge.greenF() * amount,
                                    window.blueF() * (1 - amount) + edge.blueF() * amount);
        };
        setStyleSheet(QStringLiteral("#paneroPrintNotice { background: %1; border: 1px solid %2; border-radius: 6px; }")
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
        for (QAction *action : actions()) {
            removeAction(action);
            action->deleteLater();
        }
        // Later: a button's own click may have led here.
        while (QLayoutItem *item = m_buttons->takeAt(0)) {
            if (QWidget *button = item->widget()) {
                button->hide();
                button->deleteLater();
            }
            delete item;
        }
    }

    void addButton(QAction *action)
    {
        action->setParent(this);
        addAction(action);
        auto *button = new QPushButton(action->icon(), action->text(), this);
        button->setToolTip(action->toolTip());
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        m_buttons->addWidget(button);
    }

private:
    Type m_type = Information;
    QLabel *m_icon;
    QLabel *m_text;
    QHBoxLayout *m_buttons;
};

bool PaneroPrintWindow::canPrint(const QString &path)
{
    return PaneroImageDecoder::supportsPath(path);
}

PaneroPrintWindow *PaneroPrintWindow::open(const QStringList &paths, QWidget *parent)
{
    auto *window = new PaneroPrintWindow(parent);
    window->addPhotos(paths);
    window->show();
    window->raise();
    window->activateWindow();
    return window;
}

PaneroPrintWindow::PaneroPrintWindow(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(i18nc("@title:window", "Print Photos"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("document-print")));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *columns = new QHBoxLayout;
    columns->setContentsMargins(12, 12, 12, 6);
    columns->setSpacing(12);
    outer->addLayout(columns, 1);

    auto *left = new QWidget(this);
    left->setFixedWidth(280);
    buildPhotoColumn(left);
    columns->addWidget(left);

    auto *middle = new QVBoxLayout;
    middle->setSpacing(4);
    m_view = new PaneroPrintSheetView(&m_layout, this);
    middle->addWidget(m_view, 1);
    auto *sheetBar = new QHBoxLayout;
    sheetBar->addStretch();
    m_previousSheet = new QToolButton(this);
    m_previousSheet->setIcon(QIcon::fromTheme(QStringLiteral("go-previous")));
    m_previousSheet->setAutoRaise(true);
    m_previousSheet->setAccessibleName(i18n("Previous sheet"));
    m_sheetLabel = new QLabel(this);
    m_nextSheet = new QToolButton(this);
    m_nextSheet->setIcon(QIcon::fromTheme(QStringLiteral("go-next")));
    m_nextSheet->setAutoRaise(true);
    m_nextSheet->setAccessibleName(i18n("Next sheet"));
    sheetBar->addWidget(m_previousSheet);
    sheetBar->addWidget(m_sheetLabel);
    sheetBar->addWidget(m_nextSheet);
    sheetBar->addStretch();
    middle->addLayout(sheetBar);
    columns->addLayout(middle, 1);

    auto *right = new QWidget(this);
    right->setFixedWidth(260);
    buildOutputColumn(right);
    columns->addWidget(right);

    m_notice = new PaneroPrintNotice(this);
    auto *noticeBox = new QHBoxLayout;
    noticeBox->setContentsMargins(12, 0, 12, 0);
    noticeBox->addWidget(m_notice);
    outer->addLayout(noticeBox);

    auto *bottom = new QHBoxLayout;
    bottom->setContentsMargins(12, 6, 12, 12);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    bottom->addWidget(m_status, 1);
    m_progress = new QProgressBar(this);
    m_progress->setMaximumWidth(200);
    m_progress->hide();
    bottom->addWidget(m_progress);
    m_cancelButton = new QPushButton(i18n("Cancel"), this);
    m_cancelButton->hide();
    bottom->addWidget(m_cancelButton);
    auto *closeButton = new QPushButton(QIcon::fromTheme(QStringLiteral("window-close")), i18n("Close"), this);
    bottom->addWidget(closeButton);
    m_go = new QPushButton(QIcon::fromTheme(QStringLiteral("document-print")), i18n("Print…"), this);
    m_go->setDefault(true);
    bottom->addWidget(m_go);
    outer->addLayout(bottom);

    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
    // Not the button's own shortcut: setText() resets that.
    connect(new QShortcut(QKeySequence::Print, this), &QShortcut::activated, this, [this]() {
        if (m_go->isEnabled())
            m_go->click();
    });
    connect(new QShortcut(QKeySequence(Qt::Key_Escape), this), &QShortcut::activated, this, [this]() {
        // Esc ends the crop first, then closes the window.
        if (m_view->cropping())
            m_view->setCropping(false);
        else if (!m_busy)
            close();
    });
    connect(m_cancelButton, &QPushButton::clicked, this, [this]() {
        m_cancel.storeRelease(1);
    });
    connect(m_go, &QPushButton::clicked, this, &PaneroPrintWindow::go);
    connect(m_previousSheet, &QToolButton::clicked, this, [this]() {
        m_view->setSheet(m_view->sheet() - 1);
        refresh();
    });
    connect(m_nextSheet, &QToolButton::clicked, this, [this]() {
        m_view->setSheet(m_view->sheet() + 1);
        refresh();
    });
    connect(m_view, &PaneroPrintSheetView::selectionChanged, this, [this](int item) {
        selectItem(item);
    });
    connect(m_view, &PaneroPrintSheetView::moved, this, &PaneroPrintWindow::refresh);
    connect(m_view, &PaneroPrintSheetView::cropChanged, this, [this]() {
        refreshPhotoControls();
    });
    connect(m_view, &PaneroPrintSheetView::croppingChanged, this, [this](bool on) {
        m_crop->setText(on ? i18n("Done") : i18n("Adjust Crop"));
        m_crop->setChecked(on);
    });

    loadSettings();
    resize(1180, 760);
    targetChanged();

    // Printers in the background (CUPS can take a moment).
    auto *watcher = new QFutureWatcher<PrinterList>(this);
    connect(watcher, &QFutureWatcher<PrinterList>::finished, this, [this, watcher]() {
        const PrinterList list = watcher->result();
        watcher->deleteLater();
        m_updating = true;
        const QString wanted = m_rememberedTarget;
        int at = 0;
        for (const QString &name : list.names) {
            const QPrinterInfo info = QPrinterInfo::printerInfo(name);
            const QString label = info.description().isEmpty() ? name : info.description();
            m_target->insertItem(at, QIcon::fromTheme(QStringLiteral("printer")), label, QStringLiteral("printer:") + name);
            if (name == list.defaultName && at > 0) {
                // The default printer first.
                const QVariant data = m_target->itemData(at);
                m_target->removeItem(at);
                m_target->insertItem(0, QIcon::fromTheme(QStringLiteral("printer")), label, data);
            }
            ++at;
        }
        if (at > 0)
            m_target->insertSeparator(at);
        int index = m_target->findData(wanted);
        if (index < 0 && wanted.isEmpty() && at > 0)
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

void PaneroPrintWindow::buildPhotoColumn(QWidget *column)
{
    auto *layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(i18nc("@title", "Photos"), column);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    layout->addWidget(title);
    m_list = new QListWidget(column);
    m_list->setIconSize(QSize(48, 48));
    m_list->setSpacing(2);
    m_list->setAccessibleName(i18n("Photos to print"));
    layout->addWidget(m_list, 1);
    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")), i18n("Add Photos…"), column);
    m_remove = new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")), i18n("Remove"), column);
    buttons->addWidget(add);
    buttons->addWidget(m_remove);
    layout->addLayout(buttons);

    m_photoBox = new QWidget(column);
    auto *form = new QFormLayout(m_photoBox);
    form->setContentsMargins(0, 8, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_size = new QComboBox(m_photoBox);
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        m_size->addItem(preset.label, preset.key);
    m_size->addItem(i18nc("@item photo size", "Custom…"), QStringLiteral("custom"));
    form->addRow(i18n("Size:"), m_size);

    m_customBox = new QWidget(m_photoBox);
    auto *custom = new QHBoxLayout(m_customBox);
    custom->setContentsMargins(0, 0, 0, 0);
    m_customWidth = new QDoubleSpinBox(m_customBox);
    m_customHeight = new QDoubleSpinBox(m_customBox);
    for (auto *spin : {m_customWidth, m_customHeight}) {
        spin->setDecimals(1);
        spin->setRange(0.5, 1000);
        spin->setKeyboardTracking(false);
    }
    m_customWidth->setAccessibleName(i18n("Width"));
    m_customHeight->setAccessibleName(i18n("Height"));
    m_unit = new QComboBox(m_customBox);
    m_unit->addItem(i18nc("@item unit", "cm"), 10.0);
    m_unit->addItem(i18nc("@item unit", "mm"), 1.0);
    m_unit->addItem(i18nc("@item unit", "in"), mmPerInch);
    custom->addWidget(m_customWidth);
    custom->addWidget(new QLabel(QStringLiteral("×"), m_customBox));
    custom->addWidget(m_customHeight);
    custom->addWidget(m_unit);
    form->addRow(QString(), m_customBox);

    m_copies = new QSpinBox(m_photoBox);
    m_copies->setRange(1, 99);
    form->addRow(i18n("Copies:"), m_copies);

    m_fill = new QComboBox(m_photoBox);
    m_fill->addItem(i18n("Fill the frame"), false);
    m_fill->addItem(i18n("Whole photo (white edges)"), true);
    m_fill->setToolTip(i18n("Fill the frame crops what does not fit; Whole photo keeps all of it and leaves white edges."));
    form->addRow(i18n("Fit:"), m_fill);

    auto *frameButtons = new QHBoxLayout;
    m_turn = new QToolButton(m_photoBox);
    m_turn->setIcon(QIcon::fromTheme(QStringLiteral("object-rotate-right")));
    m_turn->setText(i18n("Turn Frame"));
    m_turn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_turn->setToolTip(i18n("Switch the frame between portrait and landscape"));
    m_crop = new QPushButton(QIcon::fromTheme(QStringLiteral("transform-crop")), i18n("Adjust Crop"), m_photoBox);
    m_crop->setCheckable(true);
    m_crop->setToolTip(i18n("Drag the photo inside its frame and zoom with the mouse wheel (or double-click the photo)"));
    frameButtons->addWidget(m_turn);
    frameButtons->addWidget(m_crop);
    form->addRow(QString(), frameButtons);
    m_quality = new QLabel(m_photoBox);
    m_quality->setWordWrap(true);
    form->addRow(i18n("Quality:"), m_quality);
    m_forAll = new QPushButton(i18n("Use This Size for All"), m_photoBox);
    form->addRow(QString(), m_forAll);
    layout->addWidget(m_photoBox);

    connect(add, &QPushButton::clicked, this, [this]() {
        const QString folder = m_layout.items.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                                                        : QFileInfo(m_layout.items.last().path).absolutePath();
        const QStringList files = QFileDialog::getOpenFileNames(this, i18n("Add Photos"), folder,
                                                                i18n("Photos (*.jpg *.jpeg *.png *.webp *.tif *.tiff *.heic *.heif *.avif *.bmp *.gif "
                                                                     "*.cr2 *.cr3 *.nef *.arw *.dng *.orf *.rw2 *.raf *.pef *.srw);;All files (*)"));
        addPhotos(files);
    });
    connect(m_remove, &QPushButton::clicked, this, &PaneroPrintWindow::removeSelected);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_updating || row < 0 || row >= m_layout.items.size())
            return;
        m_view->selectItem(m_layout.items[row].id);
        refresh();
    });
    connect(m_size, QOverload<int>::of(&QComboBox::activated), this, [this]() {
        sizeChosen();
    });
    connect(m_customWidth, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() {
        customSizeChanged();
    });
    connect(m_customHeight, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() {
        customSizeChanged();
    });
    connect(m_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        refreshPhotoControls();
    });
    connect(m_copies, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int copies) {
        if (m_updating || !current())
            return;
        current()->copies = copies;
        relayout();
    });
    connect(m_fill, QOverload<int>::of(&QComboBox::activated), this, [this]() {
        if (!current())
            return;
        current()->fit = m_fill->currentData().toBool();
        if (current()->fit)
            m_view->setCropping(false);
        relayout();
    });
    connect(m_turn, &QToolButton::clicked, this, [this]() {
        if (!current())
            return;
        current()->landscape = !current()->landscape;
        current()->zoom = 1;
        current()->centre = QPointF(0.5, 0.5);
        relayout();
    });
    connect(m_crop, &QPushButton::clicked, this, [this]() {
        m_view->setCropping(!m_view->cropping());
        m_view->setFocus();
    });
    connect(m_forAll, &QPushButton::clicked, this, &PaneroPrintWindow::useForAll);
}

void PaneroPrintWindow::buildOutputColumn(QWidget *column)
{
    auto *layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(i18nc("@title", "Output"), column);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    layout->addWidget(title);
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    m_target = new QComboBox(column);
    m_target->addItem(QIcon::fromTheme(QStringLiteral("application-pdf")), i18n("PDF File"), QStringLiteral("pdf"));
    m_target->addItem(QIcon::fromTheme(QStringLiteral("image-jpeg")), i18n("Images for a Photo Service"), QStringLiteral("images"));
    form->addRow(i18n("Print to:"), m_target);

    m_imagesBox = new QWidget(column);
    auto *images = new QVBoxLayout(m_imagesBox);
    images->setContentsMargins(0, 0, 0, 0);
    m_imagesMode = new QComboBox(m_imagesBox);
    m_imagesMode->addItem(i18n("Each photo as its own file"), false);
    m_imagesMode->addItem(i18n("Each sheet as one image"), true);
    images->addWidget(m_imagesMode);
    auto *imagesNote = new QLabel(i18n("JPEG files at their exact print sizes and 300 ppi, ready to upload to a photo printing service."),
                                  m_imagesBox);
    imagesNote->setWordWrap(true);
    imagesNote->setForegroundRole(QPalette::PlaceholderText);
    images->addWidget(imagesNote);
    form->addRow(m_imagesBox);

    m_paper = new QComboBox(column);
    form->addRow(i18n("Paper:"), m_paper);
    m_orientation = new QComboBox(column);
    m_orientation->addItem(QIcon::fromTheme(QStringLiteral("view-split-top-bottom")), i18n("Portrait"), false);
    m_orientation->addItem(QIcon::fromTheme(QStringLiteral("view-split-left-right")), i18n("Landscape"), true);
    form->addRow(i18n("Orientation:"), m_orientation);
    m_borderless = new QCheckBox(i18n("Borderless (to the edges)"), column);
    m_borderless->setToolTip(i18n("Offered when the printer can print to the edges of this paper"));
    form->addRow(m_borderless);
    m_margin = new QDoubleSpinBox(column);
    m_margin->setDecimals(0);
    m_margin->setRange(0, 50);
    m_margin->setSuffix(i18nc("@item unit suffix", " mm"));
    m_margin->setKeyboardTracking(false);
    form->addRow(i18n("Margins:"), m_margin);
    m_marginNote = new QLabel(column);
    m_marginNote->setWordWrap(true);
    m_marginNote->setForegroundRole(QPalette::PlaceholderText);
    form->addRow(m_marginNote);
    m_spacing = new QDoubleSpinBox(column);
    m_spacing->setDecimals(0);
    m_spacing->setRange(0, 30);
    m_spacing->setSuffix(i18nc("@item unit suffix", " mm"));
    m_spacing->setKeyboardTracking(false);
    form->addRow(i18n("Space between photos:"), m_spacing);
    m_guides = new QCheckBox(i18n("Cut guides"), column);
    m_guides->setToolTip(i18n("Thin marks at the corners of each photo, where to cut"));
    form->addRow(m_guides);
    layout->addLayout(form);
    m_arrange = new QPushButton(QIcon::fromTheme(QStringLiteral("view-grid")), i18n("Arrange Again"), column);
    m_arrange->setToolTip(i18n("Place all photos again, as few sheets as possible"));
    layout->addWidget(m_arrange);
    layout->addStretch();
    auto *test = new QPushButton(i18n("Print a Test Sheet…"), column);
    test->setFlat(true);
    test->setToolTip(i18n("A sheet with 10 cm rulers to check that the printer prints at the exact size"));
    layout->addWidget(test);

    connect(m_target, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_updating)
            targetChanged();
    });
    connect(m_paper, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (!m_updating)
            paperChanged();
    });
    connect(m_borderless, &QCheckBox::toggled, this, [this]() {
        if (!m_updating)
            paperChanged();
    });
    connect(m_orientation, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (m_updating)
            return;
        m_layout.landscapePaper = m_orientation->currentData().toBool();
        m_layout.manual = false;
        relayout();
    });
    connect(m_margin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double mm) {
        if (m_updating)
            return;
        m_layout.marginMm = mm;
        relayout();
    });
    connect(m_spacing, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double mm) {
        if (m_updating)
            return;
        m_layout.spacingMm = mm;
        relayout();
    });
    connect(m_guides, &QCheckBox::toggled, this, [this](bool on) {
        m_layout.cutGuides = on;
        refresh();
    });
    connect(m_imagesMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        refreshStatus();
    });
    connect(m_arrange, &QPushButton::clicked, this, [this]() {
        m_layout.arrange();
        trace(QStringLiteral("arranged"));
        refresh();
    });
    connect(test, &QPushButton::clicked, this, &PaneroPrintWindow::printTestSheet);
}

void PaneroPrintWindow::loadSettings()
{
    const KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    m_updating = true;
    m_rememberedTarget = group.readEntry("Target", QString());
    m_rememberedPaper = group.readEntry("Paper", QStringLiteral("A4"));
    m_layout.landscapePaper = group.readEntry("Landscape Paper", false);
    m_orientation->setCurrentIndex(m_layout.landscapePaper ? 1 : 0);
    m_layout.marginMm = group.readEntry("Margin", 5.0);
    m_margin->setValue(m_layout.marginMm);
    m_layout.spacingMm = group.readEntry("Spacing", 3.0);
    m_spacing->setValue(m_layout.spacingMm);
    m_layout.cutGuides = group.readEntry("Cut Guides", true);
    m_guides->setChecked(m_layout.cutGuides);
    m_imagesMode->setCurrentIndex(group.readEntry("Images As Sheets", false) ? 1 : 0);
    m_borderless->setChecked(group.readEntry("Borderless", false));
    const int target = m_target->findData(m_rememberedTarget);
    if (target >= 0)
        m_target->setCurrentIndex(target);
    m_updating = false;
}

void PaneroPrintWindow::saveSettings()
{
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    group.writeEntry("Target", m_target->currentData().toString());
    group.writeEntry("Paper", selectedPaper().key.section(QStringLiteral(".Borderless"), 0, 0));
    group.writeEntry("Landscape Paper", m_layout.landscapePaper);
    group.writeEntry("Margin", m_layout.marginMm);
    group.writeEntry("Spacing", m_layout.spacingMm);
    group.writeEntry("Cut Guides", m_layout.cutGuides);
    group.writeEntry("Images As Sheets", m_imagesMode->currentIndex() == 1);
    group.writeEntry("Borderless", m_borderless->isChecked());
    if (const PaneroPrintItem *item = current())
        group.writeEntry("Photo Size", item->sizeKey == QLatin1String("custom") ? QStringLiteral("10x15") : item->sizeKey);
    group.sync();
}

void PaneroPrintWindow::closeEvent(QCloseEvent *event)
{
    if (m_busy) {
        // Finish or cancel first: the work holds the layout.
        m_cancel.storeRelease(1);
        event->ignore();
        return;
    }
    saveSettings();
    QWidget::closeEvent(event);
}

PaneroPrintWindow::Target PaneroPrintWindow::target() const
{
    Target t;
    const QString data = m_target->currentData().toString();
    t.pdf = data == QLatin1String("pdf");
    t.images = data == QLatin1String("images");
    if (data.startsWith(QLatin1String("printer:")))
        t.printer = data.mid(8);
    return t;
}

void PaneroPrintWindow::targetChanged()
{
    const Target t = target();
    m_imagesBox->setVisible(t.images);
    if (t.printer.isEmpty()) {
        setPapers(PaneroPrintSizes::papers(), QStringLiteral("A4"));
    } else if (m_printerPapers.contains(t.printer)) {
        setPapers(m_printerPapers.value(t.printer), QString());
    } else {
        m_paper->setEnabled(false);
        const QString printer = t.printer;
        auto *watcher = new QFutureWatcher<QPair<QVector<PaneroPrintPaper>, QString>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, printer]() {
            const auto result = watcher->result();
            watcher->deleteLater();
            m_printerPapers.insert(printer, result.first);
            m_paper->setEnabled(true);
            if (target().printer == printer)
                setPapers(result.first, result.second);
        });
        watcher->setFuture(QtConcurrent::run([printer]() {
            QString defaultKey;
            const auto papers = printerPapers(printer, &defaultKey);
            return qMakePair(papers, defaultKey);
        }));
    }
    m_go->setText(t.pdf ? i18n("Save PDF…") : (t.images ? i18n("Save Images…") : i18n("Print…")));
    m_go->setIcon(QIcon::fromTheme(t.pdf ? QStringLiteral("document-save") : (t.images ? QStringLiteral("document-save") : QStringLiteral("document-print"))));
    refreshStatus();
}

void PaneroPrintWindow::setPapers(const QVector<PaneroPrintPaper> &papers, const QString &defaultKey)
{
    m_papers = papers;
    m_updating = true;
    const QString wanted = m_rememberedPaper.isEmpty() ? defaultKey : m_rememberedPaper;
    m_paper->clear();
    for (const auto &paper : papers) {
        if (paper.borderless)
            continue;
        const QSizeF mm = paper.mm;
        m_paper->addItem(QStringLiteral("%1  (%2)").arg(paper.label, PaneroPrintSizes::label(mm)), paper.key);
    }
    int index = m_paper->findData(wanted);
    if (index < 0)
        index = m_paper->findData(defaultKey);
    if (index < 0)
        index = m_paper->findData(QStringLiteral("A4"));
    m_paper->setCurrentIndex(std::max(0, index));
    m_updating = false;
    paperChanged();
}

QString PaneroPrintWindow::borderlessTwin() const
{
    const QString key = m_paper->currentData().toString();
    for (const auto &paper : m_papers)
        if (paper.borderless && paper.key.section(QLatin1Char('.'), 0, 0) == key.section(QLatin1Char('.'), 0, 0)
            && std::fabs(paper.mm.width() - selectedPaper().mm.width()) < 1)
            return paper.key;
    return QString();
}

PaneroPrintPaper PaneroPrintWindow::selectedPaper() const
{
    const QString key = m_paper->currentData().toString();
    for (const auto &paper : m_papers)
        if (paper.key == key)
            return paper;
    return m_papers.isEmpty() ? PaneroPrintSizes::papers().first() : m_papers.first();
}

void PaneroPrintWindow::paperChanged()
{
    PaneroPrintPaper paper = selectedPaper();
    m_rememberedPaper = paper.key;
    const QString twin = borderlessTwin();
    const Target t = target();
    // PDF and images have no printer edge; Borderless there means no margin.
    const bool canBorderless = !twin.isEmpty() || t.printer.isEmpty();
    m_borderless->setEnabled(canBorderless);
    if (canBorderless && m_borderless->isChecked()) {
        if (!twin.isEmpty()) {
            for (const auto &p : m_papers)
                if (p.key == twin)
                    paper = p;
        } else {
            paper.borderless = true;
            paper.minimumMargins = QMarginsF();
        }
    }
    m_layout.paper = paper;
    m_margin->setEnabled(!paper.borderless);
    const double minimum = std::max({paper.minimumMargins.left(), paper.minimumMargins.top(), paper.minimumMargins.right(),
                                     paper.minimumMargins.bottom()});
    if (paper.borderless)
        m_marginNote->setText(i18n("No margins: the photos may reach the edges."));
    else if (minimum > 0.05)
        m_marginNote->setText(i18n("This printer needs at least %1 mm.", QLocale().toString(std::ceil(minimum * 10) / 10, 'f', 1)));
    else
        m_marginNote->setText(QString());
    m_marginNote->setVisible(!m_marginNote->text().isEmpty());
    trace(QStringLiteral("paper %1 borderless=%2").arg(paper.key).arg(paper.borderless));
    relayout();
}

void PaneroPrintWindow::addPhotos(const QStringList &paths)
{
    const KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    const QString sizeKey = group.readEntry("Photo Size", QStringLiteral("10x15"));
    QSizeF sizeMm(100, 150);
    for (const auto &preset : PaneroPrintSizes::photoSizes())
        if (preset.key == sizeKey)
            sizeMm = preset.mm;
    int skipped = 0;
    int first = 0;
    for (const QString &path : paths) {
        // By name only: no file access here (cloud and network folders, D-018).
        if (!canPrint(path)) {
            ++skipped;
            continue;
        }
        const int id = m_layout.addItem(path, QSize(), sizeKey, sizeMm);
        if (!first)
            first = id;
        ++m_loading;
        // A preview for the sheet and the photo's size, in the background.
        auto *watcher = new QFutureWatcher<PaneroPrintRender::Photo>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, id]() {
            const PaneroPrintRender::Photo photo = watcher->result();
            watcher->deleteLater();
            --m_loading;
            PaneroPrintItem *item = m_layout.item(id);
            if (!item)
                return;
            if (photo.image.isNull()) {
                m_notice->setType(PaneroPrintNotice::Warning);
                m_notice->setText(photo.error);
                m_notice->show();
                trace(QStringLiteral("unreadable %1").arg(id));
                m_layout.removeItem(id);
                relayout();
                return;
            }
            item->pixels = photo.pixels;
            item->landscape = photo.pixels.width() > photo.pixels.height();
            m_view->setPreviewImage(id, photo.image);
            // Centred in a square, so every name starts at the same place.
            QImage square(96, 96, QImage::Format_ARGB32_Premultiplied);
            square.fill(Qt::transparent);
            const QImage small = photo.image.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QPainter painter(&square);
            painter.drawImage((96 - small.width()) / 2, (96 - small.height()) / 2, small);
            painter.end();
            m_thumbnails.insert(id, QIcon(QPixmap::fromImage(square)));
            relayout();
        });
        watcher->setFuture(QtConcurrent::run([path]() {
            return PaneroPrintRender::load(path, QSize(1600, 1600));
        }));
    }
    if (skipped > 0) {
        m_notice->setType(PaneroPrintNotice::Information);
        m_notice->setText(i18np("One file is not a photo and was left out.", "%1 files are not photos and were left out.", skipped));
        m_notice->show();
        trace(QStringLiteral("skipped %1").arg(skipped));
    }
    relayout();
    if (first)
        selectItem(first);
}

PaneroPrintItem *PaneroPrintWindow::current()
{
    const int id = m_view->selectedItem();
    if (id)
        return m_layout.item(id);
    const int row = m_list->currentRow();
    return row >= 0 && row < m_layout.items.size() ? &m_layout.items[row] : nullptr;
}

void PaneroPrintWindow::selectItem(int item)
{
    m_view->selectItem(item);
    refresh();
}

void PaneroPrintWindow::relayout()
{
    m_layout.updatePageItems();
    m_layout.syncPlacements();
    m_view->setSheet(m_view->sheet());
    refresh();
}

void PaneroPrintWindow::refresh()
{
    refreshList();
    refreshPhotoControls();
    const int sheets = m_layout.sheets;
    m_sheetLabel->setText(i18nc("@info", "Sheet %1 of %2", m_view->sheet() + 1, sheets));
    m_previousSheet->setEnabled(m_view->sheet() > 0);
    m_nextSheet->setEnabled(m_view->sheet() + 1 < sheets);
    m_arrange->setEnabled(!m_layout.placements.isEmpty());
    refreshStatus();
    m_view->update();
}

void PaneroPrintWindow::refreshList()
{
    m_updating = true;
    while (m_list->count() > m_layout.items.size())
        delete m_list->takeItem(m_list->count() - 1);
    while (m_list->count() < m_layout.items.size())
        m_list->addItem(new QListWidgetItem);
    const int selected = m_view->selectedItem();
    for (int row = 0; row < m_layout.items.size(); ++row) {
        const PaneroPrintItem &item = m_layout.items[row];
        QListWidgetItem *entry = m_list->item(row);
        QString line = PaneroPrintSizes::label(item.frameMm(), item.sizeKey.endsWith(QLatin1String("in")));
        if (item.sizeKey == QLatin1String("passport"))
            line = i18nc("@item photo size", "Passport photo");
        if (item.copies > 1)
            line = i18nc("@item size and copies of a photo", "%1, %2 copies", line, item.copies);
        const double ppi = item.ppi();
        if (ppi > 0 && ppi < PaneroPrintLayout::softPpi)
            line += QStringLiteral(" · ") + i18nc("@item", "low resolution");
        entry->setText(item.name + QLatin1Char('\n') + line);
        entry->setToolTip(item.path);
        entry->setData(Qt::UserRole, item.id);
        entry->setIcon(m_thumbnails.value(item.id, QIcon::fromTheme(QStringLiteral("image-x-generic"))));
        if (item.id == selected)
            m_list->setCurrentRow(row);
    }
    m_updating = false;
    m_remove->setEnabled(selected != 0);
}

void PaneroPrintWindow::refreshPhotoControls()
{
    const PaneroPrintItem *item = current();
    m_photoBox->setEnabled(item);
    if (!item) {
        m_quality->clear();
        m_customBox->hide();
        return;
    }
    m_updating = true;
    const int index = m_size->findData(item->sizeKey);
    m_size->setCurrentIndex(index >= 0 ? index : m_size->count() - 1);
    const bool custom = item->sizeKey == QLatin1String("custom");
    m_customBox->setVisible(custom);
    if (custom) {
        const double unit = m_unit->currentData().toDouble();
        const QSizeF frame = item->frameMm();
        m_customWidth->setDecimals(unit > 1 ? 2 : 1);
        m_customHeight->setDecimals(unit > 1 ? 2 : 1);
        m_customWidth->setValue(frame.width() / unit);
        m_customHeight->setValue(frame.height() / unit);
    }
    m_copies->setValue(item->copies);
    m_fill->setCurrentIndex(item->fit ? 1 : 0);
    m_crop->setEnabled(!item->fit);
    m_turn->setEnabled(item->sizeKey != QLatin1String("page"));
    m_quality->setText(item->pixels.isEmpty() ? i18n("Reading the photo…") : ppiWords(*item));
    m_updating = false;
}

void PaneroPrintWindow::sizeChosen()
{
    PaneroPrintItem *item = current();
    if (!item)
        return;
    const QString key = m_size->currentData().toString();
    if (key == QLatin1String("custom")) {
        item->sizeKey = key;
        relayout();
        m_customWidth->setFocus();
        return;
    }
    for (const auto &preset : PaneroPrintSizes::photoSizes()) {
        if (preset.key != key)
            continue;
        item->sizeKey = key;
        if (!preset.mm.isEmpty())
            item->sizeMm = preset.mm;
    }
    item->zoom = 1;
    item->centre = QPointF(0.5, 0.5);
    trace(QStringLiteral("size %1").arg(key));
    relayout();
}

void PaneroPrintWindow::customSizeChanged()
{
    PaneroPrintItem *item = current();
    if (m_updating || !item)
        return;
    const double unit = m_unit->currentData().toDouble();
    const QSizeF frame(m_customWidth->value() * unit, m_customHeight->value() * unit);
    item->sizeKey = QStringLiteral("custom");
    item->sizeMm = frame.width() <= frame.height() ? frame : frame.transposed();
    item->landscape = frame.width() > frame.height();
    trace(QStringLiteral("custom %1x%2").arg(frame.width()).arg(frame.height()));
    relayout();
}

void PaneroPrintWindow::useForAll()
{
    const PaneroPrintItem *item = current();
    if (!item)
        return;
    const PaneroPrintItem model = *item;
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
    relayout();
}

void PaneroPrintWindow::shrinkToFit()
{
    m_layout.shrinkToFit();
    trace(QStringLiteral("shrunk"));
    relayout();
}

void PaneroPrintWindow::removeSelected()
{
    const int id = m_view->selectedItem();
    if (!id)
        return;
    trace(QStringLiteral("removed %1").arg(id));
    m_view->setCropping(false);
    m_layout.removeItem(id);
    relayout();
    if (!m_layout.items.isEmpty())
        selectItem(m_layout.items.first().id);
    else
        refresh();
}

void PaneroPrintWindow::refreshStatus()
{
    if (m_busy)
        return;
    const Target t = target();
    m_go->setEnabled(false);
    QString status;
    // Problems first; each with its way out.
    m_notice->clearActions();
    if (m_layout.items.isEmpty()) {
        m_status->setText(i18n("Add the photos you want to print."));
        if (m_notice->type() != PaneroPrintNotice::Information)
            m_notice->hide();
        trace(QStringLiteral("status empty"));
        return;
    }
    if (m_loading > 0) {
        m_status->setText(i18n("Reading the photos…"));
        return;
    }
    const QRectF area = m_layout.printableMm();
    QStringList tooLarge, misplaced;
    for (int i = 0; i < m_layout.placements.size(); ++i) {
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
    if (!tooLarge.isEmpty()) {
        problem = tooLarge.size() == 1
            ? i18n("%1 is larger than the area the printer can print (%2). Nothing was made smaller.", tooLarge.first(),
                   PaneroPrintSizes::label(area.size()))
            : i18n("%1 photos are larger than the area the printer can print (%2). Nothing was made smaller.", tooLarge.size(),
                   PaneroPrintSizes::label(area.size()));
        const bool canBorderless = !m_layout.paper.borderless && m_borderless->isEnabled();
        if (canBorderless) {
            auto *borderless = new QAction(i18n("Print Borderless"), m_notice);
            connect(borderless, &QAction::triggered, this, [this]() {
                m_borderless->setChecked(true);
            });
            m_notice->addButton(borderless);
        }
        auto *shrink = new QAction(i18n("Make It Fit"), m_notice);
        shrink->setToolTip(i18n("Use the largest size of the same shape that fits on the paper"));
        connect(shrink, &QAction::triggered, this, &PaneroPrintWindow::shrinkToFit);
        m_notice->addButton(shrink);
    } else if (!misplaced.isEmpty()) {
        problem = misplaced.size() == 1 ? i18n("%1 overlaps another photo or reaches into the margin.", misplaced.first())
                                        : i18n("%1 photos overlap others or reach into the margin.", misplaced.size());
        auto *arrange = new QAction(QIcon::fromTheme(QStringLiteral("view-grid")), i18n("Arrange Again"), m_notice);
        connect(arrange, &QAction::triggered, this, [this]() {
            m_layout.arrange();
            refresh();
        });
        m_notice->addButton(arrange);
    }
    if (!problem.isEmpty()) {
        m_notice->setType(PaneroPrintNotice::Error);
        m_notice->setText(problem);
        m_notice->show();
    } else {
        QStringList soft;
        int blurry = 0;
        for (const auto &item : m_layout.items) {
            if (item.ppi() > 0 && item.ppi() < PaneroPrintLayout::softPpi) {
                soft << item.name;
                blurry += item.ppi() < PaneroPrintLayout::blurryPpi;
            }
        }
        if (!soft.isEmpty()) {
            m_notice->setType(PaneroPrintNotice::Warning);
            if (soft.size() == 1)
                m_notice->setText(blurry ? i18n("%1 has too few pixels for this size and will look blurry. A smaller size prints sharper.", soft.first())
                                         : i18n("%1 has few pixels for this size and may look soft. A smaller size prints sharper.", soft.first()));
            else
                m_notice->setText(blurry ? i18n("%1 photos have too few pixels for their sizes and may look blurry. Smaller sizes print sharper.", soft.size())
                                         : i18n("%1 photos have few pixels for their sizes and may look soft. Smaller sizes print sharper.", soft.size()));
            m_notice->show();
        } else if (m_notice->type() != PaneroPrintNotice::Information && m_notice->type() != PaneroPrintNotice::Positive) {
            m_notice->hide();
        }
    }
    int copies = 0;
    for (const auto &item : m_layout.items)
        copies += item.copies;
    if (t.images && m_imagesMode->currentIndex() == 0) {
        status = i18np("One photo, saved at its exact size.", "%1 photos, each saved at its exact size.", m_layout.items.size());
    } else {
        status = i18ncp("@info %1 photos on %2 sheets", "%1 photo", "%1 photos", copies) + QLatin1Char(' ')
            + i18ncp("@info %1 photos on %2 sheets", "on %1 sheet", "on %1 sheets", m_layout.sheets);
        if (problem.isEmpty())
            status += QStringLiteral(" · ") + i18n("all at their exact sizes");
    }
    m_status->setText(status);
    m_go->setEnabled(problem.isEmpty() && !m_layout.placements.isEmpty());
    traceGeometry();
    trace(QStringLiteral("status items=%1 sheets=%2 printable=%3 low=%4 problem=%5")
              .arg(m_layout.items.size())
              .arg(m_layout.sheets)
              .arg(problem.isEmpty())
              .arg(m_layout.lowResolution().size())
              .arg(problem.isEmpty() ? QStringLiteral("none") : problem));
}

void PaneroPrintWindow::setBusy(bool busy)
{
    m_busy = busy;
    m_progress->setVisible(busy);
    m_cancelButton->setVisible(busy);
    m_go->setEnabled(!busy);
    for (QWidget *w : {static_cast<QWidget *>(m_photoBox), static_cast<QWidget *>(m_list), static_cast<QWidget *>(m_target),
                       static_cast<QWidget *>(m_paper), static_cast<QWidget *>(m_view), static_cast<QWidget *>(m_arrange)})
        w->setEnabled(!busy);
    if (!busy)
        refresh();
}

void PaneroPrintWindow::runOutput(const QString &what, const std::function<QString(const std::function<bool(int, int)> &)> &work,
                                  const std::function<void()> &done)
{
    setBusy(true);
    m_cancel.storeRelease(0);
    m_status->setText(what);
    m_progress->setRange(0, std::max(1, int(m_layout.items.size())));
    m_progress->setValue(0);
    QPointer<PaneroPrintWindow> self(this);
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, done]() {
        const QString error = watcher->result();
        watcher->deleteLater();
        setBusy(false);
        if (!error.isEmpty()) {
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

void PaneroPrintWindow::showResult(const QString &text, const QString &openPath)
{
    m_notice->clearActions();
    m_notice->setType(PaneroPrintNotice::Positive);
    m_notice->setText(text);
    if (!openPath.isEmpty()) {
        auto *open = new QAction(QIcon::fromTheme(QStringLiteral("document-open")), i18n("Open"), m_notice);
        connect(open, &QAction::triggered, this, [openPath]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(openPath));
        });
        m_notice->addButton(open);
    }
    m_notice->show();
}

void PaneroPrintWindow::go()
{
    m_view->setCropping(false);
    if (!m_layout.printable())
        return;
    const Target t = target();
    const PaneroPrintLayout layout = m_layout; // the work uses its own copy
    const QString folder = QFileInfo(m_layout.items.first().path).absolutePath();
    // Saving next to the photos, unless they are on a slow drive (no file
    // access in the GUI thread there, D-018) or the folder is read-only.
    const bool writable = !PaneroSlowPaths::isSlowPath(folder) && QFileInfo(folder).isWritable();
    const QString startFolder = writable ? folder : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString testFile = qEnvironmentVariable("PANERO_PRINT_TEST_FILE");

    if (t.pdf) {
        const QString suggested = PaneroPrintRender::freeName(startFolder, i18nc("@info file name", "Photos to print"), QStringLiteral("pdf"));
        const QString file = !testFile.isEmpty() ? testFile
                                                 : QFileDialog::getSaveFileName(this, i18n("Save PDF"), suggested, i18n("PDF files (*.pdf)"));
        if (file.isEmpty())
            return;
        runOutput(i18n("Saving the PDF…"), [layout, file](const PaneroPrintRender::Progress &progress) {
            return PaneroPrintRender::writePdf(layout, file, progress);
        }, [this, file]() {
            trace(QStringLiteral("saved pdf %1").arg(file));
            showResult(i18n("Saved %1. Print it at the actual size (100 %, no \"Fit to page\").", QFileInfo(file).fileName()), file);
        });
        return;
    }
    if (t.images) {
        const QString testFolder = qEnvironmentVariable("PANERO_PRINT_TEST_FOLDER");
        const QString chosen = !testFolder.isEmpty() ? testFolder : QFileDialog::getExistingDirectory(this, i18n("Save Images In"), startFolder);
        if (chosen.isEmpty())
            return;
        const bool sheets = m_imagesMode->currentIndex() == 1;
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
    QPrintDialog dialog(printer.data(), this);
    dialog.setWindowTitle(i18nc("@title:window", "Print"));
    dialog.setOption(QAbstractPrintDialog::PrintToFile, false);
    dialog.setOption(QAbstractPrintDialog::PrintPageRange, false);
    dialog.setOption(QAbstractPrintDialog::PrintSelection, false);
    if (dialog.exec() != QDialog::Accepted)
        return;
    // A different paper or printer chosen there: the layout follows, and
    // the user checks it before printing.
    const QString chosenKey = printer->pageLayout().pageSize().key();
    const bool chosenLandscape = printer->pageLayout().orientation() == QPageLayout::Landscape;
    if (printer->printerName() != t.printer || chosenKey != layout.paper.pageSize().key() || chosenLandscape != layout.landscapePaper) {
        m_updating = true;
        int index = m_target->findData(QStringLiteral("printer:") + printer->printerName());
        if (index >= 0)
            m_target->setCurrentIndex(index);
        m_rememberedPaper = chosenKey.section(QStringLiteral(".Borderless"), 0, 0);
        m_borderless->setChecked(chosenKey.endsWith(QLatin1String(".Borderless")));
        m_orientation->setCurrentIndex(chosenLandscape ? 1 : 0);
        m_layout.landscapePaper = chosenLandscape;
        m_updating = false;
        targetChanged();
        m_notice->setType(PaneroPrintNotice::Information);
        m_notice->setText(i18n("The print settings use another paper. The sheet was arranged for it: check it and press Print again."));
        m_notice->show();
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

void PaneroPrintWindow::printTestSheet()
{
    const Target t = target();
    PaneroPrintLayout layout = m_layout;
    if (t.printer.isEmpty()) {
        const QString start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString suggested = PaneroPrintRender::freeName(start, i18nc("@info file name", "Print test"), QStringLiteral("pdf"));
        const QString testFile = qEnvironmentVariable("PANERO_PRINT_TEST_FILE");
        const QString file = !testFile.isEmpty() ? testFile : QFileDialog::getSaveFileName(this, i18n("Save Test Sheet"), suggested, i18n("PDF files (*.pdf)"));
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
        m_notice->setType(PaneroPrintNotice::Error);
        m_notice->setText(i18n("Could not write %1.", file));
        m_notice->show();
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    printer.setPrinterName(t.printer);
    PaneroPrintRender::setUpPrinter(&printer, layout);
    QPrintDialog dialog(&printer, this);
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

void PaneroPrintWindow::traceGeometry() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE") || !isVisible())
        return;
    // Screen centres of the controls and photos, for the window test.
    const auto centre = [](const QWidget *w) {
        const QPoint c = w->mapToGlobal(w->rect().center());
        return QStringLiteral("%1,%2").arg(c.x()).arg(c.y());
    };
    QStringList photos;
    for (int i = 0; i < m_layout.placements.size(); ++i) {
        if (m_layout.placements[i].sheet != m_view->sheet())
            continue;
        const QRect r = m_view->widgetRect(i).toAlignedRect();
        const QPoint at = m_view->mapToGlobal(r.topLeft());
        photos << QStringLiteral("%1:%2,%3,%4,%5").arg(m_layout.placements[i].item).arg(at.x()).arg(at.y()).arg(r.width()).arg(r.height());
    }
    trace(QStringLiteral("geometry target=%1 paper=%2 size=%3 margin=%4 arrange=%5 go=%6 photos=%7")
              .arg(centre(m_target), centre(m_paper), centre(m_size), centre(m_margin), centre(m_arrange), centre(m_go),
                   photos.join(QLatin1Char('|'))));
}

void PaneroPrintWindow::trace(const QString &what) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: print %s\n", qPrintable(what));
}
