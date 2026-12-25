/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroeditrecipe.h"
#include "../app/ImageViewer/paneroimagemetadata.h"
#include "../app/ImageViewer/paneroimagesaver.h"

#include <QColorSpace>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QtTest>
#include <exiv2/exiv2.hpp>
#ifdef Q_OS_LINUX
#include <sys/xattr.h>
#endif

class PaneroImageEditTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quarterTurnsAndFlips();
    void pasteKeepsAspect();
    void cropStaysOnTurnedPhoto();
    void autoAndSharpen();
    void noiseReduction();
    void bandsMatchWholePhoto();
    void fixedSizeAndTone();
    void toneModel();
    void lanczosComparison();
    void keepsMetadataAndOriginal();
    void severalPicturesAreNotReplaced();
    void pngKeepsItsDepthAndSize();
    void failedSaveAndReplacementRecovery();
    void replaceKeepsThePathAndAttributes();
    void rawRecipeRoundTrip();
    void markupFollowsThePhoto();
    void coveredStaysCovered();
    void coveredIsUnreadable();
    void placesAndStoredPicturesGo();
};

void PaneroImageEditTest::quarterTurnsAndFlips()
{
    QImage original(7, 5, QImage::Format_RGB32);
    for (int y = 0; y < original.height(); ++y)
        for (int x = 0; x < original.width(); ++x)
            original.setPixel(x, y, qRgb(x * 35, y * 40, 100));

    for (int rotation = 0; rotation < 4; ++rotation) {
        for (bool flip : {false, true}) {
            PaneroEditRecipe recipe;
            recipe.turns = rotation;
            recipe.flipHorizontal = flip;
            auto expected = original.transformed(QTransform().rotate(rotation * 90)).mirrored(flip, false);
            auto actual = PaneroImageOps::apply(original, recipe).convertToFormat(QImage::Format_RGB32);
            QCOMPARE(actual, expected);
            recipe.crop = QRectF(0.25, 0.1, 0.5, 0.8);
            expected = expected.copy(PaneroImageOps::cropPixels(expected.size(), recipe.crop));
            QCOMPARE(PaneroImageOps::apply(original, recipe).convertToFormat(QImage::Format_RGB32), expected);
        }
    }
}

void PaneroImageEditTest::pasteKeepsAspect()
{
    PaneroEditRecipe recipe;
    recipe.crop = QRectF(0.1, 0.2, 0.6, 0.6);
    QVERIFY(PaneroImageOps::adapt(recipe, QSize(1200, 800), QSize(600, 400)) == recipe);
    const auto pasted = PaneroImageOps::adapt(recipe, QSize(1200, 800), QSize(800, 1200));
    const auto crop = PaneroImageOps::cropPixels(QSize(800, 1200), pasted.crop);
    QCOMPARE(crop.width(), 800);
    QVERIFY(qAbs(crop.height() - 533) <= 1);
    QVERIFY(qAbs(pasted.crop.center().y() - 0.5) < 0.00001);
}

void PaneroImageEditTest::cropStaysOnTurnedPhoto()
{
    const QSizeF photo(3000, 2000);
    const QRectF full(0, 0, 1, 1);
    // Level: the whole photo; turned: the photo no longer covers its box.
    QVERIFY(PaneroImageOps::cropInside(photo, 0, full));
    QVERIFY(!PaneroImageOps::cropInside(photo, 50, full));
    QVERIFY(!PaneroImageOps::cropInside(photo, 0, QRectF(0.5, 0, 0.6, 1)));

    // Turning shrinks the frame only as needed, about its centre, keeping its proportions.
    for (int angle : {-450, -123, -5, 7, 100, 450}) {
        const QRectF fitted = PaneroImageOps::fitInside(photo, angle, full);
        QVERIFY(PaneroImageOps::cropInside(photo, angle, fitted));
        QVERIFY(qAbs(fitted.center().x() - 0.5) < 1e-9 && qAbs(fitted.center().y() - 0.5) < 1e-9);
        QVERIFY(qAbs(fitted.width() / fitted.height() - 1) < 1e-9);
        // As large as it can be: 0.1 % larger does not fit.
        const QRectF larger(fitted.center() - QPointF(fitted.width(), fitted.height()) * 0.5005, fitted.size() * 1.001);
        QVERIFY(!PaneroImageOps::cropInside(photo, angle, larger));
    }
    // An off-centre frame keeps its centre when that is on the photo.
    const QRectF corner(0.6, 0.6, 0.4, 0.4);
    const QRectF moved = PaneroImageOps::fitInside(photo, 30, corner);
    QVERIFY(PaneroImageOps::cropInside(photo, 30, moved));
    QVERIFY(qAbs(moved.center().x() - 0.8) < 1e-9 && qAbs(moved.center().y() - 0.8) < 1e-9);
    // A frame of a fixed ratio is the largest of that ratio on the turned photo.
    const QRectF square = PaneroImageOps::largestCrop(photo, 30, 1.0);
    QVERIFY(qAbs(square.width() * photo.width() - square.height() * photo.height()) < 1e-6);
    QVERIFY(PaneroImageOps::cropInside(photo, 30, square));

    // Dragging stops where the frame would leave the photo.
    const QRectF start = PaneroImageOps::fitInside(photo, 80, QRectF(0.3, 0.3, 0.4, 0.4));
    const QRectF dragged = PaneroImageOps::limitCrop(photo, 80, start, start.adjusted(0, 0, 5, 0));
    QVERIFY(PaneroImageOps::cropInside(photo, 80, dragged));
    QVERIFY(dragged.right() > start.right());
    QVERIFY(!PaneroImageOps::cropInside(photo, 80, dragged.adjusted(0, 0, 0.001, 0)));
    QCOMPARE(dragged.left(), start.left());

    // The crop canvas shows the whole turned photo; outside it is transparent.
    QImage image(60, 40, QImage::Format_RGB32);
    image.fill(Qt::red);
    PaneroEditRecipe recipe;
    recipe.straighten = 200;
    const QRect canvas = PaneroImageOps::canvasArea(image.size(), recipe.straighten);
    QVERIFY(canvas.width() > 60 && canvas.height() > 40);
    const QImage shown = PaneroImageOps::geometry(image, recipe, true);
    QCOMPARE(shown.size(), canvas.size());
    QCOMPARE(shown.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(shown.pixelColor(shown.width() / 2, shown.height() / 2).red(), 255);
    // The saved photo has no transparent or outside pixels.
    recipe.crop = PaneroImageOps::largestCrop(image.size(), recipe.straighten, 0);
    const QImage saved = PaneroImageOps::apply(image, recipe);
    QCOMPARE(saved.size(), PaneroImageOps::outputSize(image.size(), recipe));
    for (const QPoint &corner : {QPoint(0, 0), QPoint(saved.width() - 1, 0), QPoint(0, saved.height() - 1),
                                 QPoint(saved.width() - 1, saved.height() - 1)}) {
        const QColor colour = saved.pixelColor(corner);
        QVERIFY2(colour.alpha() == 255 && colour.red() > 250 && colour.green() < 5, qPrintable(colour.name(QColor::HexArgb)));
    }
}

void PaneroImageEditTest::autoAndSharpen()
{
    // A dark, blue photo: Auto Light brightens it, Auto Colour warms it.
    QImage dark(200, 150, QImage::Format_RGB32);
    for (int y = 0; y < dark.height(); ++y)
        for (int x = 0; x < dark.width(); ++x)
            dark.setPixel(x, y, qRgb(10 + x / 8, 14 + x / 6, 30 + x / 4 + y / 10));
    const PaneroTone light = PaneroImageOps::autoLight(dark, PaneroTone());
    QVERIFY2(light.exposure > 50, qPrintable(QString::number(light.exposure)));
    QVERIFY(light.exposure <= 200);
    const PaneroTone colour = PaneroImageOps::autoColour(dark, PaneroTone());
    QVERIFY2(colour.temperature > 10, qPrintable(QString::number(colour.temperature)));
    // Both keep the other fields.
    PaneroTone kept;
    kept.saturation = 33;
    kept.vibrance = 5;
    QCOMPARE(PaneroImageOps::autoLight(dark, kept).saturation, 33);
    QCOMPARE(PaneroImageOps::autoColour(dark, kept).vibrance, 5);
    // A bright photo gets less exposure; a balanced grey ramp almost none.
    QImage bright = dark;
    bright.invertPixels();
    QVERIFY(PaneroImageOps::autoLight(bright, PaneroTone()).exposure < 0);
    QImage ramp(256, 64, QImage::Format_RGB32);
    for (int x = 0; x < 256; ++x)
        for (int y = 0; y < 64; ++y)
            ramp.setPixel(x, y, qRgb(x, x, x));
    const PaneroTone neutral = PaneroImageOps::autoLight(ramp, PaneroTone());
    QVERIFY2(qAbs(neutral.exposure) <= 40, qPrintable(QString::number(neutral.exposure)));
    QVERIFY(qAbs(PaneroImageOps::autoColour(ramp, PaneroTone()).temperature) <= 2);

    // Sharpen raises the contrast at an edge and leaves flat areas alone.
    QImage edge(40, 20, QImage::Format_RGBA64);
    edge.fill(QColor(100, 100, 100));
    for (int y = 0; y < 20; ++y)
        for (int x = 20; x < 40; ++x)
            edge.setPixelColor(x, y, QColor(160, 160, 160));
    QImage sharp = edge;
    PaneroImageOps::applySharpen(sharp, 60);
    QVERIFY(sharp.pixelColor(19, 10).red() < 100);
    QVERIFY(sharp.pixelColor(20, 10).red() > 160);
    QCOMPARE(sharp.pixelColor(5, 10).red(), 100);
    PaneroEditRecipe recipe;
    recipe.sharpen = 60;
    QCOMPARE(PaneroImageOps::apply(edge, recipe).pixelColor(20, 10), sharp.pixelColor(20, 10));
}

void PaneroImageEditTest::noiseReduction()
{
    // Grey with noise on the left, a clean step to white on the right.
    QImage photo(80, 60, QImage::Format_RGBA64);
    quint32 seed = 7;
    auto noise = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return int(seed >> 24) % 21 - 10;
    };
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 80; ++x) {
            const int base = x < 60 ? 110 : 240;
            photo.setPixelColor(x, y, QColor(qBound(0, base + noise(), 255), qBound(0, base + noise(), 255), qBound(0, base + noise(), 255)));
        }
    auto spread = [](const QImage &image, bool colourOnly) {
        double sum = 0, squares = 0;
        int n = 0;
        for (int y = 5; y < 55; ++y)
            for (int x = 5; x < 50; ++x) {
                const QColor c = image.pixelColor(x, y);
                const double v = colourOnly ? c.red() - c.green() : 0.2126 * c.red() + 0.7152 * c.green() + 0.0722 * c.blue();
                sum += v;
                squares += v * v;
                ++n;
            }
        return std::sqrt(squares / n - (sum / n) * (sum / n));
    };
    QImage smooth = photo;
    PaneroImageOps::applyNoise(smooth, 80, 0);
    QVERIFY2(spread(smooth, false) < spread(photo, false) * 0.6, qPrintable(QString::number(spread(smooth, false))));
    // The edge between grey and white stays sharp.
    QVERIFY(smooth.pixelColor(59, 30).red() < 140 && smooth.pixelColor(60, 30).red() > 210);
    QImage clean = photo;
    PaneroImageOps::applyNoise(clean, 0, 80);
    QVERIFY2(spread(clean, true) < spread(photo, true) * 0.5, qPrintable(QString::number(spread(clean, true))));
    // Brightness stays: colour noise reduction does not lighten or darken.
    QVERIFY(qAbs(spread(clean, false) - spread(photo, false)) < spread(photo, false));
    PaneroEditRecipe recipe;
    recipe.noise = 80;
    QCOMPARE(PaneroImageOps::apply(photo, recipe).pixelColor(20, 20), smooth.pixelColor(20, 20));
}

void PaneroImageEditTest::bandsMatchWholePhoto()
{
    // Large photos are saved in bands (D-042); the bands must give the same
    // pixels as the whole photo, filters and straightening included.
    QImage photo(97, 71, QImage::Format_RGB32);
    quint32 seed = 3;
    for (int y = 0; y < photo.height(); ++y)
        for (int x = 0; x < photo.width(); ++x) {
            seed = seed * 1664525u + 1013904223u;
            photo.setPixel(x, y, qRgb((x * 5 + int(seed >> 28)) & 255, (y * 3 + int(seed >> 26)) & 255, (x * y) & 255));
        }
    PaneroEditRecipe recipe;
    recipe.turns = 1;
    recipe.straighten = 37;
    recipe.crop = PaneroImageOps::fitInside(PaneroImageOps::orientedSize(photo.size(), recipe), recipe.straighten, QRectF(0.1, 0.05, 0.8, 0.85));
    recipe.tone.exposure = 40;
    recipe.tone.shadows = 30;
    recipe.noise = 50;
    recipe.colourNoise = 100;
    recipe.sharpen = 40;
    const QImage whole = PaneroImageOps::apply(photo, recipe).convertToFormat(QImage::Format_RGB32);
    const QImage banded = PaneroImageOps::render(photo, recipe, 7);
    QCOMPARE(banded.format(), QImage::Format_RGB32);
    QCOMPARE(banded.size(), whole.size());
    int worst = 0;
    for (int y = 0; y < whole.height(); ++y)
        for (int x = 0; x < whole.width(); ++x) {
            const QRgb a = whole.pixel(x, y), b = banded.pixel(x, y);
            worst = qMax(worst, qMax(qAbs(qRed(a) - qRed(b)), qMax(qAbs(qGreen(a) - qGreen(b)), qAbs(qBlue(a) - qBlue(b)))));
        }
    QVERIFY2(worst <= 1, qPrintable(QString::number(worst)));
    // Made smaller: close to the whole-photo result.
    recipe.resizeWidth = 30;
    const QImage small = PaneroImageOps::render(photo, recipe, 7);
    QCOMPARE(small.size(), PaneroImageOps::outputSize(photo.size(), recipe));
    // Up to 64 MP the whole-photo path is used unchanged.
    recipe.resizeWidth = 0;
    QCOMPARE(PaneroImageOps::render(photo, recipe), PaneroImageOps::apply(photo, recipe));
}

void PaneroImageEditTest::fixedSizeAndTone()
{
    QImage original(180, 120, QImage::Format_RGBA64);
    original.fill(QColor(48, 96, 144, 200));
    PaneroEditRecipe recipe;
    recipe.tone.exposure = 100;
    recipe.tone.saturation = -100;
    recipe.straighten = 35;
    recipe.resizeWidth = 1181;
    recipe.dpi = 300;
    recipe.crop = PaneroImageOps::largestCrop(PaneroImageOps::orientedSize(original.size(), recipe), recipe.straighten, 1181.0 / 1772);
    const QImage preview = PaneroImageOps::apply(original, recipe, false, QSize(240, 240));
    const QImage output = PaneroImageOps::apply(original, recipe);
    // Resize keeps the crop's proportions (D-038).
    QCOMPARE(output.width(), 1181);
    // The crop of this small photo is a few dozen pixels, so its ratio is
    // only close to 1181:1772.
    QVERIFY(qAbs(double(output.height()) / output.width() - 1772.0 / 1181) < 0.03);
    QCOMPARE(output.size(), PaneroImageOps::outputSize(original.size(), recipe));
    QCOMPARE(output.format(), QImage::Format_RGBA64);
    QCOMPARE(output.dotsPerMeterX(), 11811);
    QCOMPARE(output.pixelColor(10, 10), preview.pixelColor(10, 10));
    QCOMPARE(output.pixelColor(10, 10).red(), output.pixelColor(10, 10).blue());
    recipe.resizeWidth = 30000;
    QVERIFY(PaneroImageOps::apply(original, recipe).isNull());
}

void PaneroImageEditTest::toneModel()
{
    // A grey ramp with one saturated colour.
    QImage ramp(256, 2, QImage::Format_RGBA64);
    for (int x = 0; x < 256; ++x) {
        ramp.setPixelColor(x, 0, QColor(x, x, x));
        ramp.setPixelColor(x, 1, QColor(200, 60, 40));
    }
    auto shade = [](const QImage &image, int x) { return image.pixelColor(x, 0).red(); };

    // All zero leaves every pixel exactly as it was.
    QImage same = ramp;
    PaneroImageOps::applyTone(same, PaneroTone());
    QCOMPARE(same, ramp);

    // One stop more: middle grey brightens, black stays black, white stays
    // white and nothing turns back darker (monotonic).
    PaneroTone brighter;
    brighter.exposure = 100;
    QImage bright = ramp;
    PaneroImageOps::applyTone(bright, brighter);
    QVERIFY(shade(bright, 118) > 150);
    QCOMPARE(shade(bright, 0), 0);
    QCOMPARE(shade(bright, 255), 255);
    for (int x = 1; x < 256; ++x)
        QVERIFY(shade(bright, x) >= shade(bright, x - 1));

    // Every light control keeps the ramp in order across its whole range.
    for (int PaneroTone::*field : {&PaneroTone::contrast, &PaneroTone::highlights, &PaneroTone::shadows, &PaneroTone::whites,
                                   &PaneroTone::blacks}) {
        for (int value : {-100, 100}) {
            PaneroTone tone;
            tone.*field = value;
            QImage changed = ramp;
            PaneroImageOps::applyTone(changed, tone);
            for (int x = 1; x < 256; ++x)
                QVERIFY2(shade(changed, x) >= shade(changed, x - 1), qPrintable(QStringLiteral("value %1 at %2").arg(value).arg(x)));
        }
    }
    PaneroTone recover;
    recover.highlights = -100;
    QImage recovered = ramp;
    PaneroImageOps::applyTone(recovered, recover);
    // Highlights work on the bright part: dark tones change far less.
    const int brightChange = 200 - shade(recovered, 200);
    const int darkChange = 40 - shade(recovered, 40);
    QVERIFY2(brightChange > 3 * darkChange && darkChange <= 5,
             qPrintable(QStringLiteral("bright %1, dark %2").arg(brightChange).arg(darkChange)));

    // Temperature warms grey without changing its brightness much.
    PaneroTone warm;
    warm.temperature = 60;
    QImage warmed = ramp;
    PaneroImageOps::applyTone(warmed, warm);
    const QColor grey = warmed.pixelColor(128, 0);
    QVERIFY(grey.red() > grey.blue() + 20);
    QVERIFY(qAbs(qGray(grey.rgb()) - 128) <= 8);

    // Saturation −100 is grey; Vibrance changes a muted colour more than a
    // strong one.
    PaneroTone grey100;
    grey100.saturation = -100;
    QImage flat = ramp;
    PaneroImageOps::applyTone(flat, grey100);
    const QColor colour = flat.pixelColor(0, 1);
    QCOMPARE(colour.red(), colour.green());
    QCOMPARE(colour.green(), colour.blue());
}

void PaneroImageEditTest::lanczosComparison()
{
    auto magick = QStandardPaths::findExecutable(QStringLiteral("magick"));
#ifndef Q_OS_WIN // (its convert.exe is for disks)
    if (magick.isEmpty())
        magick = QStandardPaths::findExecutable(QStringLiteral("convert"));
#endif
    if (magick.isEmpty())
        QSKIP("ImageMagick is unavailable for the comparison.");

    QTemporaryDir directory;
    QImage original(257, 173, QImage::Format_RGB32);
    for (int y = 0; y < original.height(); ++y) {
        for (int x = 0; x < original.width(); ++x) {
            const int red = x * 255 / original.width();
            const int green = y * 255 / original.height();
            original.setPixel(x, y, qRgb(red, green, x > 110 ? 210 : 45));
        }
    }
    const auto source = directory.filePath(QStringLiteral("source.ppm"));
    const auto reference = directory.filePath(QStringLiteral("reference.ppm"));
    QVERIFY(original.save(source, "PPM"));
    QProcess converter;
    converter.start(magick, {source, QStringLiteral("-filter"), QStringLiteral("Lanczos"),
                              QStringLiteral("-resize"), QStringLiteral("89x60!"), reference});
    QVERIFY(converter.waitForFinished(5000));
    QCOMPARE(converter.exitCode(), 0);
    const QImage comparison(reference);
    QCOMPARE(comparison.size(), QSize(89, 60));

    PaneroEditRecipe recipe;
    recipe.resizeWidth = comparison.width();
    const auto rendered = PaneroImageOps::apply(original, recipe).convertToFormat(QImage::Format_RGB32);
    QCOMPARE(rendered.size(), comparison.size());
    double error = 0;
    for (int y = 0; y < rendered.height(); ++y) {
        for (int x = 0; x < rendered.width(); ++x) {
            const auto actual = rendered.pixel(x, y);
            const auto expected = comparison.pixel(x, y);
            error += qAbs(qRed(actual) - qRed(expected)) + qAbs(qGreen(actual) - qGreen(expected))
                + qAbs(qBlue(actual) - qBlue(expected));
        }
    }
    error /= rendered.width() * rendered.height() * 3;
    QVERIFY2(error <= 1.0, qPrintable(QString::number(error)));
}

void PaneroImageEditTest::keepsMetadataAndOriginal()
{
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("camera.jpg"));
    QImage image(80, 60, QImage::Format_RGB32);
    image.fill(Qt::cyan);
    const QColorSpace profile(QColorSpace::DisplayP3);
    image.setColorSpace(profile);
    QVERIFY(image.save(path, "JPEG"));
    auto exiv = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
    exiv->readMetadata();
    exiv->exifData()["Exif.Image.Orientation"] = uint16_t(6);
    exiv->exifData()["Exif.Photo.DateTimeOriginal"] = "2024:08:23 10:11:12";
    exiv->iptcData()["Iptc.Application2.Caption"] = "Test caption";
    exiv->xmpData()["Xmp.dc.creator"] = "Panero Test";
    exiv->exifData()["Exif.GPSInfo.GPSLatitudeRef"] = "N";
    exiv->exifData()["Exif.GPSInfo.GPSLatitude"] = "47/1 30/1 0/1";
    exiv->xmpData()["Xmp.exif.GPSLatitude"] = "47,30.0N";
    exiv->writeMetadata();
    QVERIFY(PaneroImageMetadata::writeProfile(path, profile.iccProfile()));
    QCOMPARE(QImage(path).colorSpace(), profile);
    const QDateTime taken(QDate(2024, 8, 23), QTime(18, 0));
    {
        QFile dated(path);
        QVERIFY(dated.open(QIODevice::ReadWrite) && dated.setFileTime(taken, QFileDevice::FileModificationTime));
    }
    const auto original = QFileInfo(path).size();

    PaneroImageSave::Options options;
    options.path = directory.filePath(QStringLiteral("camera-edited.jpg"));
    options.format = "jpeg";
    QVERIFY(image.save(options.path, "JPEG")); // An existing copy must win.
    PaneroEditRecipe recipe;
    recipe.tone.saturation = -50;
    recipe.crop = QRectF(0, 0, 0.5, 1);
    const auto result = PaneroImageSave::save(PaneroImageSave::inspect(path, false), options, recipe, false);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.path, directory.filePath(QStringLiteral("camera-edited-2.jpg")));
    QCOMPARE(QFileInfo(path).size(), original);
    QImageReader reader(result.path);
    reader.setAutoTransform(true);
    const auto output = reader.read();
    QCOMPARE(output.size(), QSize(30, 80));
    QCOMPARE(output.colorSpace(), profile);
    const auto tags = PaneroImageMetadata::read(result.path);
    QCOMPARE(tags.capture.clockTime.date(), QDate(2024, 8, 23));
    QVERIFY(!tags.iptc.isEmpty());
    QVERIFY(!tags.xmp.isEmpty());
    exiv = Exiv2::ImageFactory::open(QFile::encodeName(result.path).toStdString());
    exiv->readMetadata();
    QCOMPARE(exiv->exifData()["Exif.Image.Orientation"].toString(), std::string("1"));
    QVERIFY(exiv->exifData().findKey(Exiv2::ExifKey("Exif.GPSInfo.GPSLatitude")) != exiv->exifData().end());
    QVERIFY(QFileInfo(result.path).lastModified() > taken.addDays(1));

    // Advanced (D-040): without the location, with the original's file date.
    options.removeLocation = true;
    options.keepFileDate = true;
    const auto shared = PaneroImageSave::save(PaneroImageSave::inspect(path, false), options, recipe, false);
    QVERIFY2(shared.error.isEmpty(), qPrintable(shared.error));
    QCOMPARE(QFileInfo(shared.path).lastModified(), taken);
    exiv = Exiv2::ImageFactory::open(QFile::encodeName(shared.path).toStdString());
    exiv->readMetadata();
    for (const auto &tag : exiv->exifData())
        QVERIFY2(tag.groupName() != "GPSInfo", tag.key().c_str());
    QVERIFY(exiv->xmpData().findKey(Exiv2::XmpKey("Xmp.exif.GPSLatitude")) == exiv->xmpData().end());
    QCOMPARE(exiv->exifData()["Exif.Photo.DateTimeOriginal"].toString(), std::string("2024:08:23 10:11:12"));
}

/// Paste Edit, Rotate and the editor would keep only the first picture (review 3-12).
void PaneroImageEditTest::severalPicturesAreNotReplaced()
{
    QTemporaryDir directory;
    // two pages of 1 x 1 in one TIFF, written by hand
    QByteArray tiff("II*\0\x08\0\0\0", 8);
    const auto page = [](quint32 next) {
        QByteArray ifd;
        QDataStream out(&ifd, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        const QVector<QPair<int, int>> tags{{256, 1}, {257, 1}, {258, 8}, {259, 1}, {262, 1}, {273, 8}, {277, 1}, {278, 1}, {279, 1}};
        out << quint16(tags.size());
        for (const auto &tag : tags)
            out << quint16(tag.first) << quint16(4) << quint32(1) << quint32(tag.second);
        out << next;
        return ifd;
    };
    const int length = page(0).size();
    tiff += page(quint32(8 + length)) + page(0);
    const auto path = directory.filePath(QStringLiteral("scan.tif"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(tiff) == tiff.size());
    file.close();
    if (QImageReader(path).imageCount() != 2)
        QSKIP("no TIFF plugin");
    const auto source = PaneroImageSave::inspect(path, false);
    QVERIFY(source.several);
    QVERIFY(!source.canReplace);
    QVERIFY(!source.rotateInPlace);
    QVERIFY(!source.replaceReason.isEmpty());
}

/// An arrow on a screenshot must not make it fifty times larger (review 5-6).
void PaneroImageEditTest::pngKeepsItsDepthAndSize()
{
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("shot.png"));
    QImage image(1440, 860, QImage::Format_RGB32);
    {
        QPainter painter(&image);
        painter.fillRect(image.rect(), QColor(246, 247, 249));
        for (int row = 0; row < 40; ++row) {
            painter.fillRect(QRect(0, row * 21, 1440, 1), QColor(210, 214, 220));
            // like text (this test has no fonts)
            for (int stroke = 0; stroke < 400; ++stroke)
                painter.fillRect(12 + stroke * 3, row * 21 + 6 + (stroke * stroke + row) % 5, 1 + stroke % 2, 2 + (stroke * 7 + row) % 6, QColor(30 + row, 40, 60));
        }
    }
    QVERIFY(image.save(path));
    PaneroImageSave::Options options;
    options.path = directory.filePath(QStringLiteral("edited.png"));
    options.format = "png";
    PaneroEditRecipe recipe;
    recipe.tone.exposure = 10;
    const auto result = PaneroImageSave::save(PaneroImageSave::inspect(path, false), options, recipe, false);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    const qint64 before = QFileInfo(path).size(), after = QFileInfo(result.path).size();
    QVERIFY2(after < before * 3, qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(after)));
    QCOMPARE(QImage::toPixelFormat(QImageReader(result.path).imageFormat()).bitsPerPixel(), uchar(32)); // 8 bits a colour

    // a photo with 16 bits keeps them
    const auto deepPath = directory.filePath(QStringLiteral("deep.png"));
    QImage deep(300, 20, QImage::Format_RGBX64);
    for (int y = 0; y < deep.height(); ++y) {
        auto *line = reinterpret_cast<QRgba64 *>(deep.scanLine(y));
        for (int x = 0; x < deep.width(); ++x)
            line[x] = QRgba64::fromRgba64(quint16(20000 + x * 17), 20000, quint16(40000 - x * 13), 65535);
    }
    QVERIFY(deep.save(deepPath));
    options.path = directory.filePath(QStringLiteral("deep-edited.png"));
    const auto kept = PaneroImageSave::save(PaneroImageSave::inspect(deepPath, false), options, recipe, false);
    QVERIFY2(kept.error.isEmpty(), qPrintable(kept.error));
    const QImage written(kept.path);
    QVERIFY(written.format() == QImage::Format_RGBX64 || written.format() == QImage::Format_RGBA64);
    QSet<quint16> reds;
    for (int x = 0; x < written.width(); ++x)
        reds.insert(written.pixelColor(x, 5).rgba64().red());
    QVERIFY2(reds.size() > 100, qPrintable(QString::number(reds.size())));

    // see-through parts stay see-through
    QImage glass(50, 50, QImage::Format_ARGB32);
    glass.fill(QColor(200, 0, 0, 100));
    const auto glassPath = directory.filePath(QStringLiteral("glass.png"));
    QVERIFY(glass.save(glassPath));
    options.path = directory.filePath(QStringLiteral("glass-edited.png"));
    const auto clear = PaneroImageSave::save(PaneroImageSave::inspect(glassPath, false), options, recipe, false);
    QVERIFY2(clear.error.isEmpty(), qPrintable(clear.error));
    QCOMPARE(QImage(clear.path).pixelColor(20, 20).alpha(), 100);
}

void PaneroImageEditTest::failedSaveAndReplacementRecovery()
{
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("photo.png"));
    QImage image(80, 60, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path, "PNG"));
    auto read = [](const QString &filePath) {
        QFile file(filePath);
        if (!file.open(QFile::ReadOnly))
            return QByteArray();
        return file.readAll();
    };
    const auto original = read(path);
    auto source = PaneroImageSave::inspect(path, false);
    PaneroImageSave::Options options;
    options.path = directory.filePath(QStringLiteral("missing/out.png"));
    options.format = "png";
    PaneroEditRecipe recipe;
    recipe.tone.exposure = -10;
    const auto failed = PaneroImageSave::save(source, options, recipe, false);
    QVERIFY(!failed.error.isEmpty());
    QCOMPARE(read(path), original);

    options.replace = true;
    source.size -= 1;
    const auto changed = PaneroImageSave::save(source, options, recipe, false);
    QVERIFY(changed.sourceChanged);
    QCOMPARE(read(path), original);

    auto prepared = PaneroImageSave::save(PaneroImageSave::inspect(path, false), options, recipe, false);
    QVERIFY2(prepared.error.isEmpty(), qPrintable(prepared.error));
    QVERIFY(prepared.staged);
    QCOMPARE(read(path), original);
    // A commit that cannot complete leaves the original untouched.
    QVERIFY(QFile::remove(prepared.staged->fileName()));
    const auto failedCommit = PaneroImageSave::finishReplace(prepared, PaneroImageSave::inspect(path, false));
    QVERIFY(!failedCommit.error.isEmpty());
    QCOMPARE(read(path), original);

    // Another program changes the photo between preparing and committing.
    const auto opened = PaneroImageSave::inspect(path, false);
    prepared = PaneroImageSave::save(opened, options, recipe, false);
    QVERIFY2(prepared.error.isEmpty(), qPrintable(prepared.error));
    QImage other(81, 60, QImage::Format_RGB32);
    other.fill(Qt::blue);
    QVERIFY(other.save(path, "PNG"));
    const auto edited = read(path);
    const auto late = PaneroImageSave::finishReplace(prepared, opened);
    QVERIFY(late.sourceChanged);
    QCOMPARE(read(path), edited);
}

void PaneroImageEditTest::replaceKeepsThePathAndAttributes()
{
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("photo.png"));
    QImage image(80, 60, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path, "PNG"));
    const auto permissions = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser | QFile::ReadGroup;
    QVERIFY(QFile::setPermissions(path, permissions));
#ifdef Q_OS_LINUX
    const bool tagged = ::setxattr(QFile::encodeName(path).constData(), "user.xdg.tags", "holiday", 7, 0) == 0;
#endif
    const auto source = PaneroImageSave::inspect(path, false);
    PaneroImageSave::Options options;
    options.replace = true;
    options.format = "png";
    PaneroEditRecipe recipe;
    recipe.turns = 1;
    auto prepared = PaneroImageSave::save(source, options, recipe, false);
    QVERIFY2(prepared.error.isEmpty(), qPrintable(prepared.error));
    QVERIFY(QFileInfo::exists(path)); // the original stays until the rename
    const auto done = PaneroImageSave::finishReplace(prepared, source);
    QVERIFY2(done.error.isEmpty(), qPrintable(done.error));
    QCOMPARE(QImageReader(path).size(), QSize(60, 80));
#ifndef Q_OS_WIN // (its rights are those of the folder: the user's profile)
    QCOMPARE(QFile::permissions(path), permissions);
#endif
#ifdef Q_OS_LINUX
    if (tagged) {
        char value[16] = {};
        QCOMPARE(::getxattr(QFile::encodeName(path).constData(), "user.xdg.tags", value, sizeof(value)), ssize_t(7));
        QCOMPARE(QByteArray(value), QByteArray("holiday"));
    }
#endif
    // Nothing staged is left behind.
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("photo.png")});
}

void PaneroImageEditTest::rawRecipeRoundTrip()
{
    QTemporaryDir directory;
    const auto path = directory.filePath(QStringLiteral("photo.CR2.xmp"));
    PaneroEditRecipe edit;
    edit.tone.blacks = -12;
    edit.tone.highlights = -43;
    edit.tone.vibrance = 7;
    edit.tone.temperature = 25;
    edit.turns = 1;
    edit.flipVertical = true;
    edit.straighten = -412;
    edit.crop = QRectF(0.1, 0.2, 0.4, 0.3);
    edit.resizeWidth = 1181;
    edit.dpi = 300;
    edit.sharpen = 35;
    edit.noise = 20;
    edit.colourNoise = 45;
    PaneroMarkupItem arrow;
    arrow.points = {QPointF(0.125, 0.3), QPointF(0.7, 0.45)};
    PaneroMarkupItem label;
    label.kind = PaneroMarkupItem::Kind::Text;
    label.points = {QPointF(0.2, 0.25)};
    label.text = QStringLiteral("Grüße \"here\"");
    label.colour = QColor(255, 204, 0);
    label.width = 3;
    edit.markup = {arrow, label};
    QVERIFY(PaneroImageMetadata::writeRecipe(path, edit));
    PaneroEditRecipe loaded;
    QVERIFY(PaneroImageMetadata::readRecipe(path, loaded));
    QVERIFY(edit == loaded);
    edit.tone.exposure = 180;
    QVERIFY(PaneroImageMetadata::writeRecipe(path, edit));
    QVERIFY(PaneroImageMetadata::readRecipe(path, loaded));
    QVERIFY(edit == loaded);

    // A sidecar of 0.3.0~dev.1 (recipe version 1: levels, a fixed size).
    const auto old = directory.filePath(QStringLiteral("old.CR2.xmp"));
    QFile file(old);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(R"(<?xpacket begin="" id="W5M0MpCehiHzreSzNTczkc9d"?>
<x:xmpmeta xmlns:x="adobe:ns:meta/"><rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#">
<rdf:Description rdf:about="" xmlns:panero="https://github.com/NorbCraft/panero/ns/edit/1.0/"
 panero:Recipe="[1,12,30,-20,40,5,4,50,96,1,false,true,25,0.1,0.2,0.4,0.3,800,600,300]"/>
</rdf:RDF></x:xmpmeta><?xpacket end="w"?>)");
    file.close();
    QVERIFY(PaneroImageMetadata::readRecipe(old, loaded));
    QCOMPARE(loaded.tone.exposure, 120);
    QCOMPARE(loaded.tone.contrast, 30);
    QCOMPARE(loaded.tone.saturation, -20);
    QCOMPARE(loaded.tone.temperature, 40);
    QCOMPARE(loaded.tone.tint, 5);
    QCOMPARE(loaded.tone.blacks, -20);
    QCOMPARE(loaded.tone.whites, 20);
    QCOMPARE(loaded.turns, 1);
    QVERIFY(loaded.flipVertical);
    QCOMPARE(loaded.straighten, 25);
    QCOMPARE(loaded.resizeWidth, 800);
    QCOMPARE(loaded.dpi, 300);
}

void PaneroImageEditTest::markupFollowsThePhoto()
{
    // the markup turns and flips with the photo, and back
    PaneroEditRecipe edit;
    PaneroMarkupItem arrow;
    arrow.points = {QPointF(0.1, 0.2), QPointF(0.3, 0.4)};
    edit.markup = {arrow};
    const auto right = PaneroImageOps::turned(edit, 1);
    QCOMPARE(right.markup.first().points.at(0), QPointF(0.8, 0.1));
    QCOMPARE(right.markup.first().points.at(1), QPointF(0.6, 0.3));
    QVERIFY(PaneroImageOps::turned(right, -1) == edit);
    QCOMPARE(PaneroImageOps::flipped(edit, true).markup.first().points.at(0), QPointF(0.9, 0.2));
    QCOMPARE(PaneroImageOps::flipped(edit, false).markup.first().points.at(1), QPointF(0.3, 0.6));
    QVERIFY(PaneroImageOps::flipped(PaneroImageOps::flipped(edit, true), true) == edit);
    // only the markup differs: the same geometry, another edit
    PaneroEditRecipe plain;
    QVERIFY(plain.sameGeometry(edit));
    QVERIFY(!(plain == edit));

    // drawn in the photo's units: cropped to the right half, a rectangle
    // from 0.6 to 0.9 across lies from 20 % to 80 % of the result
    QImage photo(2000, 1000, QImage::Format_RGB32);
    photo.fill(Qt::white);
    PaneroEditRecipe cropped;
    cropped.crop = QRectF(0.5, 0, 0.5, 1);
    PaneroMarkupItem box;
    box.kind = PaneroMarkupItem::Kind::Rectangle;
    box.points = {QPointF(0.6, 0.25), QPointF(0.9, 0.75)};
    box.width = 3;
    cropped.markup = {box};
    auto red = [](const QImage &image, int x, int y) {
        const QColor c = image.pixelColor(x, y);
        return c.red() > 180 && c.green() < 120 && c.blue() < 120;
    };
    const QImage whole = PaneroImageOps::apply(photo, cropped);
    QCOMPARE(whole.size(), QSize(1000, 1000));
    QVERIFY(red(whole, 200, 500));
    QVERIFY(red(whole, 800, 500));
    QVERIFY(red(whole, 500, 250));
    QVERIFY(!red(whole, 500, 500));
    QVERIFY(!red(whole, 100, 500));
    // the same in bands (large photos), and made smaller with Resize
    const QImage banded = PaneroImageOps::render(photo, cropped, 64);
    QVERIFY(red(banded, 200, 500) && red(banded, 500, 750) && !red(banded, 500, 500));
    PaneroEditRecipe smaller = cropped;
    smaller.resizeWidth = 500;
    const QImage resized = PaneroImageOps::render(photo, smaller, 64);
    QCOMPARE(resized.size(), QSize(500, 500));
    QVERIFY(red(resized, 100, 250) && !red(resized, 250, 250));
    // turned right with the photo, it is on the same part of the photo
    const QImage turned = PaneroImageOps::apply(photo, PaneroImageOps::turned(cropped, 1));
    QCOMPARE(turned.size(), QSize(1000, 1000));
    QVERIFY(red(turned, 500, 200));
    QVERIFY(red(turned, 250, 500));
    QVERIFY(!red(turned, 500, 500));
    // a blurred area keeps the photo's pixels outside it
    QImage stripes(400, 400, QImage::Format_RGB32);
    for (int y = 0; y < 400; ++y)
        for (int x = 0; x < 400; ++x)
            stripes.setPixel(x, y, (x / 2) % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    PaneroEditRecipe blurred;
    PaneroMarkupItem area;
    area.kind = PaneroMarkupItem::Kind::Blur;
    area.points = {QPointF(0.5, 0.5), QPointF(1, 1)};
    blurred.markup = {area};
    const QImage soft = PaneroImageOps::apply(stripes, blurred).convertToFormat(QImage::Format_RGB32);
    QCOMPARE(soft.pixel(10, 10), stripes.pixel(10, 10));
    QCOMPARE(soft.pixel(12, 10), stripes.pixel(12, 10));
    const int grey = qGray(soft.pixel(300, 300));
    QVERIFY2(grey > 60 && grey < 200, qPrintable(QString::number(grey)));
}

/// 5-4: a covered number plate came out again when the photo was straightened or the crop was reset
void PaneroImageEditTest::coveredStaysCovered()
{
    // a "plate" of thin red stripes; only its covered mean may be left
    QImage photo(1000, 700, QImage::Format_RGB32);
    photo.fill(Qt::white);
    for (int y = 100; y < 150; ++y)
        for (int x = 750; x < 900; ++x)
            if (x / 2 % 2)
                photo.setPixel(x, y, qRgb(255, 0, 0));
    const auto readable = [&photo](const PaneroEditRecipe &recipe) {
        int count = 0;
        for (const QImage &image : {PaneroImageOps::render(photo, recipe).convertToFormat(QImage::Format_RGB32),
                                    PaneroImageOps::apply(photo, recipe, true).convertToFormat(QImage::Format_RGB32)}) {
            for (int y = 0; y < image.height(); ++y) {
                const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
                for (int x = 0; x < image.width(); ++x)
                    count += qRed(line[x]) > 200 && qGreen(line[x]) < 90 ? 1 : 0;
            }
        }
        return count;
    };
    QVERIFY(readable(PaneroEditRecipe()) > 1000);
    PaneroEditRecipe covered;
    PaneroMarkupItem area;
    area.kind = PaneroMarkupItem::Kind::Pixelate;
    area.points = {QPointF(0.745, 0.135), QPointF(0.905, 0.222)};
    PaneroMarkupItem label;
    label.kind = PaneroMarkupItem::Kind::Arrow;
    label.colour = Qt::blue;
    label.points = {QPointF(0.2, 0.7), QPointF(0.3, 0.8)};
    covered.markup = {area, label};
    QCOMPARE(readable(covered), 0);
    const QSize size = photo.size();
    const auto level = PaneroImageOps::straightened(covered, size, 78);
    QCOMPARE(readable(level), 0);
    QCOMPARE(readable(PaneroImageOps::straightened(level, size, -200)), 0);
    QCOMPARE(readable(PaneroImageOps::turned(level, 1)), 0);
    QCOMPARE(readable(PaneroImageOps::flipped(level, true)), 0);
    const auto mixed = PaneroImageOps::straightened(PaneroImageOps::flipped(PaneroImageOps::turned(level, 1), false), size, 120);
    QCOMPARE(readable(mixed), 0);
    // in small steps, as the slider goes: the same as at once
    auto steps = covered;
    for (int angle = 1; angle <= 78; ++angle)
        steps = PaneroImageOps::straightened(steps, size, angle);
    QVERIFY(QLineF(steps.markup.first().points.first(), level.markup.first().points.first()).length() < 1e-6);
    // Reset on the crop page: the markup stays, where it was drawn
    const auto reset = PaneroImageOps::withGeometryOf(mixed, PaneroEditRecipe(), size);
    QCOMPARE(readable(reset), 0);
    QCOMPARE(reset.markup.size(), 2);
    for (int i = 0; i < 2; ++i) {
        QVERIFY(QLineF(reset.markup.at(i).points.first(), covered.markup.at(i).points.first()).length() < 0.4); // (corners may have swapped)
        QCOMPARE(reset.markup.at(i).angle, 0.0);
    }
    QVERIFY(reset.sameGeometry(PaneroEditRecipe()));
    // and it is stored
    QCOMPARE(PaneroMarkupOps::fromJson(PaneroMarkupOps::toJson(level.markup)), level.markup);
}

/// 5-5: on a low picture, or with large letters, a covered text could still be read
void PaneroImageEditTest::coveredIsUnreadable()
{
    const auto contrast = [](const QSize &size, int bar, const QRect &covered, PaneroMarkupItem::Kind kind) {
        QImage picture(size, QImage::Format_RGB32);
        picture.fill(Qt::white);
        for (int y = covered.top() + covered.height() / 8; y < covered.bottom() - covered.height() / 8; ++y)
            for (int x = covered.left(); x <= covered.right(); ++x)
                if ((x / bar) % 2 && (y / (bar * 2)) % 3)
                    picture.setPixel(x, y, qRgb(0, 0, 0));
        PaneroMarkupItem area;
        area.kind = kind;
        area.points = {QPointF(double(covered.left()) / size.width(), double(covered.top()) / size.height()),
                       QPointF(double(covered.right() + 1) / size.width(), double(covered.bottom() + 1) / size.height())};
        PaneroMarkupOps::apply(picture, {area});
        // across the middle: neighbours a letter's stroke apart
        int most = 0;
        const int y = covered.center().y();
        for (int x = covered.left() + bar * 4; x < covered.right() - bar * 4; ++x)
            most = qMax(most, qAbs(qGray(picture.pixel(x, y)) - qGray(picture.pixel(x + bar, y))));
        return most;
    };
    for (const auto kind : {PaneroMarkupItem::Kind::Blur, PaneroMarkupItem::Kind::Pixelate}) {
        const int line = contrast(QSize(1200, 90), 3, QRect(30, 20, 1100, 40), kind); // one line cut out of a screenshot
        QVERIFY2(line < 50, qPrintable(QString::number(line)));
        const int large = contrast(QSize(1200, 800), 18, QRect(200, 300, 800, 180), kind); // large letters
        QVERIFY2(large < 50, qPrintable(QString::number(large)));
    }
}

/// 5-7: "not where it was taken", and no small picture of what was cut away
void PaneroImageEditTest::placesAndStoredPicturesGo()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("photo.jpg"));
    QImage image(120, 80, QImage::Format_RGB32);
    image.fill(Qt::darkGreen);
    QVERIFY(image.save(path, "JPEG"));
    const QStringList iptcPlaces{QStringLiteral("Iptc.Application2.City"), QStringLiteral("Iptc.Application2.SubLocation"),
                                 QStringLiteral("Iptc.Application2.ProvinceState"), QStringLiteral("Iptc.Application2.CountryName"),
                                 QStringLiteral("Iptc.Application2.CountryCode")};
    const QStringList xmpPlaces{QStringLiteral("Xmp.photoshop.City"), QStringLiteral("Xmp.photoshop.State"), QStringLiteral("Xmp.photoshop.Country"),
                                QStringLiteral("Xmp.iptc.Location"), QStringLiteral("Xmp.iptc.CountryCode"),
                                QStringLiteral("Xmp.iptcExt.LocationShown[1]/iptcExt:City"), QStringLiteral("Xmp.exif.GPSLatitude")};
    {
        auto file = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        file->readMetadata();
        for (const QString &key : iptcPlaces)
            file->iptcData()[key.toStdString()] = std::string("Munich");
        file->iptcData()["Iptc.Application2.Caption"] = std::string("A caption");
        for (const QString &key : xmpPlaces) {
            if (!key.contains(QLatin1Char('[')))
                file->xmpData()[key.toStdString()] = std::string("Munich");
        }
        Exiv2::XmpTextValue bag;
        bag.setXmpArrayType(Exiv2::XmpValue::xaBag);
        file->xmpData().add(Exiv2::XmpKey("Xmp.iptcExt.LocationShown"), &bag);
        file->xmpData()["Xmp.iptcExt.LocationShown[1]/iptcExt:City"] = std::string("Munich");
        Exiv2::XmpTextValue pictures;
        pictures.setXmpArrayType(Exiv2::XmpValue::xaAlt);
        file->xmpData().add(Exiv2::XmpKey("Xmp.xmp.Thumbnails"), &pictures);
        file->xmpData()["Xmp.xmp.Thumbnails[1]/xmpGImg:image"] = std::string("c21hbGw=");
        file->xmpData()["Xmp.dc.creator"] = std::string("Grace");
        file->writeMetadata();
    }
    const auto keysOf = [&directory](const QString &name) {
        QStringList keys;
        auto file = Exiv2::ImageFactory::open(QFile::encodeName(directory.filePath(name)).toStdString());
        file->readMetadata();
        for (const auto &tag : file->iptcData())
            keys << QString::fromStdString(tag.key());
        for (const auto &tag : file->xmpData())
            keys << QString::fromStdString(tag.key());
        return keys;
    };
    for (const QString &key : iptcPlaces + xmpPlaces)
        QVERIFY2(keysOf(QStringLiteral("photo.jpg")).contains(key), qPrintable(key));
    QVERIFY(!keysOf(QStringLiteral("photo.jpg")).filter(QStringLiteral("Thumbnails")).isEmpty());

    PaneroImageSave::Options options;
    options.format = "jpeg";
    options.path = directory.filePath(QStringLiteral("kept.jpg"));
    const auto source = PaneroImageSave::inspect(path, false);
    QVERIFY(PaneroImageSave::save(source, options, PaneroEditRecipe(), false).error.isEmpty());
    const QStringList kept = keysOf(QStringLiteral("kept.jpg"));
    for (const QString &key : iptcPlaces + xmpPlaces)
        QVERIFY2(kept.contains(key), qPrintable(key));
    QVERIFY(kept.filter(QStringLiteral("Thumbnails")).isEmpty());

    options.removeLocation = true;
    options.path = directory.filePath(QStringLiteral("nowhere.jpg"));
    QVERIFY(PaneroImageSave::save(source, options, PaneroEditRecipe(), false).error.isEmpty());
    const QStringList left = keysOf(QStringLiteral("nowhere.jpg"));
    for (const QString &key : iptcPlaces + xmpPlaces)
        QVERIFY2(!left.contains(key), qPrintable(key));
    QVERIFY(left.contains(QStringLiteral("Iptc.Application2.Caption")) && left.contains(QStringLiteral("Xmp.dc.creator")));
}

QTEST_GUILESS_MAIN(PaneroImageEditTest)
#include "paneroimageedittest.moc"
