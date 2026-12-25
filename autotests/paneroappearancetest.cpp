/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero's look (D-024): the file icon layer (Papirus for files, folders and
// drives, the desktop's theme for everything else), the default icon theme,
// the bundled font, and the guard that applies Panero's look again when a Qt
// platform theme (qt5ct, the KDE/GTK integration) changes the palette, style,
// font, icon theme or style sheet - without looping.

#include "paneroappearance.h"
#include "paneroiconthemes.h"
#include "panerostyle.h"
#include "panerotheme.h"
#include "Dialogs/paneropopup.h"
#include "ToolKit/panerocolours.h"
#include "krglobal.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImage>
#include <QPainter>
#include <QPushButton>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QWidget>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>

#include <functional>

// the only KrGlobal member PaneroAppearance uses
KConfig *KrGlobal::config = nullptr;

namespace
{
QTemporaryDir *s_root = nullptr;

void writeFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(content);
}

/// a one-colour PNG icon (no SVG plugin needed)
void writeIcon(const QString &path, const QColor &color, int size)
{
    QDir().mkpath(QFileInfo(path).path());
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(color);
    image.save(path, "PNG");
}

/// a platform theme that sets its own palette again whenever the application's changes
class FightingTheme : public QObject
{
public:
    int rounds = 0;
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange && rounds < 50
            && QApplication::palette().color(QPalette::Window) != QColor(0xff, 0, 0)) {
            QTimer::singleShot(0, this, [this]() {
                ++rounds;
                QPalette red;
                red.setColor(QPalette::Window, QColor(0xff, 0, 0));
                QApplication::setPalette(red);
            });
        }
        return false;
    }
};
} // namespace

class PaneroAppearanceTest : public QObject
{
    Q_OBJECT
    KConfig *m_config = nullptr;

    KConfigGroup look() { return KConfigGroup(m_config, PaneroTheme::GROUP); }

private:
    /// Panero's icons are used: Papirus for the files; on Windows the desktop's own
    static bool hasPanerosIcons(bool dark = false)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(dark)
        return QIcon::themeName() == QLatin1String("TestDesktop");
#else
        return QIcon::themeName().startsWith(dark ? QLatin1String("panero-files-Papirus-Dark-") : QLatin1String("panero-files-Papirus-"));
#endif
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(s_root && s_root->isValid());
        m_config = new KConfig(s_root->path() + QStringLiteral("/panerorc"), KConfig::SimpleConfig);
        KrGlobal::config = m_config;
        look().writeEntry("Theme", 1); // light, whatever the test machine prefers
        look().writeEntry("Panero Style", true);
    }
    /// review 10-1, 10-6, 10-12: what says something can be read, what can be ticked can be seen
    void coloursCanBeRead_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void coloursCanBeRead()
    {
        using namespace PaneroColours;
        QFETCH(bool, dark);
        const QPalette p = PaneroAppearance::paneroPalette(dark);
        const auto above = [&p](QPalette::ColorGroup group, QPalette::ColorRole ink, QPalette::ColorRole ground, double wanted) {
            const double found = ratio(p.color(group, ink), p.color(group, ground));
            if (found < wanted)
                qWarning() << group << ink << "on" << ground << found << "of" << wanted;
            return found >= wanted;
        };
        for (QPalette::ColorRole ground : {QPalette::Window, QPalette::Base, QPalette::AlternateBase, QPalette::Button}) {
            QVERIFY(above(QPalette::Active, QPalette::PlaceholderText, ground, Readable));
            QVERIFY(above(QPalette::Disabled, QPalette::ButtonText, ground, Visible));
        }
        QVERIFY(above(QPalette::Active, QPalette::Link, QPalette::Window, Readable)); // text in the accent colour
        QVERIFY(above(QPalette::Active, QPalette::HighlightedText, QPalette::Highlight, Readable));

        QApplication::setPalette(p);
        // the main button of a pop-up while it is off
        QPushButton button(QStringLiteral("\u2588\u2588\u2588\u2588"));
        PaneroPopup::styleButton(&button, PaneroPopup::Primary);
        button.setEnabled(false);
        button.resize(120, 40);
        const QImage off = button.grab().toImage();
        QVERIFY2(ratio(off.pixelColor(60, 20), off.pixelColor(14, 20)) >= 2.9, qPrintable(off.pixelColor(60, 20).name() + off.pixelColor(14, 20).name()));
        // an empty check box and radio button
        PaneroStyle style;
        for (QStyle::PrimitiveElement box : {QStyle::PE_IndicatorCheckBox, QStyle::PE_IndicatorRadioButton}) {
            QImage picture(30, 30, QImage::Format_ARGB32);
            picture.fill(p.color(QPalette::Window));
            QPainter painter(&picture);
            QStyleOptionButton option;
            option.palette = p;
            option.rect = QRect(8, 8, 14, 14);
            option.state = QStyle::State_Enabled | QStyle::State_Off;
            style.drawPrimitive(box, &option, &painter);
            painter.end();
            const QColor edge = picture.pixelColor(8, 15), inside = picture.pixelColor(12, 15);
            QVERIFY2(ratio(edge, inside) >= 2.6, qPrintable(edge.name() + inside.name())); // (the line is smoothed)
        }
        QApplication::setPalette(QApplication::style()->standardPalette());
    }

    /// review 10-12: the green and red of KDE's parts belong to the look
    void coloursOfKdesParts()
    {
        look().writeEntry("Theme", 2);
        PaneroAppearance::instance()->apply();
        const QString path = qApp->property("KDE_COLOR_SCHEME_PATH").toString();
        QVERIFY(QFile::exists(path));
        const KConfig scheme(path, KConfig::SimpleConfig);
        const KConfigGroup view(&scheme, "Colors:View");
        const QColor ground = PaneroTheme::readColor(view.readEntry("BackgroundNormal", QString()));
        QCOMPARE(ground, QApplication::palette().color(QPalette::Base));
        for (const char *key : {"ForegroundNormal", "ForegroundInactive", "ForegroundPositive", "ForegroundNegative", "ForegroundNeutral", "ForegroundLink"})
            QVERIFY2(PaneroColours::ratio(PaneroTheme::readColor(view.readEntry(key, QString())), ground) >= PaneroColours::Readable, key);
        look().writeEntry("Theme", 1);
        PaneroAppearance::instance()->apply();
        QVERIFY(qApp->property("KDE_COLOR_SCHEME_PATH").toString() != path);
    }

    void cleanupTestCase()
    {
        KrGlobal::config = nullptr;
        delete m_config;
    }

    void defaultIconThemeIsPapirus()
    {
#ifdef Q_OS_WIN
        QCOMPARE(PaneroAppearance::defaultIconTheme(), QStringLiteral("desktop"));
        QSKIP("Windows' own icons are used there");
#endif
        QVERIFY(PaneroAppearance::iconThemeExists(QStringLiteral("Papirus")));
        QCOMPARE(PaneroAppearance::defaultIconTheme(), QStringLiteral("Papirus"));
        QVERIFY(PaneroIconThemes::isFileIconTheme(QStringLiteral("Papirus-Dark")));
        QVERIFY(!PaneroIconThemes::isFileIconTheme(QStringLiteral("Win11")));
        // Panero's own copy is found before one on the system search path
        QVERIFY(PaneroIconThemes::themeDirectory(QStringLiteral("Papirus")).contains(QLatin1String("/panero/icons/Papirus")));
    }

    void fileIconLayer()
    {
#ifdef Q_OS_WIN
        QSKIP("Windows' own icons are used there");
#endif
        const QString layer = PaneroIconThemes::fileIconLayer(QStringLiteral("Papirus"), QStringLiteral("TestDesktop"));
        QCOMPARE(layer, QStringLiteral("panero-files-Papirus-2-TestDesktop"));
        QIcon::setThemeName(layer);
        // files, folders and drives from Papirus, the rest from the desktop's theme
        const QPixmap folder = QIcon::fromTheme(QStringLiteral("folder")).pixmap(16, 16);
        QCOMPARE(folder.toImage().pixelColor(8, 8), QColor(0x52, 0x94, 0xe2)); // Papirus' blue
        const QPixmap copy = QIcon::fromTheme(QStringLiteral("edit-copy")).pixmap(16, 16);
        QVERIFY(!copy.isNull());
        QCOMPARE(copy.toImage().pixelColor(8, 8), QColor(0x00, 0x80, 0x00)); // the desktop theme's, not Papirus' red one
        const QPixmap drive = QIcon::fromTheme(QStringLiteral("drive-harddisk")).pixmap(22, 22);
        QCOMPARE(drive.toImage().pixelColor(8, 8), QColor(0x30, 0x30, 0x30));
        // the generated index.theme lists only the kept contexts and inherits the desktop's theme
        QFile index(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                    + QStringLiteral("/panero/icon-themes/") + layer + QStringLiteral("/index.theme"));
        QVERIFY(index.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(index.readAll());
        QVERIFY(text.contains(QLatin1String("Inherits=TestDesktop,hicolor")));
        QVERIFY(text.contains(QLatin1String("16x16/places")));
        QVERIFY(text.contains(QLatin1String("ScaledDirectories=16x16@2x/places")));
        QVERIFY(!text.contains(QLatin1String("actions")));
        // unknown theme: the base stays
        QCOMPARE(PaneroIconThemes::fileIconLayer(QStringLiteral("NoSuchTheme"), QStringLiteral("TestDesktop")), QStringLiteral("TestDesktop"));
    }

    void applyUsesPaneroLook()
    {
        PaneroAppearance::instance()->apply();
        QVERIFY(QApplication::style()->objectName().compare(QLatin1String("fusion"), Qt::CaseInsensitive) == 0
                || QApplication::style()->inherits("QStyleSheetStyle"));
        QCOMPARE(QApplication::palette().color(QPalette::Window), PaneroAppearance::paneroPalette(false).color(QPalette::Window));
        QVERIFY(hasPanerosIcons());
        QVERIFY(!qApp->styleSheet().isEmpty());
        if (!PaneroAppearance::bundledFontFamily().isEmpty())
            QCOMPARE(QApplication::font().family(), PaneroAppearance::bundledFontFamily());
        QTest::qWait(50); // the guard's first check after start finds nothing to do
        QCOMPARE(PaneroAppearance::instance()->reapplyCount(), 0);
    }

    void dark()
    {
        look().writeEntry("Theme", 2);
        PaneroAppearance::instance()->apply();
        QVERIFY(hasPanerosIcons(true));
        look().writeEntry("Theme", 1);
        PaneroAppearance::instance()->apply();
        QVERIFY(hasPanerosIcons());
        QVERIFY(!QIcon::themeName().contains(QLatin1String("Dark")));
    }

    /// the edges of fields and menus, and the symbol on a selected row (review 10-16)
    void edgesAndSymbols_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }

    void edgesAndSymbols()
    {
        QFETCH(bool, dark);
        const QPalette colours = PaneroAppearance::paneroPalette(dark);
        const QColor window = colours.color(QPalette::Window);
        PaneroStyle style;
        const auto edge = [&](const std::function<void(QPainter *, const QRect &)> &draw) {
            QImage image(60, 40, QImage::Format_RGB32);
            image.fill(window);
            QPainter painter(&image);
            draw(&painter, image.rect());
            painter.end();
            return image.pixelColor(30, 0);
        };
        const QColor field = edge([&](QPainter *painter, const QRect &rect) {
            QStyleOptionFrame option;
            option.palette = colours;
            option.rect = rect;
            option.state = QStyle::State_Enabled;
            option.lineWidth = 1;
            style.drawPrimitive(QStyle::PE_FrameLineEdit, &option, painter);
        });
        QVERIFY2(PaneroColours::ratio(field, window) > 1.4, qPrintable(field.name() + QLatin1String(" on ") + window.name()));
        const QColor menu = edge([&](QPainter *painter, const QRect &rect) {
            QStyleOption option;
            option.palette = colours;
            option.rect = rect;
            style.drawPrimitive(QStyle::PE_FrameMenu, &option, painter);
        });
        QVERIFY2(PaneroColours::ratio(menu, window) > 1.4, qPrintable(menu.name() + QLatin1String(" on ") + window.name()));

        QPixmap symbol(16, 16);
        symbol.fill(colours.color(QPalette::WindowText));
        QStyleOption option;
        option.palette = colours;
        QCOMPARE(style.generatedIconPixmap(QIcon::Selected, symbol, &option).toImage().pixelColor(8, 8), colours.color(QPalette::HighlightedText));
        symbol.fill(QColor(0xe0, 0x40, 0x20)); // a picture in colours stays as it is
        QCOMPARE(style.generatedIconPixmap(QIcon::Selected, symbol, &option).toImage().pixelColor(8, 8), QColor(0xe0, 0x40, 0x20));
    }

    void desktopIconsAndFont()
    {
        look().writeEntry("Icon Theme", "desktop");
        look().writeEntry("Font", "desktop");
        PaneroAppearance::instance()->apply();
        QCOMPARE(QIcon::themeName(), QStringLiteral("TestDesktop"));
        QCOMPARE(QApplication::font().family(), QFontDatabase::systemFont(QFontDatabase::GeneralFont).family());
        look().deleteEntry("Icon Theme");
        look().deleteEntry("Font");
        PaneroAppearance::instance()->apply();
        QVERIFY(hasPanerosIcons());
    }

    void guardPalette()
    {
        const int before = PaneroAppearance::instance()->reapplyCount();
        QPalette other;
        other.setColor(QPalette::Window, QColor(0x12, 0x34, 0x56));
        QApplication::setPalette(other); // as qt5ct does with its colour scheme
        QTRY_COMPARE(QApplication::palette().color(QPalette::Window), PaneroAppearance::paneroPalette(false).color(QPalette::Window));
        QCOMPARE(PaneroAppearance::instance()->reapplyCount(), before + 1);
        QTest::qWait(50); // our own change does not trigger another round
        QCOMPARE(PaneroAppearance::instance()->reapplyCount(), before + 1);
    }

    void guardStyleSheetAndFont()
    {
        const QString sheet = qApp->styleSheet();
        const QFont font = QApplication::font();
        qApp->setStyleSheet(QStringLiteral("QWidget { color: red; }") + sheet); // qt5ct prepends its own
        QApplication::setFont(QFont(QStringLiteral("Monospace"), 15));
        QTRY_COMPARE(qApp->styleSheet(), sheet);
        if (!PaneroAppearance::bundledFontFamily().isEmpty())
            QTRY_COMPARE(QApplication::font(), font);
    }

    void guardIconThemeAndStyle()
    {
        const QString theme = QIcon::themeName();
        QWidget window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // qt5ct sets its icon theme without any event; Panero checks when the window is activated again
        QIcon::setThemeName(QStringLiteral("TestDesktop"));
        QEvent activate(QEvent::ApplicationActivate);
        QCoreApplication::sendEvent(qApp, &activate);
        QTRY_COMPARE(QIcon::themeName(), theme);
        // a new desktop theme becomes the base of the file icon layer
        QIcon::setThemeName(QStringLiteral("OtherDesktop"));
        PaneroAppearance::instance()->guard();
#ifndef Q_OS_WIN
        QCOMPARE(QIcon::themeName(), QStringLiteral("panero-files-Papirus-2-OtherDesktop"));
#endif
        // another style (qt5ct-style, the desktop's)
        auto fusion = []() {
            const QStyle *style = QApplication::style();
            bool found = style->objectName() == QLatin1String("fusion");
            for (QObject *child : style->children()) // (a style sheet style wraps the real one)
                found = found || child->objectName() == QLatin1String("fusion");
            return found;
        };
        QVERIFY(fusion());
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Windows")));
        QVERIFY(!fusion());
        QTRY_VERIFY(fusion());
    }

    void guardDoesNotLoop()
    {
        QTest::qWait(11000); // a new guard window
        FightingTheme fighter;
        qApp->installEventFilter(&fighter);
        const int before = PaneroAppearance::instance()->reapplyCount();
        QPalette red;
        red.setColor(QPalette::Window, QColor(0xff, 0, 0));
        QApplication::setPalette(red);
        QTest::qWait(1000);
        qApp->removeEventFilter(&fighter);
        const int rounds = PaneroAppearance::instance()->reapplyCount() - before;
        QVERIFY2(rounds >= 1 && rounds <= 5, qPrintable(QString::number(rounds)));
        QVERIFY(fighter.rounds < 50);
    }

    void guardOffWithoutPaneroStyle()
    {
        look().writeEntry("Panero Style", false);
        PaneroAppearance::instance()->apply();
        const int before = PaneroAppearance::instance()->reapplyCount();
        QPalette other;
        other.setColor(QPalette::Window, QColor(0x12, 0x34, 0x56));
        QApplication::setPalette(other);
        QTest::qWait(50);
        QCOMPARE(QApplication::palette().color(QPalette::Window), QColor(0x12, 0x34, 0x56));
        QCOMPARE(PaneroAppearance::instance()->reapplyCount(), before);
        look().writeEntry("Panero Style", true);
    }
};

int main(int argc, char **argv)
{
    // icon themes: Panero's Papirus copy (share/panero/icons), the desktop's theme
    // (TestDesktop) and another one; everything in a temporary XDG tree
    QTemporaryDir root;
    s_root = &root;
    const QString data = root.path() + QStringLiteral("/data");
    const QString papirus = data + QStringLiteral("/panero/icons/Papirus");
    const QString papirusDark = data + QStringLiteral("/panero/icons/Papirus-Dark");
    for (const QString &dir : {papirus, papirusDark}) {
        writeFile(dir + QStringLiteral("/index.theme"),
                  "[Icon Theme]\nName=Papirus\nInherits=breeze,hicolor\n"
                  "Directories=16x16/actions,16x16/places,22x22/devices\nScaledDirectories=16x16@2x/places\n\n"
                  "[16x16/actions]\nContext=Actions\nSize=16\nType=Fixed\n\n"
                  "[16x16/places]\nContext=Places\nSize=16\nType=Fixed\n\n"
                  "[16x16@2x/places]\nContext=Places\nSize=16\nScale=2\nType=Fixed\n\n"
                  "[22x22/devices]\nContext=Devices\nSize=22\nType=Fixed\n");
        writeIcon(dir + QStringLiteral("/16x16/places/folder.png"), QColor(0x52, 0x94, 0xe2), 16);
        writeIcon(dir + QStringLiteral("/16x16@2x/places/folder.png"), QColor(0x52, 0x94, 0xe2), 32);
        writeIcon(dir + QStringLiteral("/16x16/actions/edit-copy.png"), QColor(0xff, 0, 0), 16);
        writeIcon(dir + QStringLiteral("/22x22/devices/drive-harddisk.png"), QColor(0x30, 0x30, 0x30), 22);
    }
    for (const char *name : {"TestDesktop", "OtherDesktop"}) {
        const QString dir = data + QStringLiteral("/icons/") + QLatin1String(name);
        writeFile(dir + QStringLiteral("/index.theme"),
                  "[Icon Theme]\nName=Test\nDirectories=16x16/actions,16x16/places\n\n"
                  "[16x16/actions]\nContext=Actions\nSize=16\nType=Fixed\n\n"
                  "[16x16/places]\nContext=Places\nSize=16\nType=Fixed\n");
        writeIcon(dir + QStringLiteral("/16x16/actions/edit-copy.png"), QColor(0, 0x80, 0), 16);
        writeIcon(dir + QStringLiteral("/16x16/places/folder.png"), QColor(0x80, 0x80, 0x80), 16);
    }
#ifdef PANERO_TEST_FONTS_DIR
    // the bundled Inter, when the build ships it (dev/scripts/fetch-inter-font.sh)
    for (const QString &face : QDir(QStringLiteral(PANERO_TEST_FONTS_DIR)).entryList({QStringLiteral("*.ttf")}, QDir::Files)) {
        QDir().mkpath(data + QStringLiteral("/panero/fonts"));
        QFile::copy(QStringLiteral(PANERO_TEST_FONTS_DIR "/") + face, data + QStringLiteral("/panero/fonts/") + face);
    }
#endif
    qputenv("HOME", root.path().toUtf8());
    qputenv("XDG_DATA_HOME", data.toUtf8());
    qputenv("XDG_DATA_DIRS", (root.path() + QStringLiteral("/none")).toUtf8());
    qputenv("XDG_CACHE_HOME", (root.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (root.path() + QStringLiteral("/config")).toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // the style sheet (the built-in one is a resource of the application)
    const QString sheet = root.path() + QStringLiteral("/panero.qss");
    writeFile(sheet, "QToolTip { border: 1px solid palette(mid); }\n");
    qputenv("PANERO_DEV_STYLESHEET", sheet.toUtf8());
    QApplication app(argc, argv);
    QIcon::setThemeSearchPaths({data + QStringLiteral("/icons")});
    QIcon::setThemeName(QStringLiteral("TestDesktop")); // "the desktop's" theme, before Panero starts
    PaneroAppearanceTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "paneroappearancetest.moc"
