/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROINHIBIT_H
#define PANEROINHIBIT_H

#include <QObject>
#include <QString>

/**
 * Asks the desktop not to do something while it would disturb: switch the display off while
 * a film or a slideshow runs, or end the session while there is unsaved work (GNOME then
 * names Panero and the reason in its log-out dialog, on Wayland too). The desktop portal is
 * asked first (GNOME, KDE, Flatpak), then the older services. Everything runs in the
 * background; a desktop that offers neither changes nothing.
 * Windows: the display with a power request; the log-out is stopped when Windows asks
 * (PaneroSessionEnd), which names Panero and the reason as well.
 */
class PaneroInhibit : public QObject
{
    Q_OBJECT
public:
    enum What {
        Logout = 1, ///< the portal's flags
        Idle = 8,
    };
    PaneroInhibit(What what, QObject *parent);
    ~PaneroInhibit() override;

    /// Starts (@p reason: shown by the desktop, "A slideshow is running").
    void hold(const QString &reason);
    void release();
    bool isHeld() const { return m_held; }

private:
    void ask(int generation);
    void askOlder(int generation);
    void letGo(const QString &request, uint cookie) const;
    void trace(const char *text) const;

    const What m_what;
    bool m_held = false;
    QString m_reason;
    QString m_request; ///< the portal's inhibition, closed to end it
    uint m_cookie = 0; ///< the older service's
    void *m_power = nullptr; ///< Windows' request
    int m_generation = 0; ///< an answer that comes after release() is released at once
};

#endif // PANEROINHIBIT_H
