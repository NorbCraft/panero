/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <csignal>
#ifndef Q_OS_WIN
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

// QtCore
#include <QFile>
#include <QAbstractEventDispatcher>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QLibrary>
#include <QPointer>
#include <QSocketNotifier>
#include <QStandardPaths>
// QtGui
#include <QPixmap>
// QtDBus
#include <QDBusMessage>
#include <QDBusConnectionInterface>
// QtWidgets
#include <QApplication>
#include <QSplashScreen>
#include <QElapsedTimer>
#include <QTimer>
#include <memory>

#include <KCoreAddons/KAboutData>
#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KCrash/KCrash>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KActionMenu>
#include <KWindowSystem/KStartupInfo>

#include "../Archive/krarchandler.h"

#include "defaults.h"
#include "krservices.h"
#include "krslots.h"
#include "krusader.h"
#include "JobMan/paneroopjournal.h"
#include "JobMan/panerointerrupted.h"
#include "JobMan/paneroaskuser.h"
#include "QuickView/paneroquickviewpane.h"
#include "ToolKit/panerotoolchrome.h"
#include "JobMan/paneroundo.h"
#include "paneromainnotice.h"
#include "panerowording.h"
#include "ToolKit/panerotoolicons.h"
#include "Dialogs/paneropopup.h"
#include "Dialogs/panerowindowstyle.h"
#include "Tools/panerotools.h"
#include "paneroprogramtoolhost.h"
#ifndef Q_OS_WIN
#include "Portal/paneroportalchooser.h"
#endif
#include "Panel/panerotheme.h"
#include "JobMan/paneroactivitywindow.h"
#include "icon.h"
#include "krglobal.h"
#include "krusaderversion.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "paneroimport.h"
#include "paneroimageviewerservice.h"
#ifndef Q_OS_WIN
#include "panerodefaultfilemanager.h"
#include "paneroprogramplaces.h"
#include "panerodefaultprograms.h"
#include "paneroappimage.h"
#endif
#include "panerotoolbar.h"
#ifndef Q_OS_WIN // cloud drives are Linux-only (rclone, FUSE)
#include "Cloud/panerocloud.h"
#include "Cloud/panerocloudservice.h"
#include "Cloud/panerooffline.h"
#endif
#include "Panel/paneroappearance.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "Panel/krpanel.h"
#include "Panel/PanelView/krview.h"
#include "Panel/PanelView/krviewitem.h"
#include "paneroviewercontroller.h"
#include "JobMan/jobman.h"
#include "GUI/panerodialogplacement.h"
#include "GUI/paneroresizeband.h"
#include "Dialogs/panerofirststart.h"
#include "Help/panerohelp.h"

static const char *description = I18N_NOOP("Panero\nTwin-panel file manager, an independent fork of Krusader");
static const char imageViewerObject[] = "/ImageViewer";
static const char toolsObject[] = "/Tools";

/// How long a new Panero waits for the running one to answer before it opens the
/// files itself (2026-12-22: a window waiting for a phone kept Photos away for 50 s).
static const int handOverWait = 3000;

/**
 * Panero: a call to the running Panero that waits at most handOverWait for a sign of
 * life. QDBusInterface first asks the object for its interface and then waits D-Bus's
 * 25 s for every answer, so a Panero whose window was busy (a phone, a network folder)
 * kept the new process waiting for up to a minute. The running Panero is asked first
 * with @p probe, a call that answers at once; only when it answers comes @p method,
 * which may take as long as it needs (it may open a window). An older Panero without
 * @p probe answers "unknown method": then @p method gets handOverWait too.
 * An error reply (also "no reply") means: open it in this process.
 */
static QDBusMessage callRunning(QDBusConnection &dbus, const QString &object, const QString &interface, const QString &probe,
                                const QString &method, const QVariantList &arguments)
{
    const QString service = QStringLiteral(PANERO_APP_ID);
    const QDBusMessage alive = dbus.call(QDBusMessage::createMethodCall(service, object, interface, probe), QDBus::Block, handOverWait);
    int timeout = -1; // D-Bus's own: the running Panero answers
    if (alive.type() != QDBusMessage::ReplyMessage) {
        const QString error = alive.errorName();
        if (error != QLatin1String("org.freedesktop.DBus.Error.UnknownMethod")
            && error != QLatin1String("org.freedesktop.DBus.Error.UnknownInterface")) {
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                fprintf(stderr, "ui: hand-over %s no answer (%s)\n", qPrintable(method), qPrintable(error));
            return alive;
        }
        timeout = handOverWait;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(service, object, interface, method);
    call.setArguments(arguments);
    return dbus.call(call, QDBus::Block, timeout);
}

/// The boolean answer of a callRunning() reply; false for an error.
static bool repliedTrue(const QDBusMessage &reply, bool *valid = nullptr)
{
    const bool ok = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty();
    if (valid)
        *valid = ok;
    return ok && reply.arguments().constFirst().toBool();
}

static void registerFileManagerObjects(QDBusConnection &dbus, const QString &name, Krusader *manager)
{
    const QString instance = QStringLiteral("/Instances/") + name;
    const auto registerObject = [&dbus](const QString &path, QObject *object) {
        if (!dbus.registerObject(path, object, QDBusConnection::ExportScriptableSlots))
            qWarning() << "Could not register Panero D-Bus object" << path << dbus.lastError();
    };
    registerObject(instance, manager);
    registerObject(instance + QStringLiteral("/left_manager"), LEFT_MNG);
    registerObject(instance + QStringLiteral("/right_manager"), RIGHT_MNG);
}

static void handleCrash(const int signal)
{
    fprintf(stderr, "Panero crashed with signal %d\n", signal);

    Krusader::emergencySaveSettings();
}

/// Saves the settings and quits, on the main thread (SIGTERM, SIGHUP, SIGINT).
static void quitOnExitSignal(const int signal)
{
    fprintf(stderr, "Panero received signal: %d\n", signal);
    Krusader::emergencySaveSettings();
    QApplication::exit(- 15);
}

#ifndef Q_OS_WIN
// Panero: a signal handler may only do what is safe at any moment: it writes the
// signal's number into a socket, and the main thread saves and quits when it reads
// it. Saving inside the handler itself broke the memory of a program that was busy
// (a video playing in Quick View, 0.8.0~dev.2) and turned a quit into a crash.
static int exitSignalSocket[2] = {-1, -1};

static void handleExitSignal(const int signal)
{
    const char number = char(signal);
    const ssize_t written = ::write(exitSignalSocket[0], &number, 1);
    Q_UNUSED(written)
}

// Panero ends: its rclone processes end first, in good order
static void leaveCloud()
{
    PaneroOffline::instance()->shutdown();
    auto *cloud = PaneroCloud::instance();
    cloud->blockSignals(true); // the panels keep their folders for the next start
    cloud->unmountAll();
    cloud->blockSignals(false);
    cloud->setPlacesEnabled(false);
}

static void catchExitSignals(QObject *context)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, exitSignalSocket) != 0) {
        qWarning() << "Panero: no socket for quit signals; they end Panero without saving";
        return;
    }
    auto *notifier = new QSocketNotifier(exitSignalSocket[1], QSocketNotifier::Read, context);
    QObject::connect(notifier, &QSocketNotifier::activated, context, [notifier]() {
        char number = 0;
        if (::read(exitSignalSocket[1], &number, 1) != 1)
            return;
        notifier->setEnabled(false); // once: a second signal finds Panero already quitting
        quitOnExitSignal(number);
    });
    std::signal(SIGTERM, handleExitSignal);
    std::signal(SIGHUP, handleExitSignal);
    std::signal(SIGINT, handleExitSignal);
}
#else
static void handleExitSignal(const int signal)
{
    if (QAbstractEventDispatcher *instance = QAbstractEventDispatcher::instance())
        instance->wakeUp();
    quitOnExitSignal(signal);
}
#endif

void openTabsRemote(QStringList tabs, bool left, const QString& appName)
{
    // make sure left or right are not relative paths
    for (int i = 0; i != tabs.count(); i++) {
        tabs[ i ] = tabs[ i ].trimmed();
        if (!tabs[ i ].startsWith('/') && tabs[ i ].indexOf(":/") < 0)
            tabs[ i ] = QDir::currentPath() + '/' + tabs[ i ];
    }

    // Panero: no QDBusInterface (it asks for the interface first, 25 s for a busy window)
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral(PANERO_APP_ID), "/Instances/" + appName + (left ? "/left_manager" : "/right_manager"),
                                                       QStringLiteral(PANERO_APP_ID ".PanelManager"), QStringLiteral("newTabs"));
    call << tabs;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 3000);
    if (reply.type() == QDBusMessage::ErrorMessage)
        fprintf(stderr, "DBus Error: %s, %s\n", qPrintable(reply.errorName()), qPrintable(reply.errorMessage()));
}

#ifdef Q_OS_LINUX
/// GNOME's pointer theme and size (org.gnome.desktop.interface), read with GIO
/// loaded at run time, so Panero does not depend on it; nothing when missing.
static void readGnomePointer(QByteArray *theme, int *size)
{
    QLibrary gio(QStringLiteral("gio-2.0"), 0);
    if (!gio.load())
        return;
    using SourceDefault = void *(*)();
    using Lookup = void *(*)(void *, const char *, int);
    using HasKey = int (*)(void *, const char *);
    using SchemaUnref = void (*)(void *);
    using SettingsNew = void *(*)(const char *);
    using GetString = char *(*)(void *, const char *);
    using GetInt = int (*)(void *, const char *);
    using Unref = void (*)(void *);
    using Free = void (*)(void *);
    const auto sourceDefault = reinterpret_cast<SourceDefault>(gio.resolve("g_settings_schema_source_get_default"));
    const auto lookup = reinterpret_cast<Lookup>(gio.resolve("g_settings_schema_source_lookup"));
    const auto hasKey = reinterpret_cast<HasKey>(gio.resolve("g_settings_schema_has_key"));
    const auto schemaUnref = reinterpret_cast<SchemaUnref>(gio.resolve("g_settings_schema_unref"));
    const auto settingsNew = reinterpret_cast<SettingsNew>(gio.resolve("g_settings_new"));
    const auto getString = reinterpret_cast<GetString>(gio.resolve("g_settings_get_string"));
    const auto getInt = reinterpret_cast<GetInt>(gio.resolve("g_settings_get_int"));
    const auto unref = reinterpret_cast<Unref>(gio.resolve("g_object_unref"));
    const auto free = reinterpret_cast<Free>(gio.resolve("g_free"));
    if (!sourceDefault || !lookup || !hasKey || !schemaUnref || !settingsNew || !getString || !getInt || !unref || !free)
        return;
    void *source = sourceDefault();
    // GIO ends the program when a schema or key is missing: both are checked first.
    void *schema = source ? lookup(source, "org.gnome.desktop.interface", 1) : nullptr;
    if (!schema)
        return;
    const bool keys = hasKey(schema, "cursor-theme") && hasKey(schema, "cursor-size");
    schemaUnref(schema);
    if (!keys)
        return;
    void *settings = settingsNew("org.gnome.desktop.interface");
    if (!settings)
        return;
    char *name = getString(settings, "cursor-theme");
    *theme = QByteArray(name);
    free(name);
    *size = getInt(settings, "cursor-size");
    unref(settings);
}

/// readGnomePointer() in a short-lived child process. GSettings starts a thread of
/// its own (dconf's) that reads the environment while it connects to the session
/// bus; the environment variables set after it (XCURSOR_*, LANGUAGE) could free the
/// list it was reading: Panero PDF ended at its start in the Wayland test (a crash
/// in getenv, 2026-12-22). The child takes that thread with it; this process stays
/// one thread until Qt starts. At most 1 s; nothing when the child does not answer.
static void gnomePointer(QByteArray *theme, int *size)
{
    int ends[2];
    if (::pipe(ends) != 0)
        return;
    const pid_t child = ::fork();
    if (child < 0) {
        ::close(ends[0]);
        ::close(ends[1]);
        return;
    }
    if (child == 0) {
        ::close(ends[0]);
        QByteArray name;
        int pointerSize = 0;
        readGnomePointer(&name, &pointerSize);
        const QByteArray answer = name + '\n' + QByteArray::number(pointerSize) + '\n';
        const ssize_t written = ::write(ends[1], answer.constData(), size_t(answer.size()));
        Q_UNUSED(written)
        ::_exit(0); // nothing of this process's own is ended or written
    }
    ::close(ends[1]);
    QByteArray answer;
    pollfd readable{ends[0], POLLIN, 0};
    char buffer[512];
    while (::poll(&readable, 1, 1000) > 0) {
        const ssize_t got = ::read(ends[0], buffer, sizeof buffer);
        if (got <= 0)
            break;
        answer.append(buffer, int(got));
    }
    ::close(ends[0]);
    if (::waitpid(child, nullptr, WNOHANG) == 0) { // still running: it does not answer
        ::kill(child, SIGKILL);
        ::waitpid(child, nullptr, 0);
    }
    const QList<QByteArray> lines = answer.split('\n');
    if (lines.size() < 2)
        return;
    *theme = lines.at(0);
    *size = lines.at(1).toInt();
}
#endif

/// Photos, Panero PDF and Panero Player become the default programs once, after the
/// window is up (PaneroDefaultPrograms::makeToolsDefaultOnce, owner 0.8.0~dev.1, D-064).
static void makeToolsDefaultLater(QObject *context)
{
#ifndef Q_OS_WIN
    QTimer::singleShot(2000, context, []() {
        PaneroDefaultPrograms::makeToolsDefaultOnce();
    });
#else
    Q_UNUSED(context)
#endif
}

int main(int argc, char *argv[])
{
    // Panero: PANERO_TEST_PROFILE=1 keeps settings and data apart from the
    // user's (QStandardPaths test mode: ~/.qttest on Linux, %LOCALAPPDATA%\qttest
    // on Windows). GUI tests on a real machine use it; it must come before any
    // configuration is read.
    if (qEnvironmentVariableIntValue("PANERO_TEST_PROFILE") == 1)
        QStandardPaths::setTestModeEnabled(true);
#ifndef Q_OS_WIN
    // Panero (2026-12-22, the phone freeze): KIO runs its file:/ jobs in threads of
    // this process by default. Stopping such a job (the folder tree moving on, Cancel
    // on a copy) deletes the thread on the GUI thread, which then waits until the
    // thread's current request ends: on a phone or a network folder, minutes of a
    // frozen window. As separate processes, a stopped job ends at once. Programs
    // Panero starts inherit it; for them it only means the same.
    if (!qEnvironmentVariableIsSet("KIO_ENABLE_WORKER_THREADS"))
        qputenv("KIO_ENABLE_WORKER_THREADS", "0");
#endif
#ifdef Q_OS_LINUX
    const auto desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'));
    const QString platform = qEnvironmentVariable("QT_QPA_PLATFORM");
    const bool waylandSession = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
    bool platformSetByPanero = false; // removed again once Qt has chosen: programs Panero starts choose their own
    // D-050, D-053 T1: on GNOME desktops (Zorin included) Panero is a Wayland window:
    // drops into Wayland applications (the Flatpak Thunderbird and Firefox) and the task
    // bar's raise-while-dragging work only from those. GNOME gives Wayland windows no
    // title bar, so Panero draws QGnomePlatform's, with GNOME's pointer and an easy edge
    // (PaneroResizeBand). Without Qt's Wayland plugin or that title bar (the AppImage)
    // Panero is an X11 window with the system's title bar, never Qt's plain one.
    // QT_QPA_PLATFORM still decides when set.
    if (waylandSession && desktops.contains(QStringLiteral("GNOME"), Qt::CaseInsensitive)
        && (platform.isEmpty() || platform.startsWith(QLatin1String("wayland")))) {
        bool gnomeTitleBar = false;
        bool waylandPlugin = false;
        const auto paths = QCoreApplication::libraryPaths();
        for (const QString &path : paths) {
            gnomeTitleBar = gnomeTitleBar || QFile::exists(path + QStringLiteral("/wayland-decoration-client/libqgnomeplatformdecoration.so"));
            waylandPlugin = waylandPlugin || QFile::exists(path + QStringLiteral("/platforms/libqwayland-generic.so"))
                || QFile::exists(path + QStringLiteral("/platforms/libqwayland-egl.so"));
        }
        // read by Qt for every window it creates, so it stays set
        if (gnomeTitleBar && qEnvironmentVariableIsEmpty("QT_WAYLAND_DECORATION"))
            qputenv("QT_WAYLAND_DECORATION", "gnome");
        if (platform.isEmpty()) {
            // X11 if the Wayland connection fails
            qputenv("QT_QPA_PLATFORM", gnomeTitleBar && waylandPlugin ? "wayland;xcb" : "xcb");
            platformSetByPanero = true;
        }
        // On Wayland Qt takes the pointer theme and size only from these: GNOME's own.
        if (gnomeTitleBar && waylandPlugin && (qEnvironmentVariableIsEmpty("XCURSOR_THEME") || qEnvironmentVariableIsEmpty("XCURSOR_SIZE"))) {
            QByteArray theme;
            int size = 0;
            gnomePointer(&theme, &size);
            if (!theme.isEmpty() && qEnvironmentVariableIsEmpty("XCURSOR_THEME"))
                qputenv("XCURSOR_THEME", theme);
            if (size > 0 && qEnvironmentVariableIsEmpty("XCURSOR_SIZE"))
                qputenv("XCURSOR_SIZE", QByteArray::number(size));
        }
    }
#endif
    // set global log message format
    qSetMessagePattern(KrServices::GLOBAL_MESSAGE_PATTERN);

    // enable high dpi support
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps, true);
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling, true);

    // prevent qt5-webengine crashing
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
#ifdef Q_OS_WIN
    // Panero: no "?" (What's This) button in the title bar of dialogs, as in
    // other Windows programs (the main window has normal buttons, D-019)
    QCoreApplication::setAttribute(Qt::AA_DisableWindowContextHelpButton, true);
#endif

    // create the application and set application domain so that calls to i18n get strings from right place.
    // Panero ships its own KIO workers (krarc, iso) in a private plugin directory so that
    // it can be installed next to Krusader. Prepend it (and an optional developer override)
    // to the plugin search path before any KIO protocol lookup happens.
#ifndef PANERO_PORTABLE_PLUGINS
    QCoreApplication::addLibraryPath(QStringLiteral(PANERO_PRIVATE_PLUGIN_DIR));
#endif
    if (!qEnvironmentVariableIsEmpty("PANERO_PLUGIN_DIR"))
        QCoreApplication::addLibraryPath(qEnvironmentVariable("PANERO_PLUGIN_DIR"));

    // Qt's xcb plugin takes DESKTOP_STARTUP_ID out of the environment when
    // the application starts; a viewer launch forwards it (H8).
    const QString launchToken = qEnvironmentVariable("XDG_ACTIVATION_TOKEN", qEnvironmentVariable("DESKTOP_STARTUP_ID"));

    // Panero (D-045 B06): the beta's interface is English. Panero's own texts are not
    // translated yet, so a translated desktop showed half the interface in English.
    // Settings › Appearance › "Use the system language" brings the incomplete translations
    // back. LANGUAGE is set only while Qt and KDE load their translations and restored
    // before any program is started, so editors and terminals keep the user's language.
    const bool hadLanguage = qEnvironmentVariableIsSet("LANGUAGE");
    const QByteArray userLanguage = qgetenv("LANGUAGE");
    const bool englishOnly = !KConfig(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                          + QStringLiteral("/panerorc"),
                                      KConfig::SimpleConfig)
                                  .group("Panero Appearance")
                                  .readEntry("Use System Language", false);
    if (englishOnly)
        qputenv("LANGUAGE", "en_US");
    QApplication app(argc, argv);
#ifdef Q_OS_LINUX
    if (platformSetByPanero)
        qunsetenv("QT_QPA_PLATFORM");
#endif
    KLocalizedString::setApplicationDomain("panero");
    if (englishOnly) {
        KLocalizedString::setLanguages({QStringLiteral("en_US")});
        if (hadLanguage)
            qputenv("LANGUAGE", userLanguage);
        else
            qunsetenv("LANGUAGE");
    }

    // init icon theme
    qDebug() << "System icon theme:" << QIcon::themeName();
    // [WORKAROUND] setThemeName sets user theme in QIconLoader and allows to avoid Qt issues with invalid icon caching later
    // IMPORTANT: this must be done before the first QIcon::fromTheme / QIcon::hasThemeIcon call
    QIcon::setThemeName(QIcon::themeName());
#ifndef Q_OS_WIN
    // Panero: programs that install their icon only in /usr/share/pixmaps (VS Code's
    // "vscode", the owner's note on 0.6.0~dev.4) - the freedesktop icon spec's last place
    QIcon::setFallbackSearchPaths(QIcon::fallbackSearchPaths() << QStringLiteral("/usr/share/pixmaps"));
#endif

    // ABOUT data information
    QString versionName = QStringLiteral(VERSION);
    // "0.4.0 Beta" during the public beta (a build setting: PANERO_RELEASE_LABEL)
    if (!QStringLiteral(PANERO_RELEASE_LABEL).isEmpty())
        versionName += QLatin1Char(' ') + QStringLiteral(PANERO_RELEASE_LABEL);

#ifdef GIT_REVISION
    versionName += QString(" (gitrev: %1)").arg(GIT_REVISION);
#endif

    KAboutData aboutData(QStringLiteral("panero"),
        (geteuid() ? i18n("Panero") : i18n("Panero - ROOT PRIVILEGES")), versionName,
        i18n(description), KAboutLicense::GPL_V2,
        i18n("© 2026 Panero contributors\n"
             "Based on Krusader %1: © 2000-2003 Shie Erlich, Rafi Yanai, © 2004-2022 Krusader Krew",
             QStringLiteral(KRUSADER_BASE_VERSION)),
        i18n("<p>Panero is an independent fork of Krusader. It is not affiliated with or endorsed "
             "by KDE or the Krusader maintainers.</p>"
             "<p>Source code: <a href=\"%1\">%1</a><br/>"
             "License and credits: see the Licenses tab and /usr/share/doc/panero/</p>"
             "<p>Please report Panero problems at <a href=\"%1/issues\">%1/issues</a>, "
             "not to the Krusader project.</p>",
             QStringLiteral(PANERO_HOMEPAGE)),
        QStringLiteral(PANERO_HOMEPAGE),
        QStringLiteral(PANERO_HOMEPAGE "/issues"));

    // GPL-2.0-or-later, as for upstream Krusader
    aboutData.setLicense(KAboutLicense::GPL_V2, KAboutLicense::OrLaterVersions);
    aboutData.setOrganizationDomain(QByteArray("norbcraft.github.io"));
    aboutData.setDesktopFileName(QStringLiteral(PANERO_APP_ID));
    aboutData.setProgramLogo(QIcon::fromTheme(QStringLiteral(PANERO_APP_ID)));

    aboutData.addAuthor(i18n("Norbert Szabo"), i18n("Panero maintainer"), QString(),
                        QStringLiteral("https://github.com/NorbCraft"));
    // Upstream Krusader authors (preserved attribution)

    aboutData.addAuthor(i18n("Davide Gianforte"), i18n("Developer"), QStringLiteral("davide@gengisdave.org"), nullptr);
    aboutData.addAuthor(i18n("Toni Asensi Esteve"), i18n("Developer"), QStringLiteral("toni.asensi@kdemail.net"), nullptr);
    aboutData.addAuthor(i18n("Nikita Melnichenko"), i18n("Developer"), QStringLiteral("nikita+kde@melnichenko.name"), nullptr);
    aboutData.addAuthor(i18n("Yuri Chornoivan"), i18n("Documentation"), QStringLiteral("yurchor@ukr.net"), nullptr);
    aboutData.addAuthor(i18n("Rafi Yanai"), i18n("Author (retired)"), QStringLiteral("yanai@users.sourceforge.net"));
    aboutData.addAuthor(i18n("Shie Erlich"), i18n("Author (retired)"), QStringLiteral("erlich@users.sourceforge.net"));
    aboutData.addAuthor(i18n("Csaba Karai"), i18n("Developer (retired)"), QStringLiteral("ckarai@users.sourceforge.net"), nullptr);
    aboutData.addAuthor(i18n("Heiner Eichmann"), i18n("Developer (retired)"), QStringLiteral("h.eichmann@gmx.de"), nullptr);
    aboutData.addAuthor(i18n("Jonas Bähr"), i18n("Developer (retired)"), QStringLiteral("jonas.baehr@web.de"), nullptr);
    aboutData.addAuthor(i18n("Václav Jůza"), i18n("Developer (retired)"), QStringLiteral("vaclavjuza@gmail.com"), nullptr);
    aboutData.addAuthor(i18n("Jan Lepper"), i18n("Developer (retired)"), QStringLiteral("jan_lepper@gmx.de"), nullptr);
    aboutData.addAuthor(i18n("Andrey Matveyakin"), i18n("Developer (retired)"), QStringLiteral("a.matveyakin@gmail.com"), nullptr);
    aboutData.addAuthor(i18n("Simon Persson"), i18n("Developer (retired)"), QStringLiteral("simon.persson@mykolab.com"), nullptr);
    aboutData.addAuthor(i18n("Alexander Bikadorov"), i18n("Developer (retired)"), QStringLiteral("alex.bikadorov@kdemail.net"), nullptr);
    aboutData.addAuthor(i18n("Martin Kostolný"), i18n("Developer (retired)"), QStringLiteral("clearmartin@gmail.com"), nullptr);
    aboutData.addAuthor(i18n("Dirk Eschler"), i18n("Webmaster (retired)"), QStringLiteral("deschler@users.sourceforge.net"), nullptr);
    aboutData.addAuthor(i18n("Frank Schoolmeesters"), i18n("Documentation and marketing coordinator (retired)"), QStringLiteral("frank_schoolmeesters@yahoo.com"), nullptr);
    aboutData.addAuthor(i18n("Richard Holt"), i18n("Documentation & Proofing (retired)"), QStringLiteral("richard.holt@gmail.com"), nullptr);
    aboutData.addAuthor(i18n("Matej Urbancic"), i18n("Marketing & Product Research (retired)"), QStringLiteral("matej.urban@gmail.com"), nullptr);
    aboutData.addCredit(i18n("kde.org"), i18n("Everyone involved in KDE"), nullptr, nullptr);
    aboutData.addCredit(i18n("l10n.kde.org"), i18n("KDE Translation Teams"), nullptr, nullptr);
    aboutData.addCredit(i18n("Jiří Paleček"), i18n("QA, bug-hunting, patches and general help"), QStringLiteral("jpalecek@web.de"), nullptr);
    aboutData.addCredit(i18n("Jiří Klement"), i18n("Important help in KDE 4 porting"), nullptr, nullptr);
    aboutData.addCredit(i18n("Andrew Neupokoev"), i18n("Killer Logo and Icons for Krusader (contest winner)"), QStringLiteral("doom-blue@yandex.ru"), nullptr);
    aboutData.addCredit(i18n("The UsefulArts Organization"), i18n("Icon for Krusader"), QStringLiteral("mail@usefularts.org"), nullptr);
    aboutData.addCredit(i18n("Gábor Lehel"), i18n("Viewer module for 3rd Hand"), QStringLiteral("illissius@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Mark Eatough"), i18n("Handbook Proof-Reader"), QStringLiteral("markeatough@yahoo.com"), nullptr);
    aboutData.addCredit(i18n("Jan Halasa"), i18n("The old Bookmark Module"), QStringLiteral("xhalasa@fi.muni.cz"), nullptr);
    aboutData.addCredit(i18n("Hans Löffler"), i18n("Dir history button"), nullptr, nullptr);
    aboutData.addCredit(i18n("Szombathelyi György"), i18n("ISO KIO slave"), nullptr, nullptr);
    aboutData.addCredit(i18n("Jan Willem van de Meent (Adios)"), i18n("Icons for Krusader"), QStringLiteral("janwillem@lorentz.leidenuniv.nl"), nullptr);
    aboutData.addCredit(i18n("Mikolaj Machowski"), i18n("Usability and QA"), QStringLiteral("<mikmach@wp.pl>"), nullptr);
    aboutData.addCredit(i18n("Cristi Dumitrescu"), i18n("QA, bug-hunting, patches and general help"), QStringLiteral("cristid@chip.ro"), nullptr);
    aboutData.addCredit(i18n("Aurelien Gateau"), i18n("patch for KViewer"), QStringLiteral("aurelien.gateau@free.fr"), nullptr);
    aboutData.addCredit(i18n("Milan Brabec"), i18n("the first patch ever!"), QStringLiteral("mbrabec@volny.cz"), nullptr);
    aboutData.addCredit(i18n("Asim Husanovic"), i18n("Bosnian translation"), QStringLiteral("asim@megatel.ba"), nullptr);
    aboutData.addCredit(i18n("Doutor Zero"), i18n("Brazilian Portuguese translation"), QStringLiteral("doutor.zero@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Milen Ivanov"), i18n("Bulgarian translation"), QStringLiteral("milen.ivanov@abv.bg"), nullptr);
    aboutData.addCredit(i18n("Quim Perez"), i18n("Catalan translation"), QStringLiteral("noguer@osona.com"), nullptr);
    aboutData.addCredit(i18n("Jinghua Luo"), i18n("Chinese Simplified translation"), QStringLiteral("luojinghua@msn.com"), nullptr);
    aboutData.addCredit(i18n("Mitek"), i18n("Old Czech translation"), QStringLiteral("mitek@email.cz"), nullptr);
    aboutData.addCredit(i18n("Martin Sixta"), i18n("Old Czech translation"), QStringLiteral("lukumo84@seznam.cz"), nullptr);
    aboutData.addCredit(i18n("Vaclav Jůza"), i18n("Czech translation"), QStringLiteral("VaclavJuza@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Anders Bruun Olsen"), i18n("Old Danish translation"), QStringLiteral("anders@bruun-olsen.net"), nullptr);
    aboutData.addCredit(i18n("Peter H. Sorensen"), i18n("Danish translation"), QStringLiteral("peters@skydebanen.net"), nullptr);
    aboutData.addCredit(i18n("Frank Schoolmeesters"), i18n("Dutch translation"), QStringLiteral("frank_schoolmeesters@yahoo.com"), nullptr);
    aboutData.addCredit(i18n("Rene-Pierre Lehmann"), i18n("Old French translation"), QStringLiteral("ripi@lepi.org"), nullptr);
    aboutData.addCredit(i18n("David Guillerm"), i18n("French translation"), QStringLiteral("dguillerm@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Christoph Thielecke"), i18n("Old German translation"), QStringLiteral("crissi99@gmx.de"), nullptr);
    aboutData.addCredit(i18n("Dirk Eschler"), i18n("German translation"), QStringLiteral("deschler@users.sourceforge.net"), nullptr);
    aboutData.addCredit(i18n("Spiros Georgaras"), i18n("Greek translation"), QStringLiteral("sngeorgaras@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Kukk Zoltan"), i18n("Old Hungarian translation"), QStringLiteral("kukkzoli@freemail.hu"), nullptr);
    aboutData.addCredit(i18n("Arpad Biro"), i18n("Hungarian translation"), QStringLiteral("biro_arpad@yahoo.com"), nullptr);
    aboutData.addCredit(i18n("Giuseppe Bordoni"), i18n("Italian translation"), QStringLiteral("geppo@geppozone.com"), nullptr);
    aboutData.addCredit(i18n("Hideki Kimura"), i18n("Japanese translation"), QStringLiteral("hangyo1973@gmail.com"), nullptr);
    aboutData.addCredit(i18n("UTUMI Hirosi"), i18n("Old Japanese translation"), QStringLiteral("utuhiro@mx12.freecom.ne.jp"), nullptr);
    aboutData.addCredit(i18n("Dovydas Sankauskas"), i18n("Lithuanian translation"), QStringLiteral("laisve@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Bruno Queiros"), i18n("Portuguese translation"), QStringLiteral("brunoqueiros@portugalmail.com"), nullptr);
    aboutData.addCredit(i18n("Lukasz Janyst"), i18n("Old Polish translation"), QStringLiteral("ljan@wp.pl"), nullptr);
    aboutData.addCredit(i18n("Pawel Salawa"), i18n("Polish translation"), QStringLiteral("boogie@myslenice.one.pl"), nullptr);
    aboutData.addCredit(i18n("Tomek Grzejszczyk"), i18n("Polish translation"), QStringLiteral("tgrzej@onet.eu"), nullptr);
    aboutData.addCredit(i18n("Dmitry A. Bugay"), i18n("Russian translation"), QStringLiteral("sam@vhnet.ru"), nullptr);
    aboutData.addCredit(i18n("Dmitry Chernyak"), i18n("Old Russian translation"), QStringLiteral("chernyak@mail.ru"), nullptr);
    aboutData.addCredit(i18n("Sasa Tomic"), i18n("Serbian translation"), QStringLiteral("stomic@gmx.net"), nullptr);
    aboutData.addCredit(i18n("Zdenko Podobný and Ondrej Pačay (Yogi)"), i18n("Slovak translation"), QStringLiteral("zdenop@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Matej Urbancic"), i18n("Slovenian translation"), QStringLiteral("matej.urban@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Rafael Munoz"), i18n("Old Spanish translation"), QStringLiteral("muror@hotpop.com"), nullptr);
    aboutData.addCredit(i18n("Alejandro Araiza Alvarado"), i18n("Spanish translation"), QStringLiteral("mebrelith@gmail.com"), nullptr);
    aboutData.addCredit(i18n("Erik Johanssen"), i18n("Old Swedish translation"), QStringLiteral("erre@telia.com"), nullptr);
    aboutData.addCredit(i18n("Anders Linden"), i18n("Old Swedish translation"), QStringLiteral("connyosis@gmx.net"), nullptr);
    aboutData.addCredit(i18n("Peter Landgren"), i18n("Swedish translation"), QStringLiteral("peter.talken@telia.com"), nullptr);
    aboutData.addCredit(i18n("Bekir Sonat"), i18n("Turkish translation"), QStringLiteral("bekirsonat@kde.org.tr"), nullptr);
    aboutData.addCredit(i18n("Ivan Petrouchtchak"), i18n("Ukrainian translation"), QStringLiteral("connyosis@gmx.net"), nullptr);
    aboutData.addCredit(i18n("Seongnam Jee"), i18n("Korean translation"), QStringLiteral("snjee@intellicam.com"), nullptr);

    // This will call QCoreApplication::setApplicationName, etc for us by using info in the KAboutData instance.
    // The only thing not called for us is setWindowIcon(), which is why we do it ourselves here.
    KAboutData::setApplicationData(aboutData);
#ifndef Q_OS_WIN // Windows: Qt uses the icon resource of panero.exe (IDI_ICON1)
    app.setWindowIcon(Icon(Krusader::appIconName()));
#endif

    // Command line arguments ...
    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    parser.addOption(QCommandLineOption(QStringList() << QLatin1String("left"), i18n("Start left panel at <path>"), QLatin1String("path")));
    parser.addOption(QCommandLineOption(QStringList() << QLatin1String("right"), i18n("Start right panel at <path>"), QLatin1String("path")));
    parser.addOption(QCommandLineOption(QStringList() << QLatin1String("profile"), i18n("Load this profile on startup"), QLatin1String("panel-profile")));
    parser.addOption(QCommandLineOption(QStringList() << "d" << QLatin1String("debug"), i18n("Enable debug output")));
    parser.addOption(QCommandLineOption(QStringLiteral("image-viewer"), i18n("Open image files in Panero Photos (the same as --tool photos)")));
    // Panero (D-055): a tool on its own; a running Panero takes over through D-Bus /Tools
    parser.addOption(QCommandLineOption(QStringLiteral("tool"), i18n("Open the files in one of Panero's tools: photos, pdf, player or text"),
                                        QStringLiteral("tool")));
    parser.addOption(QCommandLineOption(QStringLiteral("position"), i18n("With --tool: start at this page or time in seconds"),
                                        QStringLiteral("page|seconds")));
    parser.addPositionalArgument(QLatin1String("url"), i18n("URL to open, or files with --tool or --image-viewer"), QStringLiteral("[URL|FILE...]"));
#ifndef Q_OS_WIN
    // FM-8: Panero's chooser for another program's Open or Save dialog, started by panero-portal
    QCommandLineOption portalChooser(QStringLiteral("portal-chooser"), i18n("Show the Open or Save dialog that panero-portal asks for"));
    portalChooser.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(portalChooser);
    // the bus starts Panero like this when a dialog wants a cloud drive (PaneroCloudService)
    QCommandLineOption background(QStringLiteral("background"), i18n("Start with the window minimized"));
    background.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(background);
#endif

    // check for command line arguments
    parser.process(app);
    aboutData.processCommandLine(&parser);

#ifndef Q_OS_WIN
    // before the crash handler and the single instance: a chooser that fails ends at once,
    // and panero-portal opens the desktop's dialog instead
    if (parser.isSet(portalChooser)) {
        krConfig = KSharedConfig::openConfig().data();
        PaneroAppearance::instance()->apply();
        PaneroProgramPlaces::install(false);
        PaneroQuickViewPane::install();
        return PaneroPortalChooser::run();
    }
#endif

    // handle crashes
    KCrash::initialize();
    KCrash::setEmergencySaveFunction(handleCrash);

    // set global message handler
    KrServices::setGlobalKrMessageHandler(parser.isSet("debug"));

    KConfigGroup cfg(KSharedConfig::openConfig(), QStringLiteral("Look&Feel"));
    bool singleInstanceMode = cfg.readEntry("Single Instance Mode", _SingleInstanceMode);

    QString url;
    if(!parser.positionalArguments().isEmpty()) {
        url = parser.positionalArguments().first();
    }

    QString appName = QStringLiteral("panero");
    if (!singleInstanceMode)
        appName += QString("%1").arg(getpid());

    // Windows has no D-Bus session bus: single-instance mode and remote control are
    // not available there, everything else works without it.
    QDBusConnection dbus = QDBusConnection::sessionBus();
    const bool haveDBus = dbus.isConnected();
#ifndef Q_OS_WIN
    if (!haveDBus) {
        fprintf(stderr, "Cannot connect to the D-BUS session bus.\n"
                "To start it, run:\n"
                "\teval `dbus-launch --auto-syntax`\n");
    }
#endif

    // The image viewer's launcher without a photo opens Panero in Pictures,
    // so the pinned icon is never a dead end (D-037, N8).
    const QString toolName = parser.value(QStringLiteral("tool"));
    const bool viewerMode = parser.isSet("image-viewer") || toolName == QLatin1String("photos");
    const bool viewerWithoutPhotos = viewerMode && parser.positionalArguments().isEmpty();
    if (viewerWithoutPhotos) {
        const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        url = QFileInfo(pictures).isDir() ? pictures : QDir::homePath();
    }

    PaneroImageViewerService imageViewer;
    // the tool plugins reach Panero's one Undo and the Activity list through it
    static PaneroProgramToolHost toolHost;
    PaneroTools::self()->setHost(&toolHost);
    // Panero Photos is built in; the other tools are plugins loaded on first use (D-055)
    PaneroTools::self()->setBuiltin(QStringLiteral("photos"), [&imageViewer](const QStringList &paths, const QString &, const QString &token) {
        return imageViewer.openImagesActivated(paths, token);
    });

    // A plugin tool on its own (`panero --tool pdf FILE`): a running Panero opens it;
    // otherwise this process shows only the tool and ends with its last window.
    if (!toolName.isEmpty() && !viewerMode) {
        QStringList files;
        const QDir base = QDir::current();
        for (const QString &file : parser.positionalArguments())
            files.append(file.contains(QLatin1String(":/")) ? file : QDir::cleanPath(base.absoluteFilePath(file)));
        const QString position = parser.value(QStringLiteral("position"));
        const QString service = QStringLiteral(PANERO_APP_ID);
        const bool ownsService = haveDBus && dbus.registerService(service);
        if (haveDBus && !ownsService) {
            bool answered = false;
            const bool opened = repliedTrue(callRunning(dbus, QLatin1String(toolsObject), QStringLiteral(PANERO_APP_ID ".Tools"), QStringLiteral("available"),
                                                        QStringLiteral("open"), {toolName, files, position, launchToken}),
                                            &answered);
            if (answered) {
                if (launchToken.isEmpty())
                    KStartupInfo::appStarted();
                if (!opened)
                    fprintf(stderr, "%s\n", qPrintable(i18n("The running Panero could not open this in %1.", PaneroTools::displayName(toolName))));
                return opened ? 0 : 2;
            }
        }
        if (ownsService) {
            dbus.registerObject(QLatin1String(toolsObject), PaneroTools::self(), QDBusConnection::ExportScriptableSlots);
            dbus.registerObject(QLatin1String(imageViewerObject), &imageViewer, QDBusConnection::ExportScriptableSlots);
        }
        krConfig = KSharedConfig::openConfig().data();
        PaneroAppearance::instance()->apply();
#ifndef Q_OS_WIN
        PaneroProgramPlaces::install(false);
#endif
        PaneroQuickViewPane::install();
        PaneroResizeBand::install();
        app.setQuitOnLastWindowClosed(false);
        const auto quitWhenIdle = [&app, &imageViewer]() {
            if (PaneroTools::self()->isIdle() && imageViewer.isIdle())
                app.quit();
        };
        QObject::connect(PaneroTools::self(), &PaneroTools::idle, &app, quitWhenIdle);
        QObject::connect(&imageViewer, &PaneroImageViewerService::idle, &app, quitWhenIdle);
        if (!PaneroTools::self()->open(toolName, files, position, launchToken)) {
            fprintf(stderr, "%s\n", qPrintable(PaneroTools::self()->lastError()));
            return 2;
        }
        makeToolsDefaultLater(&app);
        return app.exec();
    }

    if (viewerMode && !viewerWithoutPhotos) {
        QStringList paths;
        const QDir base = QDir::current();
        for (const QString &file : parser.positionalArguments())
            paths.append(QDir::cleanPath(base.absoluteFilePath(file)));
        const QString service = QStringLiteral(PANERO_APP_ID);
        const QString object = QLatin1String(imageViewerObject);
        const bool ownsService = haveDBus && dbus.registerService(service);
        if (haveDBus && !ownsService) {
            // The running Panero shows the window; it gets this launch's
            // token so the window may come to the front (H8). A Panero that does
            // not answer within 3 s (its window busy): this process shows it.
            const QString &token = launchToken;
            if (repliedTrue(callRunning(dbus, object, QStringLiteral(PANERO_APP_ID ".ImageViewer"), QStringLiteral("isRunning"),
                                        QStringLiteral("openImagesActivated"), {paths, token}))) {
                if (token.isEmpty())
                    KStartupInfo::appStarted();
                return 0;
            }
        }
        if (ownsService && !dbus.registerObject(object, &imageViewer, QDBusConnection::ExportScriptableSlots))
            qWarning() << "Could not register the Panero image viewer" << dbus.lastError();
        if (ownsService)
            dbus.registerObject(QLatin1String(toolsObject), PaneroTools::self(), QDBusConnection::ExportScriptableSlots);

        krConfig = KSharedConfig::openConfig().data();
        PaneroAppearance::instance()->apply();
#ifndef Q_OS_WIN
        PaneroProgramPlaces::install(true); // Show in Panero opens the main window here
#endif
        PaneroQuickViewPane::install();
        PaneroResizeBand::install();
        // Jobs owns widget actions. Destroy them before QApplication tears down styles.
        std::unique_ptr<JobMan> viewerJobs(new JobMan(nullptr));
        krJobMan = viewerJobs.get();
        app.setQuitOnLastWindowClosed(false);
        QPointer<Krusader> manager;
        // ends with the last window of the viewer and of any tool opened meanwhile
        const auto quitWhenIdle = [&app, &manager, &imageViewer]() {
            if (!manager && imageViewer.isIdle() && PaneroTools::self()->isIdle())
                app.quit();
        };
        QObject::connect(&imageViewer, &PaneroImageViewerService::idle, &app, quitWhenIdle);
        QObject::connect(PaneroTools::self(), &PaneroTools::idle, &app, quitWhenIdle);
        QObject::connect(&imageViewer, &PaneroImageViewerService::showInManager, &app,
            [&app, &manager, &parser, &dbus, haveDBus, &appName](const QString &path, const QSet<QString> &marks) {
                if (!manager) {
                    PaneroToolBar::migrateLayout();
                    PaneroToolBar::migrateSettings();
                    PaneroFirstStart::runOnFirstStart();
                    Krusader::AppName = appName;
                    manager = new Krusader(parser);
                    app.setQuitOnLastWindowClosed(true);
                    if (haveDBus) {
                        registerFileManagerObjects(dbus, appName, manager);
#ifndef Q_OS_WIN
                        PaneroCloudService::start(manager);
                        PaneroDefaultFileManager::startService();
#endif
                    }
#ifndef Q_OS_WIN
                    PaneroCloud::instance()->setPlacesEnabled(true);
#endif
                }
                PaneroViewerController::reveal(path, marks, PaneroViewerController::Where::NewTab);
            });
        if (!imageViewer.openImages(paths)) {
            qWarning().noquote() << i18n("Pass at least one supported image file to --image-viewer.");
            return 2;
        }
        makeToolsDefaultLater(&app);
        const int result = app.exec();
#ifndef Q_OS_WIN
        if (manager) {
            leaveCloud();
        }
#endif
        return result;
    }

    if (singleInstanceMode && haveDBus) {
        // Panero: at most 3 s for the running window's answer (callRunning); a busy one
        // (waiting for a phone or a network folder) gets a window of this process
        const QString instance = QStringLiteral("/Instances/") + appName;
        const QString instanceInterface = QStringLiteral(PANERO_APP_ID ".Instance");
        QDBusMessage probe = QDBusMessage::createMethodCall(QStringLiteral(PANERO_APP_ID), instance, instanceInterface, QStringLiteral("isRunning"));
        const QDBusMessage alive = QDBusConnection::sessionBus().call(probe, QDBus::Block, handOverWait);
        bool running = false;
        if (repliedTrue(alive, &running) && running) {
            KStartupInfo::appStarted();
            if (parser.isSet("left"))
                openTabsRemote(parser.value("left").split(','), true, appName);
            if (parser.isSet("right"))
                openTabsRemote(parser.value("right").split(','), false, appName);
            if(!url.isEmpty()) {
                QDBusMessage open = QDBusMessage::createMethodCall(QStringLiteral(PANERO_APP_ID), instance, instanceInterface, QStringLiteral("openUrl"));
                open << url;
                const QDBusMessage reply = QDBusConnection::sessionBus().call(open, QDBus::Block, handOverWait);
                if (reply.type() == QDBusMessage::ErrorMessage)
                    fprintf(stderr, "DBus Error: %s, %s\n", qPrintable(reply.errorName()), qPrintable(reply.errorMessage()));
            }
            return 0;
        }
        if (alive.type() == QDBusMessage::ErrorMessage && alive.errorName() != QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown")
            && alive.errorName() != QLatin1String("org.freedesktop.DBus.Error.UnknownObject"))
            fprintf(stderr, "DBus Error: %s, %s\n", qPrintable(alive.errorName()), qPrintable(alive.errorMessage()));
    }

#ifndef Q_OS_WIN
    // Panero as the default file manager (D-048 F1): a folder from another application
    // opens in the running window, in a tab
    if (haveDBus && !url.isEmpty() && !parser.isSet("left") && !parser.isSet("right")
        && PaneroDefaultFileManager::openInRunning(url, launchToken)) {
        if (launchToken.isEmpty())
            KStartupInfo::appStarted();
        return 0;
    }
    // the AppImage brings KIO's password prompts along when the desktop has none
    if (haveDBus)
        PaneroAppImage::startHelpers(dbus);
#endif

    // Panero: a profile without Panero settings yet gets the first-start assistant, not What's New
    bool newProfile = PaneroHelp::isNewProfile();

    // Panero: offer a one-time, explicit import of an existing Krusader configuration
    // (or perform an import requested from the Settings menu) before the configuration is used.
    if (PaneroImport::offerImportOnFirstRun(nullptr))
        newProfile = true; // started from Krusader's settings: no Panero notes for them

    // Panero: a new default toolbar layout replaces a stale saved one
    PaneroToolBar::migrateLayout();
    PaneroToolBar::migrateSettings();

    // Panero look (light/dark following the desktop, Fusion + Panero palette) - Panero only
    PaneroAppearance::instance()->apply();
    // dialogs without a parent open centred on the Panero window
    PaneroDialogPlacement::install();
    PaneroResizeBand::install();
    // new users: the first-start assistant (look, drives, mouse) before the window opens
    PaneroFirstStart::runOnFirstStart();

    // splash screen - if the user wants one
    QSplashScreen *splash = nullptr;
    { // don't remove bracket
        KConfigGroup cfg(KSharedConfig::openConfig(), QStringLiteral("Look&Feel"));
        if (cfg.readEntry("Show splashscreen", _ShowSplashScreen) && !parser.isSet(background)) {
            QString splashFilename = QStandardPaths::locate(QStandardPaths::DataLocation, QStringLiteral("splash.png"));
            QPixmap pixmap(splashFilename);
            if (!pixmap.isNull()) {
                splash = new QSplashScreen(pixmap);
                splash->show();
            }
        }
    } // don't remove bracket

    Krusader::AppName = appName;
#ifndef Q_OS_WIN
    PaneroProgramPlaces::install(true);
#endif
    PaneroQuickViewPane::install();
    auto *krusader = new Krusader(parser);
    makeToolsDefaultLater(&app);

    if(!url.isEmpty())
        krusader->openUrl(url);

    // Panero: result of a settings import; What's New once after an update (D-024)
    // (not over other programs when a dialog's cloud drive started Panero: next time then)
    if (!parser.isSet(background))
        PaneroHelp::afterStart(krusader, newProfile);
    // the first-start assistant's "connect a cloud drive when Panero opens" (D-057 FS1)
    PaneroFirstStart::afterStart(krusader);

    // Panero's pop-ups take the accent colour of the theme setting (FM-11)
    PaneroPopup::setAccentProvider([]() { return PaneroTheme::accentColor(PaneroTheme::isDark()); });
    // marks look the same in the tools as in the panels: the panels' mark colour (D-065)
    PaneroToolIcons::setMarkColorProvider([]() { return PaneroTheme::scheme().markForeground; });
    // Krusader's and KDE's windows in Panero's look, like the pop-ups (D-065)
    PaneroWindowStyle::installForDialogs();
    // KIO's questions during copies (file already there, cannot read or write) are
    // Panero's pop-ups (D-059 P3, P4, P7), for every KIO job of the process
    PaneroAskUser::install();

    // Panero (25A, D-057 C1): operations a crash or a forced stop interrupted; the
    // journal's last lines reach the disk before Panero ends
    // (a notice over the panels with Show; it stays in the Activity until decided)
    QObject::connect(PaneroOperationJournal::self(), &PaneroOperationJournal::interruptedFound, krusader, [krusader]() {
        const QString text = PaneroInterrupted::notice();
        PaneroNotice *notice = PaneroMainNotice::get();
        if (text.isEmpty() || !notice)
            return;
        notice->showMessage(text, i18n("Show"), [krusader]() { PaneroInterrupted::resolve(krusader); });
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: interrupted notice \"%s\"\n", qPrintable(text));
    });
    // moving to the Trash does not ask: it says what it did, with Undo beside it (D-070 Q3)
    QObject::connect(PaneroUndo::self(), &PaneroUndo::trashed, krusader, [krusader](const QList<QUrl> &urls) {
        PaneroNotice *notice = PaneroMainNotice::get();
        if (!notice || urls.isEmpty())
            return;
        const QString name = urls.first().fileName();
        const int step = PaneroUndo::self()->nextStep();
        const QString text = urls.size() == 1
            ? PANERO_TEXT(i18n("“%1” moved to the Trash", name), i18n("“%1” moved to the Recycle Bin", name))
            : PANERO_TEXT(i18np("%1 item moved to the Trash", "%1 items moved to the Trash", urls.size()),
                          i18np("%1 item moved to the Recycle Bin", "%1 items moved to the Recycle Bin", urls.size()));
        notice->showMessage(text, i18n("Undo"), [step]() {
            if (PaneroUndo::self()->nextStep() == step)
                PaneroUndo::self()->undo();
        });
        // something else is the next step now (done or undone): Undo would mean that
        auto *watch = new QObject(notice);
        QObject::connect(PaneroUndo::self(), &PaneroUndo::nextStepChanged, watch, [notice, watch, step, text]() {
            if (PaneroUndo::self()->nextStep() == step)
                return;
            if (notice->text() == text)
                notice->dismiss();
            watch->deleteLater();
        });
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: trash notice \"%s\"\n", qPrintable(text));
    });
    PaneroOperationJournal::self()->checkAtStart();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, []() { PaneroOperationJournal::self()->flush(); });

    if (haveDBus) {
        if (!dbus.interface()->isServiceRegistered(QStringLiteral(PANERO_APP_ID)) && !dbus.registerService(QStringLiteral(PANERO_APP_ID)))
            qWarning() << "Could not register the Panero D-Bus service" << dbus.lastError();
        registerFileManagerObjects(dbus, appName, krusader);
        if (!dbus.registerObject(QLatin1String(imageViewerObject), &imageViewer, QDBusConnection::ExportScriptableSlots))
            qWarning() << "Could not register the Panero image viewer" << dbus.lastError();
        if (!dbus.registerObject(QLatin1String(toolsObject), PaneroTools::self(), QDBusConnection::ExportScriptableSlots))
            qWarning() << "Could not register Panero's tools" << dbus.lastError();
#ifndef Q_OS_WIN
        PaneroCloudService::start(krusader);
        PaneroDefaultFileManager::startService();
#endif
    }
    QObject::connect(&imageViewer, &PaneroImageViewerService::showInManager, &app, [](const QString &path, const QSet<QString> &marks) {
        PaneroViewerController::reveal(path, marks, PaneroViewerController::Where::NewTab);
    });

    // catching SIGTERM, SIGHUP, SIGINT
#ifndef Q_OS_WIN
    catchExitSignals(&app);
#else
    std::signal(SIGTERM, handleExitSignal);
    std::signal(SIGINT, handleExitSignal);
#endif

    QObject::connect(&app, &QGuiApplication::applicationStateChanged, SLOTS, &KrSlots::applicationStateChanged);

    // developer/test aid: PANERO_DEV_GRAB=/path/shot.png:3000 saves a grab of the main
    // window after the given delay (works on Wayland, where external screenshots are restricted)
    const QString devGrab = qEnvironmentVariable("PANERO_DEV_GRAB");
    if (!devGrab.isEmpty()) {
        const int colon = devGrab.lastIndexOf(QLatin1Char(':'));
        const QString path = colon > 0 ? devGrab.left(colon) : devGrab;
        const int delay = colon > 0 ? devGrab.mid(colon + 1).toInt() : 3000;
        QTimer::singleShot(delay, krusader, [krusader, path]() {
            krusader->grab().save(path);
            fprintf(stderr, "PANERO_DEV_GRAB saved %s (platform %s)\n", qPrintable(path),
                    qPrintable(QGuiApplication::platformName()));
        });
    }

    // test aid: with PANERO_UI_TRACE, a GUI thread held up for a moment is named
    // ("ui: stall N ms"), so window tests can measure freezes (slow drives, phones)
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        auto *beat = new QTimer(&app);
        auto *since = new QElapsedTimer;
        since->start();
        beat->setInterval(50);
        QObject::connect(beat, &QTimer::timeout, &app, [since]() {
            const qint64 gap = since->restart();
            if (gap > 250)
                fprintf(stderr, "ui: stall %lld ms\n", static_cast<long long>(gap));
        });
        beat->start();
    }

    // developer aid (screenshots, window tests): PANERO_DEV_ACTIVITY=9000 opens the
    // Activity flyout after the given delay; with PANERO_DEV_ACTIVITY_VIEW=window the
    // Activity window instead, with =cloud the Cloud button's flyout
    const int devActivity = qEnvironmentVariableIntValue("PANERO_DEV_ACTIVITY");
    if (devActivity > 0) {
        QTimer::singleShot(devActivity, krusader, [krusader]() {
            const QString view = qEnvironmentVariable("PANERO_DEV_ACTIVITY_VIEW");
            if (view == QLatin1String("window")) {
                PaneroActivityView::showWindow(krusader);
                return;
            }
            const bool cloud = view == QLatin1String("cloud");
            auto *button = krusader->findChild<QWidget *>(cloud ? QStringLiteral("panero_cloud_button") : QStringLiteral("panero_jobs_button"));
            PaneroActivityView::showFlyout(button && button->isVisible() ? button : nullptr, false,
                                           cloud ? PaneroActivityView::Scope::Cloud : PaneroActivityView::Scope::Files);
        });
    }

    // hide splashscreen
    if (splash) {
        splash->finish(krusader);
        delete splash;
    }
#ifdef Q_OS_WIN
    return app.exec();
#else
    // Panero: connected cloud drives appear as places (path bar starts with
    // the drive's name)
    PaneroCloud::instance()->setPlacesEnabled(true);
    // let's go.
    const int result = app.exec();
    leaveCloud();
    return result;
#endif
}
