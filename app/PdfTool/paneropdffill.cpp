/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdffill.h"
#include "../ToolKit/paneroprogram.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>

namespace
{
/// Signatures on the page: at most this many pixels per inch.
constexpr int OverlayPpi = 300;
/// A saved signature: at most this wide, in pixels.
constexpr int SignatureWidth = 1600;

QString normalizedText(QString text)
{
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text;
}

/// The field values in the written file are the ones asked for.
QString checkFields(const PaneroPdfDocument &document, const QHash<int, PaneroPdfDocument::FieldValue> &values)
{
    using Kind = PaneroPdfDocument::FormField::Kind;
    int found = 0;
    for (int page = 0; page < document.pageCount() && found < values.size(); ++page) {
        const QList<PaneroPdfDocument::FormField> fields = document.formFields(page);
        for (const PaneroPdfDocument::FormField &field : fields) {
            const auto value = values.constFind(field.id);
            if (value == values.constEnd())
                continue;
            ++found;
            bool same = true;
            switch (field.kind) {
            case Kind::Text:
                same = normalizedText(field.text) == normalizedText(value->text);
                break;
            case Kind::CheckBox:
            case Kind::Radio:
                same = field.checked == value->checked;
                break;
            case Kind::ComboBox:
            case Kind::ListBox:
                same = (field.editable && value->chosen.isEmpty()) ? field.text == value->text : field.chosen == value->chosen;
                break;
            }
            if (!same)
                return i18n("The field “%1” on page %2 does not hold the value given.", field.label.isEmpty() ? field.name : field.label, page + 1);
        }
    }
    if (found < values.size())
        return i18n("The new file lacks form fields.");
    return QString();
}

QString runQpdf(const QString &qpdf, const QStringList &arguments, QByteArray *output = nullptr)
{
    QProcess process;
    process.setProgram(qpdf);
    process.setArguments(arguments);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForStarted(30000))
        return i18n("qpdf could not be started.");
    if (!process.waitForFinished(600000)) {
        process.kill();
        process.waitForFinished(5000);
        return i18n("qpdf did not finish.");
    }
    // 3: written with warnings (a slightly damaged input it repaired)
    if (process.exitStatus() != QProcess::NormalExit || (process.exitCode() != 0 && process.exitCode() != 3)) {
        const QString errors = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return i18n("qpdf could not write the PDF.") + (errors.isEmpty() ? QString() : QStringLiteral("\n") + errors);
    }
    if (output)
        *output = process.readAllStandardOutput();
    return QString();
}

// ---- pages with a TrimBox or a UserUnit (review 6-8) -------------------------------
//
// qpdf fits what it lays over a page into the page's TrimBox (the paper after cutting)
// and turns the page's UserUnit back; a signature stands on the page as Panero shows it,
// the whole CropBox. So for this one step the two entries have other names, as long as
// their own: qpdf then takes the CropBox.

const QVector<QPair<QByteArray, QByteArray>> HiddenNames = {{"/TrimBox", "/PanTrim"}, {"/UserUnit", "/PanUnits"}};

/// The object numbers of @p pages (0-based) in @p file.
QString pageObjects(const QString &qpdf, const QString &file, const QList<int> &pages, QList<int> *objects)
{
    QByteArray list;
    const QString problem = runQpdf(qpdf, {QStringLiteral("--show-pages"), QStringLiteral("--"), file}, &list);
    if (!problem.isEmpty())
        return problem;
    objects->clear();
    for (int page : pages) {
        const QByteArray label = "page " + QByteArray::number(page + 1) + ": ";
        const int at = list.startsWith(label) ? 0 : list.indexOf('\n' + label) + 1;
        const int number = at > 0 || list.startsWith(label) ? list.mid(at + label.size(), 12).split(' ').first().toInt() : 0;
        if (number <= 0)
            return i18n("The pages could not be found in the PDF.");
        *objects << number;
    }
    return QString();
}

/// Whether one of @p objects has one of the two entries.
QString hasBoxes(const QString &qpdf, const QString &file, const QList<int> &objects, bool *has)
{
    *has = false;
    for (int object : objects) {
        QByteArray page;
        const QString problem = runQpdf(qpdf, {QStringLiteral("--show-object=%1").arg(object), QStringLiteral("--"), file}, &page);
        if (!problem.isEmpty())
            return problem;
        for (const auto &name : HiddenNames)
            *has = *has || page.contains(name.first);
    }
    return QString();
}

/// Renames the two entries in @p objects of @p file, which qpdf wrote without object
/// streams (so its cross-reference table is a plain one); @p back: gives the names back.
bool renameBoxes(const QString &path, const QList<int> &objects, bool back)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly) || file.size() < 32)
        return false;
    file.seek(qMax(Q_INT64_C(0), file.size() - 64));
    const QByteArray end = file.readAll();
    const int word = end.lastIndexOf("startxref");
    const qint64 table = word < 0 ? -1 : end.mid(word + 9).trimmed().split('\n').first().toLongLong();
    if (table <= 0 || !file.seek(table) || file.readLine(16) != "xref\n" || !file.readLine(32).startsWith("0 "))
        return false;
    const qint64 entries = file.pos();
    for (int object : objects) {
        if (!file.seek(entries + 20 * qint64(object)))
            return false;
        const qint64 offset = file.read(10).toLongLong();
        if (offset <= 0 || !file.seek(offset))
            return false;
        QByteArray page;
        while (!page.contains("endobj") && !file.atEnd() && page.size() < 16 * 1024 * 1024)
            page += file.read(4096);
        page.truncate(page.indexOf("endobj"));
        if (!page.startsWith(QByteArray::number(object) + " 0 obj"))
            return false;
        for (const auto &name : HiddenNames)
            page.replace(back ? name.second : name.first, back ? name.first : name.second); // (of one length)
        if (!file.seek(offset) || file.write(page) != page.size())
            return false;
    }
    return file.flush();
}

/// The file keeps small objects together in compressed streams (PDF 1.5).
bool isPacked(const QString &path)
{
    QFile file(path);
    const uchar *data = file.open(QIODevice::ReadOnly) ? file.map(0, file.size()) : nullptr;
    return data && QByteArray::fromRawData(reinterpret_cast<const char *>(data), int(qMin(file.size(), Q_INT64_C(1) << 30))).contains("/ObjStm");
}

/// Lays the pages of @p overlay over @p pages of @p source.
QString layOver(const QString &qpdf, const QString &source, const QString &overlay, const QList<int> &pages, const QString &target, const QTemporaryDir &work)
{
    QStringList to;
    for (int page : pages)
        to << QString::number(page + 1);
    const auto arguments = [&](const QString &from, const QString &into) {
        return QStringList{from,
                           QStringLiteral("--overlay"),
                           overlay,
                           QStringLiteral("--to=") + to.join(QLatin1Char(',')),
                           QStringLiteral("--from=1-%1").arg(pages.size()),
                           QStringLiteral("--"),
                           into};
    };
    QList<int> objects;
    bool boxes = false;
    QString problem = pageObjects(qpdf, source, pages, &objects);
    if (problem.isEmpty())
        problem = hasBoxes(qpdf, source, objects, &boxes);
    if (!problem.isEmpty() || !boxes)
        return problem.isEmpty() ? runQpdf(qpdf, arguments(source, target)) : problem;

    const QString plain = work.filePath(QStringLiteral("plain.pdf"));
    const QString over = work.filePath(QStringLiteral("over.pdf"));
    const QString noStreams = QStringLiteral("--object-streams=disable");
    problem = runQpdf(qpdf, {noStreams, source, plain});
    if (problem.isEmpty())
        problem = pageObjects(qpdf, plain, pages, &objects);
    if (problem.isEmpty() && !renameBoxes(plain, objects, false))
        problem = i18n("The page's boxes could not be read.");
    if (problem.isEmpty())
        problem = runQpdf(qpdf, QStringList{noStreams} + arguments(plain, over));
    if (problem.isEmpty())
        problem = pageObjects(qpdf, over, pages, &objects);
    if (problem.isEmpty() && !renameBoxes(over, objects, true))
        problem = i18n("The page's boxes could not be written.");
    // packed again when it was: a PDF with many small objects stays as small as it was
    return problem.isEmpty() ? runQpdf(qpdf, {isPacked(source) ? QStringLiteral("--object-streams=generate") : noStreams, over, target}) : problem;
}
}

namespace PaneroPdfFill
{
QString write(const QString &source, const PaneroPdfDocument::Changes &changes, const QList<Signature> &signatures, const QString &target,
              const QString &qpdf)
{
    if (changes.isEmpty() && signatures.isEmpty())
        return i18n("There is nothing to save.");
    if (QFileInfo(source).canonicalFilePath() == QFileInfo(target).canonicalFilePath())
        return i18n("The PDF cannot be written over itself.");

    PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
    const auto original = PaneroPdfDocument::open(source, QByteArray(), &status);
    if (!original || status != PaneroPdfDocument::Status::Ok)
        return i18n("The PDF cannot be read again.");
    const int pages = original->pageCount();

    // It opened without a password: "protected" is a PDF that may not be printed, changed, … What is
    // added goes into an open copy, which qpdf gives the same protection again (the owner's password
    // stays unknown to Panero). PaneroPdfAppearance cannot write into an encrypted file.
    const bool isProtected = original->isEncrypted();
    QTemporaryDir work;
    if ((!signatures.isEmpty() || isProtected) && !work.isValid())
        return i18n("Panero cannot make a temporary folder.");
    if (isProtected && qpdf.isEmpty())
        return i18n("Changing a protected PDF needs the qpdf program.") + QLatin1Char(' ') + PaneroProgram::missing(QStringLiteral("qpdf"));
    QString filled = source;
    QString result = target;
    if (isProtected) {
        filled = work.filePath(QStringLiteral("open.pdf"));
        result = work.filePath(QStringLiteral("result.pdf"));
        const QString problem = runQpdf(qpdf, {QStringLiteral("--decrypt"), QStringLiteral("--"), source, filled});
        if (!problem.isEmpty())
            return problem;
    }
    // with signatures, the values and notes go into a copy first
    if (!changes.isEmpty()) {
        const QString from = filled;
        filled = signatures.isEmpty() ? result : work.filePath(QStringLiteral("filled.pdf"));
        const QString problem = PaneroPdfDocument::writeChanges(from, changes, filled);
        if (!problem.isEmpty())
            return problem;
    }
    if (!signatures.isEmpty()) {
        if (qpdf.isEmpty())
            return i18n("Signing needs the qpdf program.") + QLatin1Char(' ') + PaneroProgram::missing(QStringLiteral("qpdf"));
        QList<QSizeF> sizes;
        for (int i = 0; i < pages; ++i)
            sizes << original->pageSize(i);
        const QString overlay = work.filePath(QStringLiteral("signatures.pdf"));
        QList<int> signedPages;
        QString problem = writeOverlay(sizes, signatures, overlay, &signedPages);
        if (!problem.isEmpty())
            return problem;
        problem = layOver(qpdf, filled, overlay, signedPages, result, work);
        if (!problem.isEmpty())
            return problem;
    }
    if (isProtected) {
        // (weak: the PDF keeps what it has, also where that is an old one)
        const QString problem = runQpdf(
            qpdf, {QStringLiteral("--allow-weak-crypto"), QStringLiteral("--copy-encryption=") + source, QStringLiteral("--"), result, target});
        if (!problem.isEmpty())
            return problem;
    }

    // checked before it replaces anything
    const auto written = PaneroPdfDocument::open(target, QByteArray(), &status);
    if (!written || status != PaneroPdfDocument::Status::Ok)
        return i18n("The new file cannot be read.");
    if (written->pageCount() != pages)
        return i18n("The new file has %1 pages instead of %2.", written->pageCount(), pages);
    return checkFields(*written, changes.fields);
}

QString writeOverlay(const QList<QSizeF> &pageSizes, const QList<Signature> &signatures, const QString &target, QList<int> *pages)
{
    QList<int> signedPages;
    for (const Signature &signature : signatures) {
        if (signature.page < 0 || signature.page >= pageSizes.size() || signature.image.isNull())
            return i18n("A signature is not on a page of the document.");
        if (!signedPages.contains(signature.page))
            signedPages << signature.page;
    }
    std::sort(signedPages.begin(), signedPages.end());
    if (pages)
        *pages = signedPages;
    if (signedPages.isEmpty())
        return i18n("There is no signature to add.");

    QPdfWriter writer(target);
    writer.setCreator(QStringLiteral("Panero"));
    writer.setResolution(OverlayPpi);
    QPainter painter;
    for (int i = 0; i < signedPages.size(); ++i) {
        const int page = signedPages.at(i);
        const QSizeF size = pageSizes.at(page);
        const QPageLayout layout(QPageSize(size, QPageSize::Point, QString(), QPageSize::ExactMatch), QPageLayout::Portrait, QMarginsF());
        if (i == 0) {
            writer.setPageLayout(layout);
            if (!painter.begin(&writer))
                return i18n("The signatures could not be written.");
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
        } else {
            writer.setPageLayout(layout);
            writer.newPage();
        }
        // in the writer's pixels
        const qreal scale = OverlayPpi / 72.0;
        for (const Signature &signature : signatures) {
            if (signature.page != page)
                continue;
            const QRectF box(signature.area.x() * size.width() * scale,
                             signature.area.y() * size.height() * scale,
                             signature.area.width() * size.width() * scale,
                             signature.area.height() * size.height() * scale);
            QImage image = signature.image;
            // no more pixels than the page shows
            if (image.width() > box.width() * 1.5 && box.width() >= 1)
                image = image.scaled(box.size().toSize() * 1.5, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            painter.drawImage(box, image);
        }
    }
    if (!painter.end())
        return i18n("The signatures could not be written.");
    return QString();
}

QImage fromPhoto(const QImage &photo, int threshold)
{
    if (photo.isNull())
        return QImage();
    threshold = qBound(1, threshold, 255);
    QImage image = photo;
    // a phone photo has far more pixels than a signature needs
    if (image.width() > 2 * SignatureWidth || image.height() > 2 * SignatureWidth)
        image = image.scaled(2 * SignatureWidth, 2 * SignatureWidth, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    image = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            const int grey = qGray(pixel);
            if (grey >= threshold) {
                line[x] = qRgba(0, 0, 0, 0);
                continue;
            }
            // the darker, the more opaque: soft edges, solid ink
            const int alpha = qMin(255, (threshold - grey) * 2 * 255 / threshold);
            line[x] = qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), alpha);
        }
    }
    return trimmed(image);
}

QImage trimmed(const QImage &image)
{
    if (image.isNull())
        return QImage();
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    int left = argb.width(), right = -1, top = argb.height(), bottom = -1;
    for (int y = 0; y < argb.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); ++x) {
            if (qAlpha(line[x]) <= 16)
                continue;
            left = qMin(left, x);
            right = qMax(right, x);
            top = qMin(top, y);
            bottom = qMax(bottom, y);
        }
    }
    if (right < 0)
        return QImage();
    const int margin = 4;
    const QRect box = QRect(QPoint(left, top), QPoint(right, bottom)).adjusted(-margin, -margin, margin, margin).intersected(argb.rect());
    QImage result = argb.copy(box);
    if (result.width() > SignatureWidth)
        result = result.scaledToWidth(SignatureWidth, Qt::SmoothTransformation);
    return result;
}

QString signatureFolder()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/signatures");
    if (QDir().mkpath(folder))
        QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadUser | QFile::WriteUser | QFile::ExeUser);
    return folder;
}

QStringList signatures()
{
    QStringList result;
    const QFileInfoList files = QDir(signatureFolder()).entryInfoList({QStringLiteral("*.png")}, QDir::Files, QDir::Time);
    for (const QFileInfo &file : files)
        result << file.absoluteFilePath();
    return result;
}

QString addSignature(const QImage &image, QString *error)
{
    const QString folder = signatureFolder();
    QString path;
    for (int i = 0; path.isEmpty() || QFileInfo::exists(path); ++i)
        path = folder + QStringLiteral("/signature-%1%2.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss")), i ? QStringLiteral("-%1").arg(i) : QString());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !image.save(&file, "PNG") || !file.commit()) {
        if (error)
            *error = i18n("The signature could not be saved in %1.", folder);
        return QString();
    }
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser);
    return path;
}

bool removeSignature(const QString &path)
{
    const QFileInfo file(path);
    if (file.canonicalPath() != QFileInfo(signatureFolder()).canonicalFilePath())
        return false;
    return QFile::remove(file.absoluteFilePath());
}
}
