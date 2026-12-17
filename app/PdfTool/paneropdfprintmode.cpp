/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfprintmode.h"

#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolicons.h"

#include <KAcceleratorManager>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QPageSize>
#include <QPrinterInfo>
#include <QProcess>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <cmath>

using namespace PaneroPdfPrintJob;

namespace
{
KConfigGroup printSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("PDF Print"));
}

QSizeF portrait(const QSizeF &size)
{
    return size.width() <= size.height() ? size : size.transposed();
}

/// The papers offered as chips when the printer has them; the rest are under More….
struct CommonPaper {
    QString id; ///< for the chip's object name
    QString label;
    QSizeF mm;
};
QVector<CommonPaper> commonPapers()
{
    return {{QStringLiteral("A4"), i18nc("@item paper", "A4"), QSizeF(210, 297)},
            {QStringLiteral("Letter"), i18nc("@item paper", "Letter"), QSizeF(215.9, 279.4)},
            {QStringLiteral("A3"), i18nc("@item paper", "A3"), QSizeF(297, 420)},
            {QStringLiteral("A5"), i18nc("@item paper", "A5"), QSizeF(148, 210)},
            {QStringLiteral("Legal"), i18nc("@item paper", "Legal"), QSizeF(215.9, 355.6)}};
}

/// "x,y" of @p widget's centre on the screen, for the window tests.
QString centreOf(const QWidget *widget)
{
    const QPoint centre = widget->mapToGlobal(widget->rect().center());
    return QStringLiteral("%1,%2").arg(centre.x()).arg(centre.y());
}

QString findProgram(const char *name)
{
    return QStandardPaths::findExecutable(QString::fromLatin1(name));
}
}

PaneroPdfPrintMode::PaneroPdfPrintMode(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
    buildBar(window);
    buildPanel();
    const KConfigGroup settings = printSettings();
    m_rememberedPrinter = settings.readEntry("Printer", QString());
    m_paperKey = settings.readEntry("Paper", QString());
    m_sides->setCurrent(settings.readEntry("Both Sides", false) ? 1 : 0);
    m_shortEdge->setChecked(settings.readEntry("Short Edge", false));
    m_size->setCurrent(settings.readEntry("Fit To Paper", true) ? 0 : 1);
}

PaneroPdfPrintMode::~PaneroPdfPrintMode()
{
    if (m_process) {
        // lp hands the file over in a moment; it is left to finish on its own.
        m_process->disconnect(this);
        m_process->setParent(nullptr);
        QObject::connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), m_process, &QObject::deleteLater);
    }
    delete m_copyFolder;
}

void PaneroPdfPrintMode::trace(const QString &text) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: pdf print %s", qPrintable(text));
}

// ---- building -----------------------------------------------------------

void PaneroPdfPrintMode::buildBar(QMainWindow *window)
{
    // As Print in Photos: Close on the left, the title in the middle, the
    // main button on the right.
    m_bar = new PaneroModeBar(i18n("Print"), QStringLiteral("pdfPrintBar"), window);
    auto *close = new QAction(PaneroToolIcons::icon(QStringLiteral("window-close")), i18n("Close"), this);
    close->setToolTip(i18n("Leave Print (Esc)"));
    m_bar->addButton(close, Qt::ToolButtonTextBesideIcon);
    m_bar->addStretch();
    m_title = m_bar->addTitle();
    m_bar->addStretch();
    m_printAction = new QAction(PaneroToolIcons::icon(QStringLiteral("document-print")), i18n("Print"), this);
    m_printAction->setToolTip(i18n("Send the pages to the printer (Ctrl+P)"));
    m_bar->addPrimary(m_printAction);
    connect(close, &QAction::triggered, this, &PaneroPdfPrintMode::leaveRequested);
    connect(m_printAction, &QAction::triggered, this, &PaneroPdfPrintMode::print);
}

void PaneroPdfPrintMode::buildPanel()
{
    m_panel = new QWidget;
    m_panel->setObjectName(QStringLiteral("pdfPrintPanel"));
    m_panel->setMinimumWidth(300);
    m_panel->setMaximumWidth(340);
    auto *outer = new QVBoxLayout(m_panel);
    outer->setContentsMargins(0, 10, 0, 10);
    outer->setSpacing(6);

    auto *page = new QWidget;
    auto *sections = new QVBoxLayout(page);
    sections->setContentsMargins(14, 4, 14, 14);
    sections->setSpacing(6);
    const auto changed = [this]() {
        if (m_updating)
            return;
        m_notice->hide();
        refresh();
    };

    // Print to
    sections->addWidget(paneroSectionTitle(i18n("Print to"), page));
    m_printer = new QComboBox(page);
    m_printer->setObjectName(QStringLiteral("pdfPrintPrinter"));
    m_printer->setAccessibleName(i18n("Print to"));
    sections->addWidget(m_printer);
    m_printerNote = new QLabel(page);
    m_printerNote->setWordWrap(true);
    m_printerNote->setForegroundRole(QPalette::PlaceholderText);
    m_printerNote->hide();
    sections->addWidget(m_printerNote);
    connect(m_printer, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (m_updating)
            return;
        m_rememberedPrinter = m_printer->currentData().toString();
        m_notice->hide();
        printerChanged();
    });

    // Pages
    sections->addWidget(paneroSectionTitle(i18n("Pages"), page));
    m_pages = new PaneroSegmented(page);
    m_pages->setObjectName(QStringLiteral("pdfPrintPages"));
    m_pages->addOption(i18nc("@option pages to print", "All"), i18n("Every page of the PDF"));
    m_pages->addOption(i18nc("@option pages to print", "This Page"), i18n("The page being read"));
    m_pages->addOption(i18nc("@option pages to print", "Range"), i18n("The pages you write, for example 1-3, 5, 8-"));
    sections->addWidget(m_pages);
    m_range = new QLineEdit(page);
    m_range->setObjectName(QStringLiteral("pdfPrintRange"));
    m_range->setAccessibleName(i18n("Pages to print"));
    m_range->setPlaceholderText(i18n("For example 1-3, 5, 8-"));
    m_range->setClearButtonEnabled(true);
    m_range->hide();
    sections->addWidget(m_range);
    m_rangeNote = new QLabel(page);
    m_rangeNote->setObjectName(QStringLiteral("pdfPrintRangeNote"));
    m_rangeNote->setWordWrap(true);
    QPalette warning = m_rangeNote->palette();
    warning.setColor(QPalette::WindowText, QColor(218, 68, 83));
    m_rangeNote->setPalette(warning);
    m_rangeNote->hide();
    sections->addWidget(m_rangeNote);
    connect(m_pages, &PaneroSegmented::currentChanged, this, [this, changed](int index) {
        m_range->setVisible(index == 2);
        if (index == 2 && !m_updating) {
            m_range->setFocus();
            m_range->selectAll();
        }
        changed();
        traceGeometry();
    });
    connect(m_range, &QLineEdit::textChanged, this, changed);
    connect(m_range, &QLineEdit::returnPressed, this, &PaneroPdfPrintMode::print);

    // Copies
    sections->addWidget(paneroSectionTitle(i18n("Copies"), page));
    m_copies = new QSpinBox(page);
    m_copies->setObjectName(QStringLiteral("pdfPrintCopies"));
    m_copies->setAccessibleName(i18n("Copies"));
    m_copies->setRange(1, 999);
    m_copies->setMaximumWidth(90);
    paneroStyleField(m_copies);
    sections->addWidget(m_copies, 0, Qt::AlignLeft);
    connect(m_copies, QOverload<int>::of(&QSpinBox::valueChanged), this, changed);

    // Sides, when the printer prints on both
    m_sidesBox = new QWidget(page);
    auto *sides = new QVBoxLayout(m_sidesBox);
    sides->setContentsMargins(0, 0, 0, 0);
    sides->setSpacing(6);
    sides->addWidget(paneroSectionTitle(i18n("Sides"), m_sidesBox));
    m_sides = new PaneroSegmented(m_sidesBox);
    m_sides->setObjectName(QStringLiteral("pdfPrintSides"));
    m_sides->addOption(i18n("One Side"));
    m_sides->addOption(i18n("Both Sides"), i18n("Print on both sides of the paper"));
    sides->addWidget(m_sides);
    m_shortEdge = new QCheckBox(i18n("Flip on the short edge"), m_sidesBox);
    m_shortEdge->setToolTip(i18n("For pages turned upwards, like a calendar; landscape pages often are"));
    m_shortEdge->hide();
    sides->addWidget(m_shortEdge);
    m_sidesBox->hide();
    sections->addWidget(m_sidesBox);
    connect(m_sides, &PaneroSegmented::currentChanged, this, [this, changed](int index) {
        m_shortEdge->setVisible(index == 1);
        changed();
        traceGeometry();
    });
    connect(m_shortEdge, &QCheckBox::toggled, this, changed);

    // Paper
    m_paperBox = new QWidget(page);
    auto *paper = new QVBoxLayout(m_paperBox);
    paper->setContentsMargins(0, 0, 0, 0);
    paper->setSpacing(6);
    paper->addWidget(paneroSectionTitle(i18n("Paper"), m_paperBox));
    m_paperGrid = new QGridLayout;
    m_paperGrid->setSpacing(6);
    paper->addLayout(m_paperGrid);
    m_morePapers = new PaneroChip(i18nc("@item paper", "More…"), m_paperBox);
    m_morePapers->setObjectName(QStringLiteral("pdfPrintMorePapers"));
    m_morePapers->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_morePapers->setToolTip(i18n("All papers of the printer"));
    connect(m_morePapers, &QToolButton::clicked, this, [this]() {
        const int index = m_printer->currentIndex();
        if (index < 0 || index >= m_printers.size())
            return;
        QMenu menu(m_morePapers);
        for (const Paper &p : qAsConst(m_printers[index].papers)) {
            QAction *action = menu.addAction(p.label);
            action->setData(p.key);
            action->setCheckable(true);
            action->setChecked(p.key == m_paperKey);
        }
        QAction *chosen = menu.exec(m_morePapers->mapToGlobal(QPoint(0, m_morePapers->height())));
        if (chosen)
            choosePaper(chosen->data().toString());
        else
            setPaperChips();
    });
    m_paperBox->hide();
    sections->addWidget(m_paperBox);

    // Size
    sections->addWidget(paneroSectionTitle(i18n("Size"), page));
    m_size = new PaneroSegmented(page);
    m_size->setObjectName(QStringLiteral("pdfPrintSize"));
    m_size->addOption(i18n("Fit to Paper"), i18n("Each page is made smaller or larger to fill the paper"));
    m_size->addOption(i18n("Actual Size"), i18n("Each page is printed at its own size; what is outside the paper is cut off"));
    sections->addWidget(m_size);
    connect(m_size, &PaneroSegmented::currentChanged, this, changed);
    sections->addStretch(1);

    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(page);
    paneroThinScrollBars(area);
    outer->addWidget(area, 1);

    auto *bottom = new QVBoxLayout;
    bottom->setContentsMargins(14, 0, 14, 0);
    m_notice = new PaneroPanelNotice(m_panel);
    bottom->addWidget(m_notice);
    m_summary = new QLabel(m_panel);
    m_summary->setObjectName(QStringLiteral("pdfPrintSummary"));
    m_summary->setWordWrap(true);
    m_summary->setForegroundRole(QPalette::PlaceholderText);
    bottom->addWidget(m_summary);
    outer->addLayout(bottom);
    KAcceleratorManager::setNoAccel(m_panel);
    m_panel->hide();
}

// ---- the printers -------------------------------------------------------

QVector<PaneroPdfPrintMode::Printer> PaneroPdfPrintMode::testPrinters(const QString &spec)
{
    // "Office Laser|duplex|A4,Letter;Photo||A4,A5": for the window tests,
    // which have no printers; the first is the default.
    QVector<Printer> printers;
    for (const QString &entry : spec.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QStringList fields = entry.split(QLatin1Char('|'));
        Printer printer;
        printer.name = fields.value(0).trimmed();
        printer.label = printer.name;
        printer.twoSided = fields.value(1) == QLatin1String("duplex");
        for (const QString &key : fields.value(2).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            for (int id = 0; id <= int(QPageSize::LastPageSize); ++id) {
                const auto pageId = static_cast<QPageSize::PageSizeId>(id);
                if (QPageSize::key(pageId) == key) {
                    printer.papers.append(Paper{key, QPageSize::name(pageId), portrait(QPageSize::size(pageId, QPageSize::Millimeter))});
                    break;
                }
            }
        }
        if (!printer.papers.isEmpty())
            printer.defaultPaper = printer.papers.first().key;
        if (!printer.name.isEmpty())
            printers.append(printer);
    }
    return printers;
}

QVector<PaneroPdfPrintMode::Printer> PaneroPdfPrintMode::readPrinters()
{
    // On a worker: CUPS may ask the network.
    const QString test = qEnvironmentVariable("PANERO_PRINT_TEST_PRINTERS");
    if (!test.isEmpty())
        return testPrinters(test);
    QVector<Printer> printers;
    if (qEnvironmentVariableIsSet("PANERO_PRINT_NO_PRINTERS"))
        return printers;
    QStringList names = QPrinterInfo::availablePrinterNames();
    const QString defaultName = QPrinterInfo::defaultPrinterName();
    if (names.removeOne(defaultName))
        names.prepend(defaultName); // the default printer first
    for (const QString &name : qAsConst(names)) {
        const QPrinterInfo info = QPrinterInfo::printerInfo(name);
        if (info.isNull())
            continue;
        Printer printer;
        printer.name = name;
        printer.label = info.description().isEmpty() ? name : info.description();
        const QList<QPrinter::DuplexMode> duplex = info.supportedDuplexModes();
        printer.twoSided = duplex.contains(QPrinter::DuplexLongSide) || duplex.contains(QPrinter::DuplexShortSide) || duplex.contains(QPrinter::DuplexAuto);
        for (const QPageSize &size : info.supportedPageSizes()) {
            if (size.key().isEmpty())
                continue;
            printer.papers.append(Paper{size.key(), size.name(), portrait(size.size(QPageSize::Millimeter))});
        }
        printer.defaultPaper = info.defaultPageSize().key();
        printers.append(printer);
    }
    return printers;
}

void PaneroPdfPrintMode::loadPrinters()
{
    if (m_printersLoading)
        return;
    m_printersLoading = true;
    m_printerNote->setText(i18n("Looking for printers…"));
    m_printerNote->show();
    auto *watcher = new QFutureWatcher<QVector<Printer>>(this);
    connect(watcher, &QFutureWatcher<QVector<Printer>>::finished, this, [this, watcher]() {
        m_printers = watcher->result();
        watcher->deleteLater();
        m_printersLoading = false;
        m_printersLoaded = true;
        trace(QStringLiteral("printers %1").arg(m_printers.size()));
        fillPrinters();
    });
    watcher->setFuture(QtConcurrent::run(&PaneroPdfPrintMode::readPrinters));
}

void PaneroPdfPrintMode::fillPrinters()
{
    m_updating = true;
    m_printer->clear();
    int chosen = 0;
    for (int i = 0; i < m_printers.size(); ++i) {
        m_printer->addItem(QIcon::fromTheme(QStringLiteral("printer")), m_printers[i].label, m_printers[i].name);
        if (m_printers[i].name == m_rememberedPrinter)
            chosen = i;
    }
    m_printer->setCurrentIndex(m_printers.isEmpty() ? -1 : chosen);
    m_printer->setEnabled(!m_printers.isEmpty());
    m_updating = false;
    if (m_printers.isEmpty()) {
        m_printerNote->setText(i18n("No printer is set up. Add one in the system's printer settings, then open Print again."));
        m_printerNote->show();
    } else {
        m_printerNote->hide();
    }
    printerChanged();
}

void PaneroPdfPrintMode::printerChanged()
{
    const int index = m_printer->currentIndex();
    const bool have = index >= 0 && index < m_printers.size();
    m_sidesBox->setVisible(have && m_printers[index].twoSided);
    m_shortEdge->setVisible(m_sides->current() == 1);
    if (have) {
        const Printer &printer = m_printers[index];
        bool known = false;
        for (const Paper &p : printer.papers)
            known = known || p.key == m_paperKey;
        if (!known)
            m_paperKey = printer.defaultPaper;
    }
    m_paperBox->setVisible(have && !m_printers[index].papers.isEmpty());
    setPaperChips();
    refresh();
}

void PaneroPdfPrintMode::setPaperChips()
{
    for (PaneroChip *chip : qAsConst(m_paperChips))
        delete chip;
    m_paperChips.clear();
    m_paperGrid->removeWidget(m_morePapers);
    const int index = m_printer->currentIndex();
    if (index < 0 || index >= m_printers.size())
        return;
    const Printer &printer = m_printers[index];
    // The common papers the printer has, by size (printers name them their way).
    bool chosenShown = false;
    const QVector<CommonPaper> common_ = commonPapers();
    for (const CommonPaper &common : common_) {
        QString key;
        double best = 2.5;
        for (const Paper &p : printer.papers) {
            const double diff = std::fabs(p.mm.width() - common.mm.width()) + std::fabs(p.mm.height() - common.mm.height());
            if (diff < best) {
                best = diff;
                key = p.key;
            }
        }
        if (key.isEmpty())
            continue;
        auto *chip = new PaneroChip(common.label, m_paperBox);
        chip->setObjectName(QStringLiteral("pdfPrintPaper") + common.id);
        chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        chip->setCheckable(true);
        chip->setChecked(key == m_paperKey);
        chosenShown = chosenShown || key == m_paperKey;
        const int n = m_paperChips.size();
        m_paperGrid->addWidget(chip, n / 3, n % 3);
        m_paperChips.append(chip);
        connect(chip, &QToolButton::clicked, this, [this, key]() {
            choosePaper(key);
        });
    }
    // More… shows the chosen paper's name when it has no chip of its own.
    QString moreText = i18nc("@item paper", "More…");
    if (!chosenShown) {
        for (const Paper &p : printer.papers) {
            if (p.key == m_paperKey)
                moreText = p.label;
        }
    }
    m_morePapers->setText(moreText);
    m_morePapers->setCheckable(true);
    m_morePapers->setChecked(!chosenShown && !m_paperKey.isEmpty());
    const int n = m_paperChips.size();
    m_paperGrid->addWidget(m_morePapers, n / 3, n % 3);
}

void PaneroPdfPrintMode::choosePaper(const QString &key)
{
    m_paperKey = key;
    m_notice->hide();
    setPaperChips();
    refresh();
}

// ---- state --------------------------------------------------------------

Options PaneroPdfPrintMode::options() const
{
    Options o;
    const int index = m_printer->currentIndex();
    if (index >= 0 && index < m_printers.size())
        o.printer = m_printers[index].name;
    o.title = QFileInfo(m_path).fileName();
    o.pages = m_pages->current() == 1 ? Pages::Current : m_pages->current() == 2 ? Pages::Range : Pages::All;
    o.currentPage = m_currentPage;
    o.range = m_range->text();
    o.pageCount = m_pageCount;
    o.copies = m_copies->value();
    if (m_sidesBox->isVisibleTo(m_panel) && m_sides->current() == 1)
        o.sides = m_shortEdge->isChecked() ? Sides::ShortEdge : Sides::LongEdge;
    o.fitToPaper = m_size->current() == 0;
    if (m_paperBox->isVisibleTo(m_panel))
        o.paper = m_paperKey;
    return o;
}

void PaneroPdfPrintMode::refresh()
{
    if (!m_active)
        return;
    const Options o = options();
    QString error;
    const Ranges ranges = chosenPages(o, &error);
    // The note only once something was written: an empty field is no mistake yet.
    const bool showError = o.pages == Pages::Range && !error.isEmpty() && !m_range->text().trimmed().isEmpty();
    m_rangeNote->setText(error);
    m_rangeNote->setVisible(showError);
    const int pages = countPages(ranges);
    if (ranges.isEmpty()) {
        m_title->setText(i18n("Print"));
        m_summary->clear();
    } else {
        m_title->setText(pages == m_pageCount && o.pages == Pages::All ? i18np("Print 1 Page", "Print All %1 Pages", pages)
                                                                       : i18np("Print 1 Page of %2", "Print %1 Pages of %2", pages, m_pageCount));
        const int paper = sheets(o, pages);
        m_summary->setText(o.copies > 1 ? i18np("%2 copies · 1 sheet of paper", "%2 copies · %1 sheets of paper", paper, o.copies)
                                        : i18np("1 sheet of paper", "%1 sheets of paper", paper));
    }
    m_printAction->setEnabled(!ranges.isEmpty() && !m_printers.isEmpty() && !m_process);
    QVector<bool> printed;
    if (!ranges.isEmpty() && o.pages != Pages::All) {
        printed.fill(false, m_pageCount);
        for (const auto &range : ranges) {
            for (int p = range.first; p <= range.second; ++p)
                printed[p - 1] = true;
        }
    }
    Q_EMIT printedPagesChanged(printed);
    trace(QStringLiteral("state pages=%1 list=%2 sheets=%3 printer=%4 paper=%5 sides=%6 fit=%7 ok=%8")
              .arg(pages)
              .arg(pageList(ranges), QString::number(ranges.isEmpty() ? 0 : sheets(o, pages)), o.printer, o.paper)
              .arg(int(o.sides))
              .arg(o.fitToPaper ? 1 : 0)
              .arg(m_printAction->isEnabled() ? 1 : 0));
}

void PaneroPdfPrintMode::traceGeometry()
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    // Where the window tests click, once the layout has settled; the
    // segmented controls are split evenly.
    QTimer::singleShot(400, this, [this]() {
        if (!m_active)
            return;
        trace(QStringLiteral("geometry pages=%1,%2 copies=%3 sides=%4,%5 size=%6,%7 range=%8 more=%9")
                  .arg(centreOf(m_pages))
                  .arg(m_pages->width())
                  .arg(centreOf(m_copies), centreOf(m_sides))
                  .arg(m_sides->width())
                  .arg(centreOf(m_size))
                  .arg(m_size->width())
                  .arg(centreOf(m_range), centreOf(m_morePapers)));
    });
}

void PaneroPdfPrintMode::setCurrentPage(int page)
{
    if (page == m_currentPage)
        return;
    m_currentPage = page;
    if (m_active && m_pages->current() == 1)
        refresh();
}

void PaneroPdfPrintMode::begin(const QString &path, int pageCount, int currentPage, const QByteArray &password)
{
    m_path = path;
    m_pageCount = pageCount;
    m_currentPage = currentPage;
    m_password = password;
    m_active = true;
    m_updating = true;
    // Each time: all pages, one copy (a remembered 20 would surprise).
    m_pages->setCurrent(0);
    m_range->clear();
    m_range->hide();
    m_copies->setValue(1);
    m_updating = false;
    m_notice->hide();
    m_bar->show();
    m_panel->show();
    trace(QStringLiteral("on pages=%1 current=%2 protected=%3").arg(pageCount).arg(currentPage).arg(password.isEmpty() ? 0 : 1));
    if (!m_printersLoaded)
        loadPrinters();
    else
        printerChanged();
    refresh();
    traceGeometry();
}

void PaneroPdfPrintMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    KConfigGroup settings = printSettings();
    if (!m_rememberedPrinter.isEmpty())
        settings.writeEntry("Printer", m_rememberedPrinter);
    if (!m_paperKey.isEmpty())
        settings.writeEntry("Paper", m_paperKey);
    settings.writeEntry("Both Sides", m_sides->current() == 1);
    settings.writeEntry("Short Edge", m_shortEdge->isChecked());
    settings.writeEntry("Fit To Paper", m_size->current() == 0);
    settings.sync();
    m_password.fill('\0');
    m_password.clear();
    m_bar->hide();
    m_panel->hide();
    Q_EMIT printedPagesChanged(QVector<bool>());
    trace(QStringLiteral("off"));
}

// ---- printing -----------------------------------------------------------

void PaneroPdfPrintMode::showError(const QString &text)
{
    m_notice->clearActions();
    m_notice->setType(PaneroPanelNotice::Error);
    m_notice->setText(text);
    m_notice->show();
    trace(QStringLiteral("error %1").arg(text));
}

void PaneroPdfPrintMode::print()
{
    if (!m_active || m_process)
        return;
    const Options o = options();
    QString error;
    const Ranges ranges = chosenPages(o, &error);
    if (ranges.isEmpty()) {
        if (o.pages == Pages::Range) {
            m_rangeNote->setText(error);
            m_rangeNote->show();
            m_range->setFocus();
        }
        return;
    }
    if (m_printers.isEmpty())
        return;
    if (findProgram("lp").isEmpty()) {
        showError(i18n("Printing needs the lp program of CUPS, which was not found. Install the package cups-client."));
        return;
    }
    m_sendingTo = m_printer->currentText();
    m_sendingPages = countPages(ranges);
    m_sendingCopies = qMax(1, o.copies);
    if (!QFileInfo::exists(m_path)) {
        showError(i18n("The file is no longer there: %1", m_path));
        return;
    }
    if (m_password.isEmpty()) {
        send(m_path);
        return;
    }

    // A protected PDF: CUPS cannot open it, so qpdf writes an opened copy
    // into a private folder; the password goes to qpdf's standard input.
    const QString qpdf = findProgram("qpdf");
    if (qpdf.isEmpty()) {
        showError(i18n("Printing a protected PDF needs the qpdf program, which was not found. Install the package qpdf."));
        return;
    }
    delete m_copyFolder;
    m_copyFolder = new QTemporaryDir(QDir::tempPath() + QStringLiteral("/panero-print-XXXXXX"));
    if (!m_copyFolder->isValid()) {
        showError(i18n("Could not make a temporary folder for printing."));
        delete m_copyFolder;
        m_copyFolder = nullptr;
        return;
    }
    QFile::setPermissions(m_copyFolder->path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString copy = m_copyFolder->filePath(QFileInfo(m_path).fileName());
    m_process = new QProcess(this);
    m_process->setProgram(qpdf);
    m_process->setArguments({QStringLiteral("--password-file=-"), QStringLiteral("--decrypt"), QStringLiteral("--"), m_path, copy});
    m_printAction->setEnabled(false);
    m_summary->setText(i18n("Preparing the protected PDF…"));
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, copy](int code, QProcess::ExitStatus status) {
        const QString errors = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        // 3: qpdf finished with warnings, the copy is written
        if (status == QProcess::NormalExit && (code == 0 || code == 3) && QFileInfo::exists(copy)) {
            trace(QStringLiteral("opened protected copy"));
            send(copy);
            return;
        }
        delete m_copyFolder;
        m_copyFolder = nullptr;
        refresh();
        showError(i18n("The protected PDF could not be prepared for printing.") + (errors.isEmpty() ? QString() : QStringLiteral("\n") + errors));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_process) {
            m_process->deleteLater();
            m_process = nullptr;
            delete m_copyFolder;
            m_copyFolder = nullptr;
            refresh();
            showError(i18n("qpdf could not be started."));
        }
    });
    m_process->start();
    m_process->write(m_password + '\n');
    m_process->closeWriteChannel();
}

void PaneroPdfPrintMode::send(const QString &file)
{
    const QStringList args = lpArguments(options(), file);
    trace(QStringLiteral("lp %1").arg(args.join(QLatin1Char(' '))));
    m_process = new QProcess(this);
    m_process->setProgram(findProgram("lp"));
    m_process->setArguments(args);
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_printAction->setEnabled(false);
    m_summary->setText(i18n("Sending to %1…", m_sendingTo));
    m_notice->hide();
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromLocal8Bit(m_process->readAllStandardOutput());
        const QString errors = QString::fromLocal8Bit(m_process->readAllStandardError());
        sent(status == QProcess::NormalExit ? code : -1, output, errors);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_process)
            sent(-1, QString(), i18n("lp could not be started."));
    });
    m_process->start();
}

void PaneroPdfPrintMode::sent(int exitCode, const QString &output, const QString &errors)
{
    if (m_process) {
        m_process->deleteLater();
        m_process = nullptr;
    }
    // lp has handed the file to CUPS when it ends: the opened copy can go.
    delete m_copyFolder;
    m_copyFolder = nullptr;
    refresh();
    if (exitCode == 0) {
        const QString id = requestId(output);
        trace(QStringLiteral("sent id=%1").arg(id));
        m_notice->clearActions();
        m_notice->setType(PaneroPanelNotice::Positive);
        m_notice->setText(m_sendingCopies > 1
                              ? i18np("Sent 1 page, %2 copies, to %3.", "Sent %1 pages, %2 copies of each, to %3.", m_sendingPages, m_sendingCopies, m_sendingTo)
                              : i18np("Sent 1 page to %2.", "Sent %1 pages to %2.", m_sendingPages, m_sendingTo));
        m_notice->show();
        return;
    }
    QString detail = errors.trimmed();
    if (detail.startsWith(QLatin1String("lp: ")))
        detail = detail.mid(4);
    showError(detail.isEmpty() ? i18n("The printer did not take the PDF (lp ended with code %1).", exitCode)
                               : i18n("The printer did not take the PDF: %1", detail));
}
