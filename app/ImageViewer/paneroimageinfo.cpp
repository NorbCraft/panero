/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageinfo.h"
#include "paneroimagemetadata.h"

#include <KLocalizedString>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTreeWidget>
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
    if (properties.modified.isValid())
        addField(form, i18n("Modified"), locale.toString(properties.modified, QLocale::ShortFormat));
    if (properties.created.isValid())
        addField(form, i18n("Created"), locale.toString(properties.created, QLocale::ShortFormat));
    addField(form, i18n("Colour profile"), properties.profileName);
    addField(form, i18n("Colour space"), properties.profileSpace);
    tabs->addTab(general, i18n("General"));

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
        addField(profile, i18n("Colour space"), properties.profileSpace);
        tabs->addTab(icc, QStringLiteral("ICC"));
    }
    return tabs;
}
}

void openPaneroImageInfo(const QString &path, bool allowSlowRead, QWidget *parent)
{
    auto *dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18n("Image Properties"));
    dialog->resize(580, 420);
    auto *layout = new QVBoxLayout(dialog);
    auto *pages = new QStackedWidget(dialog);
    auto *loading = new QLabel(i18n("Reading image properties…"), pages);
    loading->setAlignment(Qt::AlignCenter);
    pages->addWidget(loading);
    layout->addWidget(pages);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);

    auto *watcher = new QFutureWatcher<PaneroImageMetadata::Properties>(dialog);
    QObject::connect(watcher, &QFutureWatcher<PaneroImageMetadata::Properties>::finished, dialog, [watcher, pages, path]() {
        auto *tabs = propertiesTabs(path, watcher->result());
        pages->addWidget(tabs);
        pages->setCurrentWidget(tabs);
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path, allowSlowRead]() { return PaneroImageMetadata::read(path, allowSlowRead); }));
    dialog->open();
}
