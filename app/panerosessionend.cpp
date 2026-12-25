/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosessionend.h"

#include "krusader.h"
#include "Dialogs/paneropopup.h"
#include "ToolKit/panerounsaved.h"

#include <KLocalizedString>

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QEvent>
#include <QSessionManager>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace
{
bool stoppedByUser = false;

QString unsavedText(const QStringList &names)
{
    return names.size() == 1 ? i18n("“%1” has unsaved changes", names.first()) : i18np("%1 file has unsaved changes", "%1 files have unsaved changes", names.size());
}

#ifdef Q_OS_WIN
HWND blocking = nullptr; ///< the window that Windows shows the reason of

void ask(QSessionManager &session)
{
    const QStringList names = PaneroUnsaved::names();
    stoppedByUser = !names.isEmpty();
    if (names.isEmpty())
        return;
    const QWindowList windows = QGuiApplication::topLevelWindows();
    for (QWindow *window : windows) {
        if (!window->isVisible() || window->transientParent() || !window->handle())
            continue;
        blocking = reinterpret_cast<HWND>(window->winId());
        ShutdownBlockReasonCreate(blocking, reinterpret_cast<const wchar_t *>(unsavedText(names).left(MAX_STR_BLOCKREASON - 1).utf16()));
        break;
    }
    session.cancel();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: session end stopped: %s\n", qPrintable(unsavedText(names)));
}

/// What the user chose, or that the session ends: Windows ends the process right after the message.
class EndMessage : public QAbstractNativeEventFilter
{
public:
    bool nativeEventFilter(const QByteArray &, void *message, long *) override
    {
        const MSG *msg = static_cast<const MSG *>(message);
        if (msg->message != WM_ENDSESSION)
            return false;
        if (blocking)
            ShutdownBlockReasonDestroy(blocking);
        blocking = nullptr;
        if (msg->wParam && !m_ended) { // (each window gets it)
            m_ended = true;
            Krusader::emergencySaveSettings();
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                fprintf(stderr, "ui: session ended\n");
        }
        return false;
    }

private:
    bool m_ended = false;
};
#else
void ask(QSessionManager &session)
{
    stoppedByUser = false;
    const QStringList names = PaneroUnsaved::names();
    if (names.isEmpty() || !session.allowsInteraction())
        return; // nothing to lose, or no question allowed: what is there is kept
    enum { LogOut = 1, Stay = 2 };
    PaneroPopup popup(QApplication::activeWindow(), PaneroPopup::Warning, unsavedText(names),
                      i18n("The computer is about to log out. Panero keeps the changes and offers them when the file is opened again."));
    if (names.size() > 1)
        popup.setItems(names);
    popup.addButton(i18n("Cancel Log Out"), QIcon(), Stay, PaneroPopup::Cancel);
    popup.addButton(i18n("Log Out"), QIcon(), LogOut, PaneroPopup::Primary);
    popup.setDefaultResult(Stay);
    stoppedByUser = popup.run() != LogOut;
    if (stoppedByUser)
        session.cancel(); // (said with the end of the question)
    else
        session.release();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: session end %s", stoppedByUser ? "stopped" : "accepted");
}
#endif
}

namespace
{
/// The session has ended (the desktop's word for it is a Quit event): Qt would close window
/// after window, each with its question. Panero ends as with a signal: what is unsaved is kept.
class EndFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != qApp || event->type() != QEvent::Quit)
            return QObject::eventFilter(watched, event);
        Krusader::emergencySaveSettings();
        QCoreApplication::exit(0);
        return true;
    }
};
}

void PaneroSessionEnd::install()
{
    // Qt's own answer closes every window, one question for each; the windows stay until the
    // session has really ended
    QGuiApplication::setFallbackSessionManagementEnabled(false);
    QObject::connect(qApp, &QGuiApplication::commitDataRequest, qApp, ask, Qt::DirectConnection);
    qApp->installEventFilter(new EndFilter(qApp));
#ifdef Q_OS_WIN
    static EndMessage endMessage;
    qApp->installNativeEventFilter(&endMessage);
#endif
}

bool PaneroSessionEnd::stopped()
{
    return stoppedByUser;
}
