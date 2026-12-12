/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroconvertmode.h"
#include "paneroimagedecoder.h"
#include "paneromodebar.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include <KAcceleratorManager>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMainWindow>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace
{
const char configGroup[] = "Image Viewer";

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QScrollArea *scrollable(QWidget *page)
{
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(page);
    paneroThinScrollBars(area);
    return area;
}

QLabel *note(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setForegroundRole(QPalette::PlaceholderText);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QString centreOf(const QWidget *widget)
{
    const QPoint centre = widget->mapToGlobal(widget->rect().center());
    return QStringLiteral("%1,%2").arg(centre.x()).arg(centre.y());
}
}

PaneroConvertMode::PaneroConvertMode(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
    // As Print's header (layout B, D-040): Close on the left, the title in
    // the middle, the main button on the right.
    m_bar = new PaneroModeBar(i18n("Convert & Resize"), QStringLiteral("imageConvertBar"), window);
    auto *close = new QAction(PaneroToolIcons::icon(QStringLiteral("window-close")), i18n("Close"), this);
    close->setToolTip(i18n("Leave Convert & Resize (Esc)"));
    m_bar->addButton(close, Qt::ToolButtonTextBesideIcon);
    m_bar->addStretch();
    m_title = m_bar->addTitle();
    m_bar->addStretch();
    m_go = new QAction(PaneroToolIcons::icon(QStringLiteral("transform-scale")), i18n("Convert…"), this);
    m_go->setToolTip(i18n("Choose where the new files go, then convert"));
    m_goButton = m_bar->addPrimary(m_go);
    connect(close, &QAction::triggered, this, &PaneroConvertMode::leaveRequested);
    connect(m_go, &QAction::triggered, this, [this]() {
        KSharedConfig::openConfig()->sync();
        Q_EMIT convertRequested();
    });

    // The panel on the right, like Edit's and Print's.
    m_dock = new QDockWidget(i18n("Convert & Resize"), window);
    m_dock->setObjectName(QStringLiteral("convertDock"));
    m_dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_dock->setTitleBarWidget(new QWidget(m_dock));
    auto *panel = new QWidget(m_dock);
    panel->setMinimumWidth(300);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(0, 10, 0, 10);
    panelLayout->addWidget(scrollable(buildPanel()), 1);
    m_notice = new PaneroPanelNotice(panel);
    auto *bottom = new QVBoxLayout;
    bottom->setContentsMargins(14, 0, 14, 0);
    bottom->addWidget(m_notice);
    panelLayout->addLayout(bottom);
    m_dock->setWidget(panel);
    KAcceleratorManager::setNoAccel(panel);
    window->addDockWidget(Qt::RightDockWidgetArea, m_dock);
    m_dock->hide();

    m_estimateTimer = new QTimer(this);
    m_estimateTimer->setSingleShot(true);
    m_estimateTimer->setInterval(300);
    connect(m_estimateTimer, &QTimer::timeout, this, &PaneroConvertMode::estimate);
    connect(&m_estimate, &QFutureWatcher<Estimate>::finished, this, [this]() {
        m_estimating = false;
        const Estimate result = m_estimate.result();
        if (result.revision != m_revision) {
            estimate();
            return;
        }
        m_shown = result;
        updateTexts();
        if (tracing())
            qInfo("ui: convert estimate %s %dx%d bytes=%lld", qPrintable(QFileInfo(result.path).fileName()), result.pixels.width(),
                  result.pixels.height(), result.bytes);
    });
    load();
}

PaneroConvertMode::~PaneroConvertMode()
{
    m_estimate.waitForFinished();
}

QWidget *PaneroConvertMode::buildPanel()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 4, 14, 14);
    layout->setSpacing(6);

    layout->addWidget(paneroSectionTitle(i18n("Format"), page));
    m_format = new QComboBox(page);
    m_format->setObjectName(QStringLiteral("convertFormat"));
    m_format->setAccessibleName(i18n("Format"));
    m_format->addItem(i18n("Same as the Original"), int(PaneroConvert::Format::Original));
    m_format->addItem(QStringLiteral("JPEG"), int(PaneroConvert::Format::Jpeg));
    m_format->addItem(QStringLiteral("PNG"), int(PaneroConvert::Format::Png));
    if (PaneroConvert::canWrite(PaneroConvert::Format::Webp))
        m_format->addItem(QStringLiteral("WebP"), int(PaneroConvert::Format::Webp));
    layout->addWidget(m_format);
    m_formatNote = note(page);
    m_formatNote->setText(i18n("JPEG, PNG, TIFF and WebP photos keep their format; HEIC, RAW and the others become JPEG."));
    layout->addWidget(m_formatNote);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Size"), page));
    m_size = new PaneroSegmented(page);
    m_size->setObjectName(QStringLiteral("convertSize"));
    m_size->addOption(i18n("Original"), i18n("The photos' own size"));
    m_size->addOption(i18n("E-mail"), i18n("The long edge 1600 pixels"));
    m_size->addOption(i18n("Web"), i18n("The long edge 2048 pixels"));
    m_size->addOption(i18n("Custom"), i18n("A long edge or a percentage of your choice"));
    layout->addWidget(m_size);
    m_customRow = new QWidget(page);
    auto *custom = new QHBoxLayout(m_customRow);
    custom->setContentsMargins(0, 2, 0, 0);
    m_custom = new QSpinBox(m_customRow);
    m_custom->setObjectName(QStringLiteral("convertCustom"));
    m_custom->setAccessibleName(i18n("Size"));
    paneroStyleField(m_custom);
    m_custom->setFixedWidth(110);
    custom->addWidget(m_custom);
    m_unit = new QComboBox(m_customRow);
    m_unit->setAccessibleName(i18n("Unit"));
    m_unit->addItem(i18n("pixels, the long edge"));
    m_unit->addItem(i18n("percent"));
    custom->addWidget(m_unit, 1);
    layout->addWidget(m_customRow);
    auto *never = note(page);
    never->setText(i18n("Photos are never made larger."));
    layout->addWidget(never);

    m_qualityBox = new QWidget(page);
    auto *quality = new QVBoxLayout(m_qualityBox);
    quality->setContentsMargins(0, 8, 0, 0);
    quality->setSpacing(6);
    quality->addWidget(paneroSectionTitle(i18n("Quality"), m_qualityBox));
    m_quality = new QSpinBox(m_qualityBox);
    m_quality->setObjectName(QStringLiteral("convertQuality"));
    m_quality->setAccessibleName(i18n("Quality"));
    m_quality->setRange(1, 100);
    m_quality->setSuffix(QStringLiteral(" %"));
    m_quality->setToolTip(i18n("For JPEG and WebP: 100 % keeps the most detail, lower values make smaller files."));
    paneroStyleField(m_quality);
    m_quality->setFixedWidth(110);
    quality->addWidget(m_quality);
    layout->addWidget(m_qualityBox);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Metadata"), page));
    m_location = new QCheckBox(i18n("Remove the location (GPS)"), page);
    m_location->setObjectName(QStringLiteral("convertLocation"));
    m_location->setToolTip(i18n("The new files keep the other metadata (date taken, camera) but not where they were taken."));
    layout->addWidget(m_location);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Names"), page));
    m_names = new QLineEdit(page);
    m_names->setObjectName(QStringLiteral("convertNames"));
    m_names->setAccessibleName(i18n("Names"));
    m_names->setToolTip(i18n("[N] the photo's name, [C] a number, [d] the date taken, as in Multi-Rename"));
    layout->addWidget(m_names);
    m_namesNote = note(page);
    layout->addWidget(m_namesNote);

    layout->addSpacing(8);
    layout->addWidget(paneroSectionTitle(i18n("Result"), page));
    m_result = new QLabel(page);
    m_result->setObjectName(QStringLiteral("convertResult"));
    m_result->setWordWrap(true);
    m_result->setTextFormat(Qt::PlainText);
    layout->addWidget(m_result);
    auto *output = note(page);
    output->setText(i18n("The originals stay as they are. Convert… asks for a folder for the new files (a new folder “Converted” next to the photos at first)."));
    layout->addWidget(output);
    layout->addStretch(1);

    const auto changed = [this]() {
        if (!m_loading)
            settingsChanged();
    };
    connect(m_format, QOverload<int>::of(&QComboBox::currentIndexChanged), this, changed);
    connect(m_size, &PaneroSegmented::currentChanged, this, [this](int index) {
        if (m_loading)
            return;
        // for sharing: no location (TOOLS-SPEC §4.2); the user may tick it again
        m_loading = true;
        m_location->setChecked(index == int(PaneroConvert::Size::Email) || index == int(PaneroConvert::Size::Web));
        if (index == int(PaneroConvert::Size::Custom))
            m_custom->setFocus();
        m_loading = false;
        settingsChanged();
    });
    connect(m_custom, QOverload<int>::of(&QSpinBox::valueChanged), this, changed);
    connect(m_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        if (m_loading)
            return;
        m_loading = true;
        m_custom->setRange(1, m_unit->currentIndex() == 1 ? 100 : 32768);
        m_custom->setValue(m_unit->currentIndex() == 1 ? 50 : 2000);
        m_loading = false;
        settingsChanged();
    });
    connect(m_quality, QOverload<int>::of(&QSpinBox::valueChanged), this, changed);
    connect(m_location, &QCheckBox::toggled, this, changed);
    connect(m_names, &QLineEdit::textChanged, this, changed);
    return page;
}

void PaneroConvertMode::load()
{
    m_settings = PaneroConvert::Settings::fromString(KConfigGroup(KSharedConfig::openConfig(), configGroup).readEntry("Convert Settings", QString()));
    if (!PaneroConvert::canWrite(m_settings.format))
        m_settings.format = PaneroConvert::Format::Original;
    m_loading = true;
    m_format->setCurrentIndex(qMax(0, m_format->findData(int(m_settings.format))));
    m_size->setCurrent(int(m_settings.size));
    m_unit->setCurrentIndex(m_settings.percent ? 1 : 0);
    m_custom->setRange(1, m_settings.percent ? 100 : 32768);
    m_custom->setValue(m_settings.custom);
    m_quality->setValue(m_settings.quality);
    m_location->setChecked(m_settings.removeLocation);
    m_names->setText(m_settings.names);
    m_loading = false;
}

void PaneroConvertMode::settingsChanged()
{
    m_settings.format = PaneroConvert::Format(m_format->currentData().toInt());
    m_settings.size = PaneroConvert::Size(m_size->current());
    m_settings.percent = m_unit->currentIndex() == 1;
    m_settings.custom = m_custom->value();
    m_settings.quality = m_quality->value();
    m_settings.removeLocation = m_location->isChecked();
    m_settings.names = m_names->text();
    if (PaneroConvert::namesProblem(m_settings).isEmpty()) {
        KConfigGroup group(KSharedConfig::openConfig(), configGroup);
        group.writeEntry("Convert Settings", m_settings.toString());
    }
    if (tracing())
        qInfo("ui: convert settings %s", qPrintable(m_settings.toString()));
    updateTexts();
    scheduleEstimate();
}

void PaneroConvertMode::begin(const QStringList &photos, const QString &current)
{
    m_active = true;
    m_photos = photos;
    m_current = current;
    m_shown = Estimate();
    m_bar->show();
    m_dock->show();
    updateTexts();
    scheduleEstimate();
    if (tracing()) {
        qInfo("ui: convert mode on photos=%d", int(photos.size()));
        QTimer::singleShot(500, this, [this]() {
            if (m_active)
                qInfo("ui: convert geometry go=%s format=%s size=%s names=%s quality=%s", qPrintable(centreOf(m_goButton)),
                      qPrintable(centreOf(m_format)), qPrintable(centreOf(m_size)), qPrintable(centreOf(m_names)),
                      qPrintable(centreOf(m_quality)));
        });
    }
}

void PaneroConvertMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    m_estimateTimer->stop();
    // the settings were kept as they changed; on disk now
    KSharedConfig::openConfig()->sync();
    m_bar->hide();
    m_dock->hide();
    if (tracing())
        qInfo("ui: convert mode off");
}

void PaneroConvertMode::setPhotos(const QStringList &photos)
{
    m_photos = photos;
    updateTexts();
}

void PaneroConvertMode::setCurrent(const QString &path)
{
    if (path == m_current)
        return;
    m_current = path;
    m_shown = Estimate();
    updateTexts();
    scheduleEstimate();
}

void PaneroConvertMode::updateTexts()
{
    const int count = int(m_photos.size());
    m_title->setText(count == 1 ? i18n("Convert & Resize %1", QFileInfo(m_photos.first()).fileName())
                                : i18np("Convert & Resize %1 Photo", "Convert & Resize %1 Photos", count));
    m_customRow->setVisible(m_settings.size == PaneroConvert::Size::Custom);
    m_formatNote->setVisible(m_settings.format == PaneroConvert::Format::Original);
    m_qualityBox->setVisible(m_settings.format != PaneroConvert::Format::Png);

    const QString problem = PaneroConvert::namesProblem(m_settings);
    if (!problem.isEmpty()) {
        m_notice->setType(PaneroPanelNotice::Error);
        m_notice->setText(problem);
        m_notice->show();
        m_namesNote->setText(i18n("[N] the name · [C] a number · [d] the date taken"));
    } else {
        m_notice->hide();
        if (!m_photos.isEmpty()) {
            const QString first = m_photos.first();
            const QFileInfo file(first);
            // the date taken is read when converting; the file's date stands in here
            const QString name = PaneroConvert::outputName(m_settings, first, 1, count, QDateTime(), file.lastModified());
            m_namesNote->setText(i18n("[N] the name · [C] a number · [d] the date taken. The first: %1", name));
        }
    }
    m_go->setEnabled(problem.isEmpty() && count > 0);

    if (m_shown.path == m_current && m_shown.bytes >= 0) {
        m_result->setText(i18nc("@info the photo shown: pixels, file size", "This photo: %1 × %2 pixels, about %3",
                                m_shown.pixels.width(), m_shown.pixels.height(),
                                QLocale().formattedDataSize(m_shown.bytes, 0, QLocale::DataSizeTraditionalFormat)));
    } else if (m_shown.path == m_current && !m_shown.path.isEmpty()) {
        m_result->setText(i18n("The size of this photo's new file is known once it is converted."));
    } else {
        m_result->setText(i18n("Working out the size of this photo's new file…"));
    }
}

void PaneroConvertMode::scheduleEstimate()
{
    ++m_revision;
    if (m_active)
        m_estimateTimer->start();
}

void PaneroConvertMode::estimate()
{
    if (!m_active || m_current.isEmpty() || m_estimating)
        return;
    m_estimating = true;
    const int revision = m_revision;
    const QString path = m_current;
    const auto settings = m_settings;
    m_estimate.setFuture(QtConcurrent::run([revision, path, settings]() {
        Estimate result;
        result.revision = revision;
        result.path = path;
        // never from a network or cloud folder (decode refuses those)
        auto frame = PaneroImageDecoder::decode(path, QSize(), false);
        if (frame.status != PaneroImageFrame::Status::Ready || frame.image.isNull())
            return result;
        const QSize target = PaneroConvert::outputSize(settings, frame.image.size());
        QImage image = target == frame.image.size() ? frame.image : frame.image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        frame.image = QImage();
        const QByteArray format = PaneroConvert::outputFormat(settings, path);
        if (format == "jpeg")
            image = image.convertToFormat(QImage::Format_RGB32);
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, format);
        writer.setQuality(settings.quality);
        if (!writer.write(image))
            return result;
        result.pixels = target;
        result.bytes = buffer.size();
        return result;
    }));
}
