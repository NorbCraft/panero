/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageinfo.h"
#include "paneroimagemetadata.h"
#include "panerotoolchrome.h"

#include <KLocalizedString>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QTabWidget>
#include <QTreeWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace
{
using namespace PaneroImageMetadata;

void addField(QFormLayout *form, const QString &label, const QString &value)
{
    if (value.isEmpty())
        return;
    auto *text = new QLabel(value);
    text->setTextFormat(Qt::PlainText);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->setWordWrap(true);
    form->addRow(label, text);
}

QTreeWidgetItem *section(QTreeWidget *tree, const QString &title, bool expanded)
{
    auto *item = new QTreeWidgetItem(tree, {title});
    item->setFirstColumnSpanned(true);
    item->setExpanded(expanded);
    return item;
}

QTreeWidget *tagTree(const QVector<Tag> &tags, bool exif)
{
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels({i18n("Property"), i18n("Value")});
    tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tree->setAlternatingRowColors(true);
    if (exif) {
        const QList<QPair<QString, QStringList>> groups{
            {i18n("Date & time"), {QStringLiteral("Exif.Photo.DateTimeOriginal"), QStringLiteral("Exif.Photo.SubSecTimeOriginal"),
                                   QStringLiteral("Exif.Photo.OffsetTimeOriginal")}},
            {i18n("Camera & lens"), {QStringLiteral("Exif.Image.Make"), QStringLiteral("Exif.Image.Model"),
                                     QStringLiteral("Exif.Photo.LensModel")}},
            {i18n("Exposure"), {QStringLiteral("Exif.Photo.ExposureTime"), QStringLiteral("Exif.Photo.FNumber"),
                                QStringLiteral("Exif.Photo.ISOSpeedRatings"), QStringLiteral("Exif.Photo.PhotographicSensitivity"),
                                QStringLiteral("Exif.Photo.FocalLength"), QStringLiteral("Exif.Photo.ExposureBiasValue"),
                                QStringLiteral("Exif.Photo.Flash")}},
            {i18n("Image"), {QStringLiteral("Exif.Image.Orientation"), QStringLiteral("Exif.Photo.ColorSpace")}}
        };
        for (const auto &group : groups) {
            QTreeWidgetItem *parent = nullptr;
            for (const auto &tag : tags) {
                if (!group.second.contains(tag.key))
                    continue;
                if (!parent)
                    parent = section(tree, group.first, true);
                new QTreeWidgetItem(parent, {tag.label, tag.value});
            }
        }
    }
    auto *all = exif ? section(tree, i18n("All tags"), false) : tree->invisibleRootItem();
    for (const auto &tag : tags) {
        auto *item = new QTreeWidgetItem(all, {exif ? tag.key : tag.label, tag.value});
        item->setToolTip(0, tag.key);
        item->setToolTip(1, tag.value);
    }
    return tree;
}

QTabWidget *propertiesTabs(const QString &path, const Properties &properties)
{
    auto *tabs = new QTabWidget;
    auto *general = new QWidget;
    auto *form = new QFormLayout(general);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    const QFileInfo file(path); // fileName() and path() are lexical
    const QLocale locale;
    addField(form, i18n("File name"), file.fileName());
    addField(form, i18n("Folder"), file.path());
    if (properties.pixels.isValid())
        addField(form, i18n("Pixel size"), i18n("%1 × %2", properties.pixels.width(), properties.pixels.height()));
    addField(form, i18n("Format"), properties.format);
    if (properties.fileSize >= 0)
        addField(form, i18n("File size"), locale.formattedDataSize(properties.fileSize));
    if (properties.capture.isValid()) {
        QString taken = locale.toString(properties.capture.clockTime, QLocale::ShortFormat);
        if (!properties.capture.fraction.isEmpty())
            taken += QStringLiteral(" · ") + i18n("Fractional second: 0.%1", properties.capture.fraction);
        addField(form, i18n("Date taken"), taken);
        addField(form, i18n("UTC offset"), properties.capture.offset);
    }
    if (properties.rating > 0) // PH-7
        addField(form, i18n("Rating"), QString(properties.rating, QChar(0x2605)) + QString(5 - properties.rating, QChar(0x2606)));
    if (properties.modified.isValid())
        addField(form, i18n("Modified"), locale.toString(properties.modified, QLocale::ShortFormat));
    if (properties.created.isValid())
        addField(form, i18n("Created"), locale.toString(properties.created, QLocale::ShortFormat));
    addField(form, i18n("Color profile"), properties.profileName);
    addField(form, i18n("Color space"), properties.profileSpace);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(general);
    paneroThinScrollBars(scroll);
    tabs->addTab(scroll, i18n("General"));

    if (!properties.exif.isEmpty())
        tabs->addTab(tagTree(properties.exif, true), QStringLiteral("EXIF"));
    if (!properties.iptc.isEmpty())
        tabs->addTab(tagTree(properties.iptc, false), QStringLiteral("IPTC"));
    if (!properties.xmp.isEmpty())
        tabs->addTab(tagTree(properties.xmp, false), QStringLiteral("XMP"));
    if (properties.hasProfile) {
        auto *icc = new QWidget;
        auto *profile = new QFormLayout(icc);
        addField(profile, i18n("Embedded profile"), properties.profileName.isEmpty() ? i18n("Present") : properties.profileName);
        addField(profile, i18n("Color space"), properties.profileSpace);
        tabs->addTab(icc, QStringLiteral("ICC"));
    }
    return tabs;
}
}

PaneroImageInfo::PaneroImageInfo(QWidget *parent)
    : QDockWidget(i18nc("the panel with the photo's details", "Info"), parent)
    , m_pages(new QStackedWidget(this))
    , m_message(new QLabel(m_pages))
{
    setFeatures(DockWidgetClosable);
    setAllowedAreas(Qt::RightDockWidgetArea);
    auto *header = new QWidget(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(8, 2, 4, 2);
    headerLayout->addWidget(new QLabel(i18nc("the panel with the photo's details", "Info"), header), 1);
    auto *close = new QToolButton(header);
    close->setAutoRaise(true);
    close->setIcon(QIcon::fromTheme(QStringLiteral("window-close"), style()->standardIcon(QStyle::SP_TitleBarCloseButton)));
    close->setToolTip(i18n("Close Info (I)"));
    close->setAccessibleName(close->toolTip());
    headerLayout->addWidget(close);
    connect(close, &QToolButton::clicked, this, &QDockWidget::close);
    setTitleBarWidget(header);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_pages->setMinimumWidth(255);
    m_pages->addWidget(m_message);
    setWidget(m_pages);
    connect(&m_reader, &QFutureWatcher<Properties>::finished, this, [this]() {
        m_reading = false;
        if (m_readRevision != m_revision) {
            startRead();
            return;
        }
        m_tabs = propertiesTabs(m_path, m_reader.result());
        for (int tab = 0; tab < m_tabs->count(); ++tab) {
            if (m_tabs->tabText(tab) == m_tabName)
                m_tabs->setCurrentIndex(tab);
        }
        m_pages->addWidget(m_tabs);
        m_pages->setCurrentWidget(m_tabs);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image properties ready %s", qPrintable(QFileInfo(m_path).fileName()));
    });
}

void PaneroImageInfo::setPhoto(const QString &path, bool allowSlowRead)
{
    if (path == m_path && allowSlowRead == m_allowSlowRead && (m_tabs || m_reading))
        return;
    m_path = path;
    m_allowSlowRead = allowSlowRead;
    ++m_revision;
    m_pages->setCurrentWidget(m_message);
    if (m_tabs) {
        m_tabName = m_tabs->tabText(m_tabs->currentIndex());
        delete m_tabs;
        m_tabs = nullptr;
    }
    m_message->setText(path.isEmpty() ? i18n("Properties appear after the image is loaded.") : i18n("Reading image properties…"));
    if (!m_reading)
        startRead();
}

void PaneroImageInfo::startRead()
{
    if (m_path.isEmpty())
        return;
    const QString path = m_path;
    const bool allowSlowRead = m_allowSlowRead;
    m_readRevision = m_revision;
    m_reading = true;
    m_reader.setFuture(QtConcurrent::run([path, allowSlowRead]() { return PaneroImageMetadata::read(path, allowSlowRead); }));
}
