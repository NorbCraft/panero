/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofilefacts.h"

#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMutex>
#include <QMutexLocker>
#include <QStringList>
#include <QVariant>

#include <cmath>

#ifdef PANERO_HAVE_FILEMETADATA
#include <KFileMetaData/ExtractorCollection>
#include <KFileMetaData/Extractor>
#include <KFileMetaData/Properties>
#include <KFileMetaData/SimpleExtractionResult>
#endif

namespace PaneroFileFacts
{
namespace
{
struct Entry {
    qint64 size = -1;
    qint64 modified = -1;
    Facts facts;
};

/// at most this many files are remembered; then the cache starts again
constexpr int CacheLimit = 20000;

QMutex s_cacheMutex;
QHash<QString, Entry> s_cache;

bool kindHasFacts(const QString &mime)
{
    static const QStringList prefixes = {
        QStringLiteral("image/"),
        QStringLiteral("audio/"),
        QStringLiteral("video/"),
        QStringLiteral("application/vnd.oasis.opendocument."),
        QStringLiteral("application/vnd.openxmlformats-officedocument."),
        QStringLiteral("application/vnd.ms-"),
    };
    static const QStringList names = {
        QStringLiteral("application/pdf"),
        QStringLiteral("application/epub+zip"),
        QStringLiteral("application/msword"),
        QStringLiteral("application/ogg"),
        QStringLiteral("application/x-matroska"),
    };
    if (names.contains(mime))
        return true;
    for (const QString &prefix : prefixes) {
        if (mime.startsWith(prefix))
            return true;
    }
    return false;
}

#ifdef PANERO_HAVE_FILEMETADATA
QString joined(const KFileMetaData::PropertyMultiMap &properties, KFileMetaData::Property::Property property)
{
    QStringList values;
    const QList<QVariant> all = properties.values(property);
    for (const QVariant &value : all) {
        const QString text = value.toString().trimmed();
        if (!text.isEmpty() && !values.contains(text))
            values.prepend(text); // QMultiMap::values() lists the latest first
    }
    return values.join(QStringLiteral(", "));
}

// the extractors are plugins: loaded once, used by one worker at a time
QMutex s_extractorMutex;

KFileMetaData::ExtractorCollection *extractors()
{
    static KFileMetaData::ExtractorCollection *collection = nullptr;
    if (!collection)
        collection = new KFileMetaData::ExtractorCollection; // lives as long as the program
    return collection;
}

Facts extract(const QString &path)
{
    Facts facts;
    const QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    if (!kindHasFacts(mime))
        return facts;
    QMutexLocker lock(&s_extractorMutex);
    const QList<KFileMetaData::Extractor *> found = extractors()->fetchExtractors(mime);
    if (found.isEmpty())
        return facts;
    KFileMetaData::SimpleExtractionResult result(path, mime, KFileMetaData::ExtractionResult::ExtractMetaData);
    for (KFileMetaData::Extractor *extractor : found)
        extractor->extract(&result);
    const KFileMetaData::PropertyMultiMap properties = result.properties(KFileMetaData::PropertiesMapType::MultiMap);
    namespace P = KFileMetaData::Property;
    facts.width = properties.value(P::Width).toInt();
    facts.height = properties.value(P::Height).toInt();
    if (facts.width <= 0 || facts.height <= 0)
        facts.width = facts.height = 0;
    facts.duration = properties.value(P::Duration).toDouble();
    if (!(facts.duration > 0))
        facts.duration = 0;
    facts.pages = properties.value(P::PageCount).toInt();
    facts.artist = joined(properties, P::Artist);
    if (facts.artist.isEmpty())
        facts.artist = joined(properties, P::AlbumArtist);
    facts.album = joined(properties, P::Album);
    facts.camera = cameraName(properties.value(P::Manufacturer).toString(), properties.value(P::Model).toString());
    return facts;
}
#endif
} // namespace

QString documentText(const QString &path)
{
#ifdef PANERO_HAVE_FILEMETADATA
    const QString mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    QMutexLocker lock(&s_extractorMutex);
    const QList<KFileMetaData::Extractor *> found = extractors()->fetchExtractors(mime);
    if (found.isEmpty())
        return QString();
    KFileMetaData::SimpleExtractionResult result(path, mime, KFileMetaData::ExtractionResult::ExtractPlainText);
    for (KFileMetaData::Extractor *extractor : found)
        extractor->extract(&result);
    return result.text();
#else
    Q_UNUSED(path)
    return QString();
#endif
}

bool available()
{
#ifdef PANERO_HAVE_FILEMETADATA
    return true;
#else
    return false;
#endif
}

bool canRead(const QString &mimeType)
{
#ifdef PANERO_HAVE_FILEMETADATA
    QMutexLocker lock(&s_extractorMutex);
    return !extractors()->fetchExtractors(mimeType).isEmpty();
#else
    Q_UNUSED(mimeType)
    return false;
#endif
}

bool mayHaveFacts(const QString &path)
{
    return available() && kindHasFacts(QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name());
}

Facts read(const QString &path, qint64 size, qint64 modified)
{
    {
        QMutexLocker lock(&s_cacheMutex);
        const auto it = s_cache.constFind(path);
        if (it != s_cache.constEnd() && it->size == size && it->modified == modified)
            return it->facts;
    }
    Entry entry;
    entry.size = size;
    entry.modified = modified;
#ifdef PANERO_HAVE_FILEMETADATA
    if (QFileInfo(path).isFile())
        entry.facts = extract(path);
#endif
    QMutexLocker lock(&s_cacheMutex);
    if (s_cache.size() >= CacheLimit)
        s_cache.clear();
    s_cache.insert(path, entry);
    return entry.facts;
}

QString dimensionsText(const Facts &facts)
{
    if (facts.width <= 0 || facts.height <= 0)
        return QString();
    return QStringLiteral("%1 × %2").arg(facts.width).arg(facts.height);
}

QString durationText(double seconds)
{
    if (!(seconds > 0))
        return QString();
    const qint64 total = qMax<qint64>(1, qint64(std::llround(seconds)));
    const qint64 hours = total / 3600;
    const qint64 minutes = (total / 60) % 60;
    const qint64 rest = total % 60;
    if (hours > 0)
        return QStringLiteral("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QLatin1Char('0')).arg(rest, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(minutes).arg(rest, 2, 10, QLatin1Char('0'));
}

QString cameraName(const QString &maker, const QString &model)
{
    const QString make = maker.simplified();
    const QString name = model.simplified();
    if (name.isEmpty())
        return make;
    if (make.isEmpty())
        return name;
    // "Canon" + "Canon EOS R6", "NIKON CORPORATION" + "NIKON D750": the model says it
    const QString firstWord = make.section(QLatin1Char(' '), 0, 0);
    if (name.startsWith(firstWord, Qt::CaseInsensitive))
        return name;
    return make + QLatin1Char(' ') + name;
}
}
