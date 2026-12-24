/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosessionend.h"

#include "krusader.h"
#include "Dialogs/paneropopup.h"
#include "ToolKit/panerounsaved.h"

#include <KLocalizedString>

#include <QApplication>
#include <QEvent>
#include <QSessionManager>

namespace
{
bool stoppedByUser = false;

void ask(QSessionManager &session)
{
    stoppedByUser = false;
    const QStringList names = PaneroUnsaved::names();
    if (names.isEmpty() || !session.allowsInteraction())
        return; // nothing to lose, or no question allowed: what is there is kept
    enum { LogOut = 1, Stay = 2 };
    PaneroPopup popup(QApplication::activeWindow(), PaneroPopup::Warning,
                      names.size() == 1 ? i18n("“%1” has unsaved changes", names.first()) : i18np("%1 file has unsaved changes", "%1 files have unsaved changes", names.size()),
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
}

bool PaneroSessionEnd::stopped()
{
    return stoppedByUser;
}
