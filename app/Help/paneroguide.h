/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROGUIDE_H
#define PANEROGUIDE_H

#include <KCoreAddons/KAboutData>

#include <QDesktopServices>
#include <QString>
#include <QUrl>

/**
 * Panero's user guide (USER-GUIDE.md) on GitHub. The DocBook handbook in doc/ still
 * describes Krusader and needs KDE's help viewer, which GNOME-based desktops do not
 * have, so Help › User Guide and the Help buttons open this instead (UX-9, D-045 B17).
 */
namespace PaneroGuide
{
/// @p section is the anchor of a heading, e.g. "quick-settings-and-settings"
inline QUrl url(const QString &section = QString())
{
    // the homepage is PANERO_HOMEPAGE, set in main.cpp's KAboutData
    QString home = KAboutData::applicationData().homepage();
    if (home.isEmpty())
        home = QStringLiteral("https://github.com/NorbCraft/panero");
    QUrl guide(home + QStringLiteral("/blob/main/USER-GUIDE.md"));
    if (!section.isEmpty())
        guide.setFragment(section);
    return guide;
}

inline bool open(const QString &section = QString())
{
    return QDesktopServices::openUrl(url(section));
}
} // namespace PaneroGuide

#endif // PANEROGUIDE_H
