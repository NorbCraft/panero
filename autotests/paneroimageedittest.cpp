/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroeditrecipe.h"
#include "../app/ImageViewer/paneroimagemetadata.h"
#include "../app/ImageViewer/paneroimagesaver.h"

#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QImageReader>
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
    void fixedSizeAndTone();
    void lanczosComparison();
    void keepsMetadataAndOriginal();
    void failedSaveAndReplacementRecovery();
    void replaceKeepsThePathAndAttributes();
    void rawRecipeRoundTrip();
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

void PaneroImageEditTest::fixedSizeAndTone()
{
    QImage original(180, 120, QImage::Format_RGBA64);
    original.fill(QColor(48, 96, 144, 200));
    PaneroEditRecipe recipe;
    recipe.tone.exposure = 10;
    recipe.tone.saturation = -100;
    recipe.straighten = 35;
    recipe.fixedPixels = QSize(1181, 1772);
    recipe.dpi = 300;
    recipe.crop = PaneroImageOps::fitRatio(recipe.crop, PaneroImageOps::geometrySize(original.size(), recipe), 1181.0 / 1772);
    const QImage preview = PaneroImageOps::apply(original, recipe, false, QSize(240, 240));
    const QImage output = PaneroImageOps::apply(original, recipe);
    QCOMPARE(output.size(), recipe.fixedPixels);
    QCOMPARE(output.format(), QImage::Format_RGBA64);
    QCOMPARE(output.dotsPerMeterX(), 11811);
    QCOMPARE(output.pixelColor(10, 10), preview.pixelColor(10, 10));
    QCOMPARE(output.pixelColor(10, 10).red(), output.pixelColor(10, 10).blue());
    recipe.fixedPixels = QSize(30000, 30000);
    QVERIFY(PaneroImageOps::apply(original, recipe).isNull());
}

void PaneroImageEditTest::lanczosComparison()
{
    auto magick = QStandardPaths::findExecutable(QStringLiteral("magick"));
    if (magick.isEmpty())
        magick = QStandardPaths::findExecutable(QStringLiteral("convert"));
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
                              QStringLiteral("-resize"), QStringLiteral("89x59!"), reference});
    QVERIFY(converter.waitForFinished(5000));
    QCOMPARE(converter.exitCode(), 0);
    const QImage comparison(reference);
    QCOMPARE(comparison.size(), QSize(89, 59));

    PaneroEditRecipe recipe;
    recipe.fixedPixels = comparison.size();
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
    exiv->writeMetadata();
    QVERIFY(PaneroImageMetadata::writeProfile(path, profile.iccProfile()));
    QCOMPARE(QImage(path).colorSpace(), profile);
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
    QCOMPARE(QFile::permissions(path), permissions);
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
    edit.tone.black = 12;
    edit.tone.midtone = 43;
    edit.turns = 1;
    edit.flipVertical = true;
    edit.crop = QRectF(0.1, 0.2, 0.4, 0.3);
    edit.fixedPixels = QSize(1181, 1772);
    edit.dpi = 300;
    QVERIFY(PaneroImageMetadata::writeRecipe(path, edit));
    PaneroEditRecipe loaded;
    QVERIFY(PaneroImageMetadata::readRecipe(path, loaded));
    QVERIFY(edit == loaded);
    edit.tone.exposure = 18;
    QVERIFY(PaneroImageMetadata::writeRecipe(path, edit));
    QVERIFY(PaneroImageMetadata::readRecipe(path, loaded));
    QVERIFY(edit == loaded);
}

QTEST_GUILESS_MAIN(PaneroImageEditTest)
#include "paneroimageedittest.moc"
