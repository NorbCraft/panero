/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroappearance.h"
#include "panerotheme.h"
#include "paneroiconthemes.h"
#include "panerostyle.h"

#include "../ToolKit/panerocolours.h"

#include "../krglobal.h"

#include <QApplication>
#include <QDebug>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QSaveFile>
#include <QIcon>
#include <QProcess>
#include <QResource>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QWidget>

#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#include <QLibrary>
#include <QSettings>
#include <functional>
#include <windows.h>
#endif

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>

/// the desktop's icon theme as Panero uses it (light/dark matched)
static QString s_desktopIconTheme;

#ifdef Q_OS_WIN
namespace
{
/// Windows' own choice, Settings › Personalization › Colors: 1 dark, 2 light, 0 not known.
int windowsScheme()
{
    const QSettings colours(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                            QSettings::NativeFormat);
    bool ok = false;
    const int light = colours.value(QStringLiteral("AppsUseLightTheme")).toInt(&ok);
    return !ok ? 0 : light ? 2 : 1;
}

/// Tells when that choice changes: Windows sends a message to every window.
class SchemeWatch : public QAbstractNativeEventFilter
{
public:
    explicit SchemeWatch(std::function<void()> changed)
        : m_changed(std::move(changed))
    {
    }
    bool nativeEventFilter(const QByteArray &type, void *message, long *) override
    {
        const auto *msg = static_cast<const MSG *>(message);
        if (type == "windows_generic_MSG" && msg->message == WM_SETTINGCHANGE && msg->lParam
            && QString::fromWCharArray(reinterpret_cast<const wchar_t *>(msg->lParam)) == QLatin1String("ImmersiveColorSet"))
            m_changed();
        return false;
    }

private:
    const std::function<void()> m_changed;
};

/// A dark title bar over a dark window (Windows 10 from 2004 on; older ones keep a light one).
void matchTitleBar(const QWidget *window, bool dark)
{
    using SetAttribute = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
    static const auto set = reinterpret_cast<SetAttribute>(QLibrary::resolve(QStringLiteral("dwmapi"), "DwmSetWindowAttribute"));
    constexpr DWORD useDarkMode = 20; // DWMWA_USE_IMMERSIVE_DARK_MODE
    const BOOL on = dark;
    if (set && window->internalWinId())
        set(reinterpret_cast<HWND>(window->internalWinId()), useDarkMode, &on, sizeof(on));
}
}
#endif

static const char PORTAL_SERVICE[] = "org.freedesktop.portal.Desktop";
static const char PORTAL_PATH[] = "/org/freedesktop/portal/desktop";
static const char PORTAL_SETTINGS[] = "org.freedesktop.portal.Settings";

PaneroAppearance *PaneroAppearance::instance()
{
    static auto *self = new PaneroAppearance();
    return self;
}

PaneroAppearance::PaneroAppearance()
{
    m_originalStyle = QApplication::style() ? QApplication::style()->objectName() : QString();
    m_originalIconTheme = QIcon::themeName();
    // icon themes Panero ships (Papirus D-024, Win11 D-020): only on Panero's own
    // search path, so they do not appear in the desktop's settings
    QStringList paths = QIcon::themeSearchPaths();
    for (const QString &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("panero/icons"),
                                                         QStandardPaths::LocateDirectory)) {
        if (!paths.contains(dir))
            paths << dir;
    }
#ifdef Q_OS_WIN
    // "hicolor" beside the program has the icons of Panero and its tools
    paths << QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"), QStandardPaths::LocateDirectory);
#endif
    QIcon::setThemeSearchPaths(paths);
#ifdef Q_OS_WIN
    // KIconThemes loads Breeze from data/icontheme.rcc; its dark variant beside it is ours to load
    const QString darkIcons = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icontheme-dark.rcc"));
    if (!darkIcons.isEmpty())
        QResource::registerResource(darkIcons, QStringLiteral("/icons/breeze-dark"));
#endif
    loadBundledFonts();
    readSystemScheme();
    QDBusConnection::sessionBus().connect(QLatin1String(PORTAL_SERVICE), QLatin1String(PORTAL_PATH),
                                          QLatin1String(PORTAL_SETTINGS), QStringLiteral("SettingChanged"), this,
                                          SLOT(portalSettingChanged(QString,QString,QDBusVariant)));
#ifdef Q_OS_WIN
    QCoreApplication::instance()->installNativeEventFilter(new SchemeWatch([this]() {
        const int before = m_systemScheme;
        readSystemScheme();
        if (m_systemScheme != before && PaneroTheme::mode() == PaneroTheme::Mode::FollowSystem)
            QTimer::singleShot(0, this, &PaneroAppearance::apply); // not inside Windows' message
    }));
    QCoreApplication::instance()->installEventFilter(this); // the title bars, in every look
#endif
    m_guardTimer = new QTimer(this);
    m_guardTimer->setSingleShot(true);
    m_guardTimer->setInterval(0);
    connect(m_guardTimer, &QTimer::timeout, this, &PaneroAppearance::guard);
}

static QString s_bundledFontFamily;

void PaneroAppearance::loadBundledFonts()
{
    // the Inter typeface (D-024): for Panero only, nothing is installed system-wide
    for (const QString &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("panero/fonts"),
                                                         QStandardPaths::LocateDirectory)) {
        const QDir fonts(dir);
        for (const QString &file : fonts.entryList({QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files, QDir::Name)) {
            const int id = QFontDatabase::addApplicationFont(fonts.filePath(file));
            if (id < 0) {
                qWarning() << "Panero appearance: cannot load the font" << fonts.filePath(file);
                continue;
            }
            if (QFontDatabase::applicationFontFamilies(id).contains(QLatin1String("Inter")))
                s_bundledFontFamily = QStringLiteral("Inter");
        }
        if (!s_bundledFontFamily.isEmpty())
            break;
    }
}

QString PaneroAppearance::bundledFontFamily()
{
    instance(); // loads the fonts
    return s_bundledFontFamily;
}

QString PaneroAppearance::defaultIconTheme()
{
#ifdef Q_OS_WIN
    return QStringLiteral("desktop");
#else
    instance(); // Panero's own icon folder on the search path
    return iconThemeExists(QStringLiteral("Papirus")) ? QStringLiteral("Papirus") : QStringLiteral("desktop");
#endif
}

bool PaneroAppearance::hasPaneroStyle(const QStyle *style)
{
    if (!style)
        return false;
    // (Panero's own Fusion: on a desktop that uses Qt's Fusion already, Panero's edges and
    // buttons were missing)
    if (style->property("paneroStyle").toBool())
        return true;
    // with an application style sheet, Qt's style sheet style wraps the real style,
    // which becomes its child
    if (style->inherits("QStyleSheetStyle")) {
        for (QObject *child : style->children()) {
            if (auto *base = qobject_cast<const QStyle *>(child))
                return hasPaneroStyle(base);
        }
    }
    return false;
}

static int unwrapScheme(QVariant v)
{
    // Read() returns variant<variant<uint32>>; SettingChanged delivers variant<uint32>
    while (v.canConvert<QDBusVariant>() && v.userType() == qMetaTypeId<QDBusVariant>())
        v = v.value<QDBusVariant>().variant();
    bool ok = false;
    const uint scheme = v.toUInt(&ok);
    return ok ? int(scheme) : 0;
}

void PaneroAppearance::readSystemScheme()
{
    m_systemScheme = 0;
#ifdef Q_OS_WIN
    m_systemScheme = windowsScheme();
#else
    // Raw call without introspection or service auto-start: on GNOME/Zorin the portal is
    // already running; elsewhere we must not block startup waiting for it.
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(PORTAL_SERVICE), QLatin1String(PORTAL_PATH),
                                                      QLatin1String(PORTAL_SETTINGS), QStringLiteral("Read"));
    msg << QStringLiteral("org.freedesktop.appearance") << QStringLiteral("color-scheme");
    msg.setAutoStartService(false);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 300);
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        m_systemScheme = unwrapScheme(reply.arguments().first());
        return;
    }
    // fallback for sessions without the portal: GNOME setting
    if (!QStandardPaths::findExecutable(QStringLiteral("gsettings")).isEmpty()) {
        QProcess p;
        p.start(QStringLiteral("gsettings"), {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"),
                                               QStringLiteral("color-scheme")});
        if (p.waitForFinished(500)) {
            const QString out = QString::fromUtf8(p.readAllStandardOutput());
            if (out.contains(QLatin1String("prefer-dark")))
                m_systemScheme = 1;
            else if (out.contains(QLatin1String("prefer-light")) || out.contains(QLatin1String("default")))
                m_systemScheme = 2;
        }
    }
#endif
}

void PaneroAppearance::portalSettingChanged(const QString &ns, const QString &key, const QDBusVariant &value)
{
    if (ns != QLatin1String("org.freedesktop.appearance") || key != QLatin1String("color-scheme"))
        return;
    m_systemScheme = unwrapScheme(QVariant::fromValue(value));
    if (PaneroTheme::mode() == PaneroTheme::Mode::FollowSystem)
        apply();
}

QPalette PaneroAppearance::paneroPalette(bool dark)
{
    QPalette p;
    // (C++11: no default arguments for lambda parameters)
    auto set3 = [&p](QPalette::ColorRole role, const QColor &c, const QColor &disabled) {
        p.setColor(QPalette::Active, role, c);
        p.setColor(QPalette::Inactive, role, c);
        p.setColor(QPalette::Disabled, role, disabled.isValid() ? disabled : c);
    };
    if (!dark) {
        set3(QPalette::Window, QColor(0xf5, 0xf6, 0xf8), QColor());
        set3(QPalette::WindowText, QColor(0x1f, 0x23, 0x28), QColor(0x84, 0x8b, 0x93));
        set3(QPalette::Base, QColor(0xff, 0xff, 0xff), QColor(0xf5, 0xf6, 0xf8));
        set3(QPalette::AlternateBase, QColor(0xf3, 0xf5, 0xf8), QColor());
        set3(QPalette::Text, QColor(0x1f, 0x23, 0x28), QColor(0x84, 0x8b, 0x93));
        set3(QPalette::Button, QColor(0xee, 0xf0, 0xf3), QColor());
        set3(QPalette::ButtonText, QColor(0x1f, 0x23, 0x28), QColor(0x84, 0x8b, 0x93));
        set3(QPalette::BrightText, QColor(0xff, 0xff, 0xff), QColor());
        set3(QPalette::Highlight, PaneroTheme::accentColor(false), QColor(0xc4, 0xc9, 0xd0));
        set3(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff), QColor());
        set3(QPalette::ToolTipBase, QColor(0xff, 0xff, 0xff), QColor());
        set3(QPalette::ToolTipText, QColor(0x1f, 0x23, 0x28), QColor());
        set3(QPalette::PlaceholderText, QColor(0x66, 0x6d, 0x76), QColor());
        set3(QPalette::Link, PaneroColours::readable(PaneroTheme::accentColor(false), QColor(0xf5, 0xf6, 0xf8)), QColor());
        set3(QPalette::LinkVisited, QColor(0x6d, 0x28, 0xd9), QColor());
        set3(QPalette::Light, QColor(0xff, 0xff, 0xff), QColor());
        set3(QPalette::Midlight, QColor(0xe6, 0xe8, 0xec), QColor());
        set3(QPalette::Mid, QColor(0xc9, 0xcd, 0xd3), QColor());
        set3(QPalette::Dark, QColor(0xa3, 0xa9, 0xb1), QColor());
        set3(QPalette::Shadow, QColor(0x6b, 0x72, 0x7b), QColor());
    } else {
        set3(QPalette::Window, QColor(0x23, 0x26, 0x2b), QColor());
        set3(QPalette::WindowText, QColor(0xe4, 0xe7, 0xeb), QColor(0x7d, 0x85, 0x90));
        set3(QPalette::Base, QColor(0x1d, 0x20, 0x25), QColor(0x23, 0x26, 0x2b));
        set3(QPalette::AlternateBase, QColor(0x24, 0x28, 0x2e), QColor());
        set3(QPalette::Text, QColor(0xe4, 0xe7, 0xeb), QColor(0x7d, 0x85, 0x90));
        set3(QPalette::Button, QColor(0x2c, 0x30, 0x36), QColor());
        set3(QPalette::ButtonText, QColor(0xe4, 0xe7, 0xeb), QColor(0x7d, 0x85, 0x90));
        set3(QPalette::BrightText, QColor(0xff, 0xff, 0xff), QColor());
        set3(QPalette::Highlight, PaneroTheme::accentColor(true), QColor(0x3a, 0x3f, 0x47));
        set3(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff), QColor());
        set3(QPalette::ToolTipBase, QColor(0x2c, 0x30, 0x36), QColor());
        set3(QPalette::ToolTipText, QColor(0xe4, 0xe7, 0xeb), QColor());
        set3(QPalette::PlaceholderText, QColor(0x9a, 0xa1, 0xab), QColor());
        set3(QPalette::Link, PaneroColours::readable(PaneroTheme::accentColor(true), QColor(0x23, 0x26, 0x2b)), QColor());
        set3(QPalette::LinkVisited, QColor(0xb3, 0x92, 0xf0), QColor());
        set3(QPalette::Light, QColor(0x3a, 0x3f, 0x47), QColor());
        set3(QPalette::Midlight, QColor(0x38, 0x3d, 0x45), QColor());
        // the edges of windows, pop-ups, fields and buttons: they were almost the window's
        // own colour, and no shadow is seen on a dark ground (review 10-16)
        set3(QPalette::Mid, QColor(0x55, 0x5c, 0x66), QColor());
        set3(QPalette::Dark, QColor(0x15, 0x17, 0x1a), QColor());
        set3(QPalette::Shadow, QColor(0x0b, 0x0c, 0x0e), QColor());
    }
    return p;
}

QIcon PaneroAppearance::symbolicIcon(const QString &name, const QColor &color)
{
    QStringList themes = {QIcon::themeName()};
    // Panero's layers (file icons, Panero Line) have no symbolic icons: the desktop's theme;
    // Zorin's Blue/Grey/... variants inherit the symbolic icons from "Zorin"
    for (const QString &t : {s_desktopIconTheme, QStringLiteral("Zorin"), QStringLiteral("Adwaita"), QIcon::fallbackThemeName()}) {
        if (t.isEmpty())
            continue;
        if (!themes.contains(t))
            themes << t;
    }
    QString source;
    for (const QString &theme : qAsConst(themes)) {
        for (const QString &root : QIcon::themeSearchPaths()) {
            for (const QString &kind : {QStringLiteral("scalable"), QStringLiteral("symbolic")}) {
                const QDir dir(root + QLatin1Char('/') + theme + QLatin1Char('/') + kind);
                for (const QString &context : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    const QString file = dir.filePath(context + QLatin1Char('/') + name + QStringLiteral(".svg"));
                    if (QFile::exists(file)) {
                        source = file;
                        break;
                    }
                }
                if (!source.isEmpty())
                    break;
            }
            if (!source.isEmpty())
                break;
        }
        if (!source.isEmpty())
            break;
    }
    QFile in(source);
    if (source.isEmpty() || !in.open(QIODevice::ReadOnly))
        return QIcon();
    QString svg = QString::fromUtf8(in.readAll());
    svg.replace(QRegularExpression(QStringLiteral("#[0-9a-fA-F]{6}\\b|#[0-9a-fA-F]{3}\\b")), color.name());
    // cached as a file: the Qt SVG icon engine renders it at every size
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/icons");
    QDir().mkpath(cacheDir);
    const QString cached = cacheDir + QLatin1Char('/') + name + QLatin1Char('-') + color.name().mid(1) + QStringLiteral(".svg");
    QFile out(cached);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return QIcon();
    out.write(svg.toUtf8());
    out.close();
    return QIcon(cached);
}

bool PaneroAppearance::iconThemeExists(const QString &name)
{
    if (name.isEmpty())
        return false;
    instance(); // Panero's own icon folder on the search path
    for (const QString &path : QIcon::themeSearchPaths()) {
        if (QFileInfo::exists(path + QLatin1Char('/') + name + QStringLiteral("/index.theme")))
            return true;
    }
    return false;
}

/// @p theme, or its light/dark counterpart when it does not match the look
/// (e.g. ZorinBlue-Light <-> ZorinBlue-Dark; Breeze when there is none)
static QString matchLightDark(const QString &theme, bool dark)
{
    const bool themeIsDark = theme.contains(QLatin1String("dark"), Qt::CaseInsensitive);
    if (dark == themeIsDark)
        return theme;
    QString counterpart = theme;
    if (dark) {
        counterpart.replace(QLatin1String("Light"), QLatin1String("Dark"));
        counterpart.replace(QLatin1String("light"), QLatin1String("dark"));
        if (counterpart == theme)
            counterpart = theme + QStringLiteral("-dark");
    } else {
        counterpart.replace(QLatin1String("Dark"), QLatin1String("Light"));
        counterpart.replace(QLatin1String("-dark"), QString());
        counterpart.replace(QLatin1String("dark"), QLatin1String("light"));
    }
    if (PaneroAppearance::iconThemeExists(counterpart))
        return counterpart;
    if (PaneroAppearance::iconThemeExists(dark ? QStringLiteral("breeze-dark") : QStringLiteral("breeze")))
        return dark ? QStringLiteral("breeze-dark") : QStringLiteral("breeze");
    return theme;
}

void PaneroAppearance::applyIconTheme(bool dark)
{
    // the desktop's icon theme, light/dark matched: everything that is not a file icon
    const QString desktop = matchLightDark(m_originalIconTheme, dark);
    s_desktopIconTheme = desktop;
    QString theme = desktop;
    // Panero Appearance / Icon Theme: the icons of files, folders and drives (D-024):
    // Papirus by default, "desktop", or a theme Panero ships (Win11)
    const KConfigGroup look(krConfig ? KConfigGroup(krConfig, PaneroTheme::GROUP)
                                     : KConfigGroup(KSharedConfig::openConfig(), PaneroTheme::GROUP));
    QString chosen = look.readEntry("Icon Theme", QString());
    if (chosen.isEmpty())
        chosen = defaultIconTheme();
    if (chosen != QLatin1String("desktop") && iconThemeExists(chosen)) {
        theme = chosen;
        if (dark) {
            for (const QString &variant : {chosen + QStringLiteral("-Dark"), chosen + QStringLiteral("-dark")}) {
                if (iconThemeExists(variant)) {
                    theme = variant;
                    break;
                }
            }
        }
        if (PaneroIconThemes::isFileIconTheme(theme)) // Papirus: files only, the rest from the desktop
            theme = PaneroIconThemes::fileIconLayer(theme, desktop);
        else
            theme = matchLightDark(theme, dark);
    }
    // Panero layers: "Panero Line" icons and recoloured folders (D-014)
    const bool line = look.readEntry("Icon Set", QStringLiteral("line")) == QLatin1String("line");
    const QColor folderColor = PaneroTheme::readColor(look.readEntry("Folder Color", QString()));
    theme = PaneroIconThemes::compose(theme, line, dark, folderColor);
    if (!theme.isEmpty() && theme != QIcon::themeName())
        QIcon::setThemeName(theme);
    // KIconThemes makes light Breeze Qt's global fallback theme; icons missing from the
    // desktop theme (most KDE action icons on Zorin) would then be dark glyphs on a dark
    // window. Use the Breeze variant that matches Panero's look.
    const QString breeze = dark ? QStringLiteral("breeze-dark") : QStringLiteral("breeze");
    if (iconThemeExists(breeze))
        QIcon::setFallbackThemeName(breeze);
    qDebug() << "Panero appearance: dark =" << dark << "icon theme =" << QIcon::themeName()
             << "style =" << (QApplication::style() ? QApplication::style()->objectName() : QString())
             << "font =" << QApplication::font().family() << QApplication::font().pointSizeF();
}

void PaneroAppearance::applyFont(bool paneroStyle)
{
    const KConfigGroup look(krConfig ? KConfigGroup(krConfig, PaneroTheme::GROUP)
                                     : KConfigGroup(KSharedConfig::openConfig(), PaneroTheme::GROUP));
    const bool useBundled = paneroStyle && !s_bundledFontFamily.isEmpty()
        && look.readEntry("Font", QString()) != QLatin1String("desktop");
    // the desktop's font (the platform theme's), also for its size
    const QFont desktop = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    if (useBundled) {
        QFont font(s_bundledFontFamily);
        if (desktop.pointSizeF() > 0)
            font.setPointSizeF(desktop.pointSizeF());
        else if (desktop.pixelSize() > 0)
            font.setPixelSize(desktop.pixelSize());
        if (QApplication::font() != font)
            QApplication::setFont(font);
        m_fontApplied = true;
    } else if (m_fontApplied) {
        QApplication::setFont(desktop);
        m_fontApplied = false;
    }
}

void PaneroAppearance::applyColourScheme(bool paneroStyle)
{
    // KDE's parts (the editor's Find bar, its messages) take their green and red from a colour
    // scheme file, not from the palette: without KDE that is the light one in the dark look too
    // (review 10-12)
    const char *const property = "KDE_COLOR_SCHEME_PATH";
    if (!paneroStyle) {
        qApp->setProperty(property, QVariant());
        return;
    }
    const QPalette p = QApplication::palette();
    const bool dark = p.color(QPalette::Window).lightness() < 128;
    QByteArray text = "[General]\nColorScheme=Panero\nName=Panero\n";
    const auto colour = [&text](const char *key, const QColor &c) {
        text += QByteArray(key) + '=' + QByteArray::number(c.red()) + ',' + QByteArray::number(c.green()) + ',' + QByteArray::number(c.blue()) + '\n';
    };
    const struct {
        const char *set;
        QPalette::ColorRole ground, other, ink;
    } sets[] = {{"View", QPalette::Base, QPalette::AlternateBase, QPalette::Text},
                {"Window", QPalette::Window, QPalette::AlternateBase, QPalette::WindowText},
                {"Button", QPalette::Button, QPalette::Midlight, QPalette::ButtonText},
                {"Selection", QPalette::Highlight, QPalette::Highlight, QPalette::HighlightedText},
                {"Tooltip", QPalette::ToolTipBase, QPalette::AlternateBase, QPalette::ToolTipText},
                {"Complementary", QPalette::Window, QPalette::AlternateBase, QPalette::WindowText},
                {"Header", QPalette::Window, QPalette::AlternateBase, QPalette::WindowText}};
    for (const auto &s : sets) {
        const QColor ground = p.color(s.ground);
        text += "\n[Colors:" + QByteArray(s.set) + "]\n";
        colour("BackgroundNormal", ground);
        colour("BackgroundAlternate", p.color(s.other));
        colour("ForegroundNormal", p.color(s.ink));
        colour("ForegroundInactive", PaneroColours::readable(PaneroColours::quiet(p), ground));
        colour("ForegroundActive", PaneroColours::readable(p.color(QPalette::Link), ground));
        colour("ForegroundLink", PaneroColours::readable(p.color(QPalette::Link), ground));
        colour("ForegroundVisited", PaneroColours::readable(p.color(QPalette::LinkVisited), ground));
        colour("ForegroundNegative", PaneroColours::readable(QColor(0xda, 0x44, 0x53), ground));
        colour("ForegroundNeutral", PaneroColours::readable(QColor(0xf6, 0x74, 0x00), ground));
        colour("ForegroundPositive", PaneroColours::readable(QColor(0x27, 0xae, 0x60), ground));
        colour("DecorationFocus", p.color(QPalette::Highlight));
        colour("DecorationHover", p.color(QPalette::Highlight));
    }
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/panero");
    // (a name for each set of colours: KDE reads the file once and keeps it)
    const QString path = QStringLiteral("%1/%2-%3.colors").arg(folder, dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                                               p.color(QPalette::Highlight).name().mid(1));
    QFile file(path);
    const bool same = file.open(QIODevice::ReadOnly) && file.readAll() == text;
    file.close();
    if (!same) {
        QDir().mkpath(folder);
        QSaveFile fresh(path);
        if (!fresh.open(QIODevice::WriteOnly) || fresh.write(text) != text.size() || !fresh.commit())
            return;
    }
    qApp->setProperty(property, path);
}

void PaneroAppearance::applyStyleSheet(bool paneroStyle)
{
    auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
    if (!app)
        return;
    QString sheet;
    // development: try a style sheet on the real UI (dev/scripts/make-mockups.sh)
    const QString devStyle = qEnvironmentVariable("PANERO_DEV_STYLESHEET");
    QFile file(!devStyle.isEmpty() ? devStyle : QStringLiteral(":/panero-modern.qss"));
    if ((paneroStyle || !devStyle.isEmpty()) && file.open(QIODevice::ReadOnly)) {
        sheet = QString::fromUtf8(file.readAll());
        // (a style sheet has no name for this colour of the palette)
        sheet.replace(QLatin1String("@quiet"), PaneroColours::quiet(QApplication::palette()).name());
        if (!PaneroTheme::usePaneroColors()) // classic Krusader colours for the status rows
            sheet.remove(QRegularExpression(QStringLiteral("/\\* @panero-colors.*?@end \\*/"),
                                            QRegularExpression::DotMatchesEverythingOption));
    }
    // set again even if unchanged: palette() references follow the new palette. (Never emptied
    // first: a widget with a style of its own, the file lists, did not get the sheet back.)
    app->setStyleSheet(sheet);
}

void PaneroAppearance::apply()
{
    const KConfigGroup group(krConfig ? KConfigGroup(krConfig, PaneroTheme::GROUP)
                                      : KConfigGroup(KSharedConfig::openConfig(), PaneroTheme::GROUP));
    const bool paneroStyle = group.readEntry("Panero Style", true);

    bool dark;
    switch (PaneroTheme::mode()) {
    case PaneroTheme::Mode::Light:
        dark = false;
        break;
    case PaneroTheme::Mode::Dark:
        dark = true;
        break;
    default:
        if (m_systemScheme == 1)
            dark = true;
        else if (m_systemScheme == 2)
            dark = false;
        else // no desktop preference known: keep what the platform palette says
            dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    }

    m_inGuard = true; // (our own changes below are not a platform theme's)
    if (paneroStyle) {
        if (!hasPaneroStyle(QApplication::style()))
            QApplication::setStyle(new PaneroStyle);
        QApplication::setPalette(paneroPalette(dark));
        applyColourScheme(true);
        m_applied = true;
    } else if (m_applied) {
        applyColourScheme(false);
        // back to the system style/palette
        if (!m_originalStyle.isEmpty())
            QApplication::setStyle(QStyleFactory::create(m_originalStyle));
        QApplication::setPalette(QApplication::style()->standardPalette());
        m_applied = false;
    }
    applyFont(paneroStyle);
    applyStyleSheet(paneroStyle);
    m_dark = paneroStyle ? dark : QApplication::palette().color(QPalette::Window).lightness() < 128;
    applyIconTheme(m_dark);
#ifdef Q_OS_WIN
    for (const QWidget *window : QApplication::topLevelWidgets())
        matchTitleBar(window, m_dark);
#endif
    m_inGuard = false;
    rememberApplied(paneroStyle);
    PaneroTheme::invalidate();
    emit appearanceChanged();
}

void PaneroAppearance::rememberApplied(bool paneroStyle)
{
    m_appliedPalette = QApplication::palette();
    m_appliedFont = QApplication::font();
    m_appliedIconTheme = QIcon::themeName();
    m_appliedFallbackTheme = QIcon::fallbackThemeName();
    auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
    m_appliedSheet = app ? app->styleSheet() : QString();
    if (!paneroStyle || !app) {
        m_guarding = false;
        return;
    }
    if (!m_guarding) {
        m_guarding = true;
        static bool filterInstalled = false;
        if (!filterInstalled) {
            app->installEventFilter(this);
            filterInstalled = true;
        }
        // a platform theme may apply its settings once the event loop runs (qt5ct
        // does, with a queued call made when the application was created): check
        // right after that, and once more a moment later
        QMetaObject::invokeMethod(this, "guard", Qt::QueuedConnection);
        QTimer::singleShot(1500, this, &PaneroAppearance::guard);
    }
}

bool PaneroAppearance::eventFilter(QObject *watched, QEvent *event)
{
#ifdef Q_OS_WIN
    if (event->type() == QEvent::Show && watched->isWidgetType() && static_cast<QWidget *>(watched)->isWindow())
        matchTitleBar(static_cast<QWidget *>(watched), m_dark);
#endif
    if (m_guarding && !m_inGuard) {
        switch (event->type()) {
        case QEvent::ApplicationPaletteChange:
        case QEvent::ApplicationFontChange:
        case QEvent::ApplicationActivate: // back from the platform theme's settings (qt5ct)
            if (watched == QCoreApplication::instance() && !m_guardTimer->isActive())
                m_guardTimer->start();
            break;
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            if (watched->isWidgetType() && static_cast<QWidget *>(watched)->isWindow() && !m_guardTimer->isActive())
                m_guardTimer->start();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void PaneroAppearance::guard()
{
    auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
    if (!m_guarding || m_inGuard || !app)
        return;
    QStringList changed;
    const bool style = !hasPaneroStyle(QApplication::style());
    if (style)
        changed << QStringLiteral("style");
    const bool palette = QApplication::palette() != m_appliedPalette;
    if (palette)
        changed << QStringLiteral("palette");
    const bool font = m_fontApplied && QApplication::font() != m_appliedFont;
    if (font)
        changed << QStringLiteral("font");
    const QString iconTheme = QIcon::themeName();
    const bool icons = iconTheme != m_appliedIconTheme || QIcon::fallbackThemeName() != m_appliedFallbackTheme;
    if (icons)
        changed << QStringLiteral("icon theme ") + iconTheme;
    const bool sheet = app->styleSheet() != m_appliedSheet;
    if (sheet)
        changed << QStringLiteral("style sheet");
    if (changed.isEmpty())
        return;
    // a platform theme that keeps changing it back: leave it alone for a while
    if (!m_guardWindow.isValid() || m_guardWindow.elapsed() > 10000) {
        m_guardWindow.start();
        m_guardRounds = 0;
    }
    if (++m_guardRounds > 5) {
        if (m_guardRounds == 6)
            qWarning() << "Panero appearance: the platform theme keeps changing the look, not applied again for now";
        return;
    }
    qDebug() << "Panero appearance: applied again after a platform theme change:" << changed.join(QStringLiteral(", "));
    ++m_reapplied;
    m_inGuard = true;
    if (style)
        QApplication::setStyle(new PaneroStyle);
    if (palette || style)
        QApplication::setPalette(m_appliedPalette);
    if (font)
        QApplication::setFont(m_appliedFont);
    if (sheet || style)
        app->setStyleSheet(m_appliedSheet);
    if (icons) {
        // a new desktop icon theme (not one of Panero's layers) becomes the base
        // of Panero's icons, as at start
        if (!iconTheme.isEmpty() && !iconTheme.startsWith(QLatin1String("panero-")) && iconTheme != m_originalIconTheme
            && iconTheme != m_appliedIconTheme) {
            m_originalIconTheme = iconTheme;
            applyIconTheme(m_dark);
            m_appliedIconTheme = QIcon::themeName();
            m_appliedFallbackTheme = QIcon::fallbackThemeName();
        } else {
            QIcon::setThemeName(m_appliedIconTheme);
            if (!m_appliedFallbackTheme.isEmpty())
                QIcon::setFallbackThemeName(m_appliedFallbackTheme);
        }
    }
    m_inGuard = false;
    // what Qt reports now (it may resolve the palette/font slightly differently)
    m_appliedPalette = QApplication::palette();
    m_appliedFont = m_fontApplied ? QApplication::font() : m_appliedFont;
    m_appliedSheet = app->styleSheet();
    qDebug() << "Panero appearance: now icon theme =" << QIcon::themeName() << "font =" << QApplication::font().family()
             << "window colour =" << QApplication::palette().color(QPalette::Window).name()
             << "fusion =" << hasPaneroStyle(QApplication::style());
    PaneroTheme::invalidate();
    if (icons || palette || style)
        emit appearanceChanged();
}
