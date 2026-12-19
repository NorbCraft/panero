/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroconvert.h"
#include "../Dialogs/paneromultirenamerules.h"

#include <KLocalizedString>

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>

namespace
{
QByteArray formatName(PaneroConvert::Format format)
{
    switch (format) {
    case PaneroConvert::Format::Jpeg:
        return QByteArrayLiteral("jpeg");
    case PaneroConvert::Format::Png:
        return QByteArrayLiteral("png");
    case PaneroConvert::Format::Webp:
        return QByteArrayLiteral("webp");
    case PaneroConvert::Format::Original:
        break;
    }
    return QByteArray();
}

PaneroMultiRename::Options renameOptions(const PaneroConvert::Settings &settings, const QString &suffix, int count)
{
    PaneroMultiRename::Options options;
    options.nameMask = settings.names;
    options.extMask = suffix;
    options.counterDigits = int(QString::number(qMax(1, count)).size());
    return options;
}
}

QString PaneroConvert::Settings::toString() const
{
    QJsonObject object;
    object.insert(QStringLiteral("format"), int(format));
    object.insert(QStringLiteral("size"), int(size));
    object.insert(QStringLiteral("custom"), custom);
    object.insert(QStringLiteral("percent"), percent);
    object.insert(QStringLiteral("quality"), quality);
    object.insert(QStringLiteral("removeLocation"), removeLocation);
    object.insert(QStringLiteral("names"), names);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

PaneroConvert::Settings PaneroConvert::Settings::fromString(const QString &text)
{
    Settings settings;
    const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
    settings.format = Format(qBound(0, object.value(QStringLiteral("format")).toInt(int(settings.format)), int(Format::Webp)));
    settings.size = Size(qBound(0, object.value(QStringLiteral("size")).toInt(int(settings.size)), int(Size::Custom)));
    settings.percent = object.value(QStringLiteral("percent")).toBool(settings.percent);
    settings.custom = qBound(1, object.value(QStringLiteral("custom")).toInt(settings.custom), settings.percent ? 100 : 32768);
    settings.quality = qBound(1, object.value(QStringLiteral("quality")).toInt(settings.quality), 100);
    settings.removeLocation = object.value(QStringLiteral("removeLocation")).toBool(settings.removeLocation);
    const QString names = object.value(QStringLiteral("names")).toString();
    if (!names.trimmed().isEmpty())
        settings.names = names;
    return settings;
}

int PaneroConvert::presetEdge(Size size)
{
    switch (size) {
    case Size::Email:
        return 1600;
    case Size::Web:
        return 2048;
    case Size::Original:
    case Size::Custom:
        break;
    }
    return 0;
}

bool PaneroConvert::canWrite(Format format)
{
    return format == Format::Original || QImageWriter::supportedImageFormats().contains(formatName(format));
}

QByteArray PaneroConvert::outputFormat(const Settings &settings, const QString &path)
{
    if (settings.format != Format::Original && canWrite(settings.format))
        return formatName(settings.format);
    // the photo's own where Panero writes it (by its name: no file access)
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("png"))
        return QByteArrayLiteral("png");
    if (suffix == QLatin1String("tif") || suffix == QLatin1String("tiff"))
        return QByteArrayLiteral("tiff");
    if (suffix == QLatin1String("webp") && canWrite(Format::Webp))
        return QByteArrayLiteral("webp");
    return QByteArrayLiteral("jpeg");
}

QString PaneroConvert::suffixFor(const QByteArray &format)
{
    if (format == "png")
        return QStringLiteral("png");
    if (format == "tiff")
        return QStringLiteral("tif");
    if (format == "webp")
        return QStringLiteral("webp");
    return QStringLiteral("jpg");
}

QSize PaneroConvert::outputSize(const Settings &settings, const QSize &size)
{
    if (size.isEmpty())
        return size;
    const int longest = qMax(size.width(), size.height());
    int edge = longest;
    if (settings.size == Size::Email || settings.size == Size::Web)
        edge = presetEdge(settings.size);
    else if (settings.size == Size::Custom)
        edge = settings.percent ? int(std::lround(longest * qBound(1, settings.custom, 100) / 100.0)) : settings.custom;
    if (edge <= 0 || edge >= longest)
        return size;
    const double scale = double(edge) / longest;
    return QSize(qMax(1, int(std::lround(size.width() * scale))), qMax(1, int(std::lround(size.height() * scale))));
}

QString PaneroConvert::outputName(const Settings &settings, const QString &path, int number, int count, const QDateTime &taken,
                                  const QDateTime &modified)
{
    const QFileInfo file(path);
    PaneroMultiRename::Item item;
    item.fileName = file.fileName();
    item.modified = modified;
    item.taken = taken;
    item.parentName = file.dir().dirName();
    item.grandParentName = QFileInfo(file.absolutePath()).dir().dirName();
    return PaneroMultiRename::newName(item, renameOptions(settings, suffixFor(outputFormat(settings, path)), count), number - 1);
}

bool PaneroConvert::namesUseDateTaken(const Settings &settings)
{
    return PaneroMultiRename::usesDateTaken(renameOptions(settings, QString(), 1));
}

QString PaneroConvert::namesProblem(const Settings &settings)
{
    if (settings.names.trimmed().isEmpty())
        return i18n("Type a name pattern, for example [N]-small.");
    if (settings.names.contains(QLatin1Char('/')))
        return i18n("A name cannot contain “/”.");
    return QString();
}
