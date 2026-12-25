/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportalchooser.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/panerowork.h"
#ifdef PANERO_HAVE_KWAYLAND
#include "panerowaylandparent.h"
#endif

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMap>
#include <QScreen>
#include <QTimer>
#include <QWindow>

#include <cstdio>
#include <unistd.h>
#include <functional>

namespace
{
const char Group[] = "Panero Portal";

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

void say(const QByteArray &line)
{
    std::fputs(("PANERO-CHOOSER " + line + '\n').constData(), stdout);
    std::fflush(stdout);
}

/// The chooser's window: closing it from the title bar cancels.
class ChooserWindow : public QMainWindow
{
public:
    std::function<void()> onClose;

protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (onClose)
            onClose();
        event->accept();
    }
};

class Session
{
public:
    Session(const QJsonObject &json)
        : m_json(json)
    {
        const QString kind = json.value(QStringLiteral("kind")).toString();
        m_saveFiles = kind == QLatin1String("savefiles");
        if (kind == QLatin1String("folder") || m_saveFiles)
            m_request.kind = PaneroFileChooser::Kind::Folder;
        else if (kind == QLatin1String("save"))
            m_request.kind = PaneroFileChooser::Kind::Save;
        else
            m_request.kind = PaneroFileChooser::Kind::Files;
        m_request.writes = m_saveFiles; // (a folder chosen by another program may be there to be read)
        m_request.title = json.value(QStringLiteral("title")).toString();
        m_request.action = json.value(QStringLiteral("accept")).toString();
        m_request.multiple = json.value(QStringLiteral("multiple")).toBool();
        m_request.startFolder = json.value(QStringLiteral("folder")).toString();
        m_request.name = json.value(QStringLiteral("name")).toString();
        m_request.settingsGroup = QLatin1String(Group);
        m_request.ownWindow = true;
        for (const QJsonValue &value : json.value(QStringLiteral("filters")).toArray()) {
            PaneroFileChooser::Filter filter;
            filter.name = value.toObject().value(QStringLiteral("name")).toString();
            for (const QJsonValue &pattern : value.toObject().value(QStringLiteral("patterns")).toArray())
                filter.patterns << pattern.toString();
            m_request.filters << filter;
        }
        m_request.filter = json.value(QStringLiteral("filter")).toInt();
        for (const QJsonValue &value : json.value(QStringLiteral("choices")).toArray()) {
            const QJsonObject offered = value.toObject();
            PaneroFileChooser::Choice choice;
            choice.id = offered.value(QStringLiteral("id")).toString();
            choice.label = offered.value(QStringLiteral("label")).toString();
            choice.value = offered.value(QStringLiteral("value")).toString();
            for (const QJsonValue &option : offered.value(QStringLiteral("options")).toArray())
                choice.options << qMakePair(option.toObject().value(QStringLiteral("id")).toString(), option.toObject().value(QStringLiteral("label")).toString());
            m_request.choices << choice;
        }
        for (const QJsonValue &name : json.value(QStringLiteral("files")).toArray())
            m_files << name.toString();

        m_window = new ChooserWindow;
        m_window->setObjectName(QStringLiteral("paneroPortalChooser"));
        m_window->setWindowTitle(m_request.title);
        m_window->setCentralWidget(new QWidget(m_window));
        const KConfigGroup settings(KSharedConfig::openConfig(), Group);
        // (960×620 was the size before the sidebar's sections, 0.12.0~dev.1)
        const QSize kept = settings.readEntry("Window Size", QSize());
        const QSize screen = m_window->screen() ? m_window->screen()->availableSize() : QSize(1280, 800);
        m_window->resize((kept.isEmpty() || kept == QSize(960, 620) ? QSize(1100, 760) : kept).boundedTo(screen));
        m_window->onClose = [this]() {
            answer(QStringList(), -1);
        };
        keepAbove(json.value(QStringLiteral("parent")).toString());
    }

    void show()
    {
        m_window->show();
        m_window->raise();
        m_window->activateWindow();
        keepAboveOnWayland(m_json.value(QStringLiteral("parent")).toString());
        // the event loop runs and the window is mapped: panero-portal stops waiting
        QTimer::singleShot(0, m_window, []() {
            say("shown");
        });
        ask();
    }

private:
    /// The program's window as the parent (X11), so the chooser stays above it.
    void keepAbove(const QString &parent)
    {
        if (!parent.startsWith(QLatin1String("x11:")) || QGuiApplication::platformName() != QLatin1String("xcb"))
            return;
        bool ok = false;
        const WId id = parent.mid(4).toULongLong(&ok, 16);
        if (!ok || !id)
            return;
        m_window->winId(); // the native window, for its handle
        QWindow *foreign = QWindow::fromWinId(id);
        if (foreign && m_window->windowHandle())
            m_window->windowHandle()->setTransientParent(foreign);
    }

    /// The same on Wayland (xdg-foreign), once the window is there.
    void keepAboveOnWayland(const QString &parent)
    {
#ifdef PANERO_HAVE_KWAYLAND
        const QString prefix = QStringLiteral("wayland:");
        if (parent.startsWith(prefix) && parent.size() > prefix.size() && QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
            PaneroWaylandParent::set(m_window->windowHandle(), parent.mid(prefix.size()));
#else
        Q_UNUSED(parent)
#endif
    }

    void ask()
    {
        PaneroFileChooser::choose(m_window, m_request, [this](const PaneroFileChooser::Result &result) {
            m_choices = result.choices;
            if (result.paths.isEmpty()) {
                answer(QStringList(), -1);
                return;
            }
            if (!m_saveFiles) {
                answer(result.paths, result.filter);
                return;
            }
            // several files into one folder: which are there already? (the drive may be slow)
            const QString folder = result.paths.first();
            const QStringList files = m_files;
            const int filter = result.filter;
            PaneroWork::run(m_window, [folder, files]() {
                QStringList existing;
                for (const QString &name : files) {
                    if (QFileInfo::exists(QDir(folder).absoluteFilePath(name)))
                        existing << name;
                }
                return existing;
            }, [this, folder, filter](const QStringList &existing) {
                if (confirmReplace(folder, existing))
                    answer({folder}, filter);
                else
                    ask(); // another folder
            });
        });
    }

    /// Replacing files that are already there is asked once.
    bool confirmReplace(const QString &folder, const QStringList &existing)
    {
        if (existing.isEmpty())
            return true;
        const QString heading = existing.size() == 1 ? i18n("Replace “%1”?", existing.first()) : i18np("Replace one file?", "Replace %1 files?", existing.size());
        PaneroPopup replace(m_window, PaneroPopup::Warning, heading, i18n("Files of these names are already in “%1”. Saving replaces them.", QDir(folder).dirName()));
        if (existing.size() > 1)
            replace.setItems(existing);
        replace.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        replace.addButton(i18n("Replace"), QIcon(), 1, PaneroPopup::Primary);
        replace.setDefaultResult(2);
        return replace.run() == 1;
    }

    void answer(const QStringList &paths, int filter)
    {
        if (m_answered)
            return;
        m_answered = true;
        QJsonObject json;
        json.insert(QStringLiteral("response"), paths.isEmpty() ? 1 : 0);
        json.insert(QStringLiteral("paths"), QJsonArray::fromStringList(paths));
        if (filter >= 0)
            json.insert(QStringLiteral("filter"), filter);
        QJsonObject choices;
        for (auto it = m_choices.constBegin(); it != m_choices.constEnd(); ++it)
            choices.insert(it.key(), it.value());
        if (!choices.isEmpty())
            json.insert(QStringLiteral("choices"), choices);
        say("result " + QJsonDocument(json).toJson(QJsonDocument::Compact));
        if (tracing())
            qInfo("ui: portal chooser answered response=%d paths=%s", paths.isEmpty() ? 1 : 0, qPrintable(paths.join(QLatin1Char('|'))));
        KConfigGroup settings(KSharedConfig::openConfig(), Group);
        settings.writeEntry("Window Size", m_window->size());
        settings.sync();
        m_window->onClose = nullptr;
        m_window->hide();
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    }

    QJsonObject m_json;
    PaneroFileChooser::Request m_request;
    QStringList m_files;
    QMap<QString, QString> m_choices;
    bool m_saveFiles = false;
    bool m_answered = false;
    ChooserWindow *m_window = nullptr;
};
} // namespace

namespace PaneroPortalChooser
{
int run()
{
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly)) {
        std::fprintf(stderr, "panero: no request for the chooser\n");
        return 2;
    }
    const QJsonObject json = QJsonDocument::fromJson(input.readLine()).object();
    if (json.isEmpty()) {
        std::fprintf(stderr, "panero: the chooser's request is not readable\n");
        return 2;
    }
    if (tracing())
        qInfo("ui: portal chooser kind=%s title=%s", qPrintable(json.value(QStringLiteral("kind")).toString()),
              qPrintable(json.value(QStringLiteral("title")).toString()));
    // panero-portal gone (stopped, crashed, also before this window is up): nobody waits
    // for the answer, so the chooser ends; it gives its own process id in the request
    const pid_t owner = static_cast<pid_t>(json.value(QStringLiteral("owner")).toInt());
    const auto ownerGone = [owner]() {
        return owner > 0 && getppid() != owner;
    };
    if (ownerGone())
        return 3;
    qApp->setQuitOnLastWindowClosed(false);
    Session session(json);
    session.show();
    QTimer watch;
    QObject::connect(&watch, &QTimer::timeout, qApp, [ownerGone]() {
        if (ownerGone()) {
            if (tracing())
                qInfo("ui: portal chooser ends: panero-portal is gone");
            QCoreApplication::exit(3);
        }
    });
    watch.start(500);
    return qApp->exec();
}
}
