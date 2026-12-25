/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROINSTANCE_H
#define PANEROINSTANCE_H

#include <QElapsedTimer>
#include <QMutex>
#include <QObject>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

/**
 * One Panero (D-070 Q1, D-075): a folder from another program and `panero FOLDER` go to the
 * main window that is open. "New Window" (`panero --new-window`) starts another one, and so
 * does a start without anything to show: a desktop brings an open window to the front by
 * itself, and runs the plain command when the user wants a second one. GNOME did that for
 * "New Window" as long as it knew the menu file of an older Panero (owner, 0.5.0~rc.1). A
 * window that nobody sees (in the tray, started for a cloud drive) is shown instead.
 *
 * The main window has a name of its own on the session bus, busName() (Windows has no bus:
 * a named pipe, PaneroPipe). The program's name
 * PANERO_APP_ID is not enough: a photo or a PDF that was opened first has it, and a folder
 * sent there found no window (review 4-2).
 *
 * - The name is taken before the window is built (claim()), so of two starts at the same
 *   moment one gets it, and the other hands over what it was started with.
 * - What arrives while the window is being built waits for ready().
 * - The calls are answered by a thread of their own. When the window does not take a start
 *   within a few seconds (it waits for a phone or a server), the start is refused, and the
 *   new process shows a window itself.
 * - A second window waits in the bus's queue for the name and takes over when the first
 *   one closes.
 * - A second window opens a little smaller than the first and in front of it, so both are
 *   seen. A desktop that centres new windows put it exactly over the first, with the same
 *   folders: nothing seemed to happen (owner, 0.12.0~dev.3). On Wayland only the size helps:
 *   a program cannot choose the place there.
 */
class PaneroInstance : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.norbcraft.panero.Window")
public:
    /// What Panero was started with. Everything is absolute: the open window has another working folder.
    struct Launch {
        QStringList items; ///< folders to open, files to show in their folder
        QStringList left; ///< tabs for the left panel (--left)
        QStringList right;
        bool fromTool = false; ///< "Show in Panero" in a tool's window: the file in the left panel
        QStringList marks; ///< … with these files marked
        QString token; ///< startup id or activation token, for the window to come to the front
        bool background = false; ///< the bus started Panero for a cloud drive: nothing to show

        /// Nothing but "Panero, please"
        bool isPlain() const { return items.isEmpty() && left.isEmpty() && right.isEmpty() && !fromTool && !background; }
        QVariantMap toMap() const;
        static Launch fromMap(const QVariantMap &map);
    };
    using Handler = std::function<void(const Launch &)>;

    static QString busName();

    /// Takes the name. False when a main window has it already (or, on Linux, there is no bus).
    static bool claim();
    /// Gives @p launch to the main window that has the name. False: it did not take it.
    static bool handOver(const Launch &launch);
    /// The same without waiting here; @p done runs on the main thread.
    static void handOver(const Launch &launch, QObject *context, const std::function<void(bool)> &done);
    /// This process shows a window although there is another one: next in the queue.
    static void join();
    /// The main window is there: @p handler (on the main thread) shows what waited and what comes.
    static void ready(const Handler &handler);
    /// The window is closing: new starts are no longer taken.
    static void leave();

    /// The user sees the main window of this process, or its button in the taskbar.
    static void setSeen(bool seen);
    /// The main window of this process is at @p rect now.
    static void setWindowRect(const QRect &rect);
    /// Where the window of this process opens when another one is there; not valid when it is the only one.
    static QRect besideOther();
    /// The place of the window opened as number @p nth (1, 2, …) after the one at @p window.
    static QRect besideWindow(const QRect &window, int nth);

public Q_SLOTS:
    Q_SCRIPTABLE bool open(const QVariantMap &launch);
    Q_SCRIPTABLE QRect placeForAnother();

private:
    PaneroInstance() = default;
    static PaneroInstance *self();
    static bool request(bool queue);

    QMutex m_mutex;
    Handler m_handler;
    QList<Launch> m_waiting;
    QRect m_window;
    int m_others = 0; ///< windows that asked for a place
    bool m_seen = false;
    QElapsedTimer m_seenSince;
    bool m_leaving = false;
    bool m_first = true; ///< no other main window was there at the start
};

#endif // PANEROINSTANCE_H
