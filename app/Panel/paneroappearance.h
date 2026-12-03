/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROAPPEARANCE_H
#define PANEROAPPEARANCE_H

#include <QElapsedTimer>
#include <QFont>
#include <QObject>
#include <QIcon>
#include <QPalette>

class QDBusVariant;
class QStyle;
class QTimer;

/**
 * Application-wide (Panero only) look: follows the desktop's light/dark
 * preference (XDG desktop portal "org.freedesktop.appearance color-scheme",
 * as set by GNOME/Zorin, with a gsettings fallback) or a forced mode, and
 * applies the Fusion style with a Panero palette. Nothing outside Panero is
 * changed: the desktop theme and other applications are left alone.
 *
 * Settings ("Panero Appearance" group): "Theme" (0 follow system, 1 light,
 * 2 dark), "Panero Style" (true: Fusion + Panero palette, false: keep the
 * system Qt style and palette), "Font" (empty: the bundled Inter while Panero
 * style is on, "desktop": the desktop's font) and "Icon Theme" (empty: Papirus
 * when it is installed, "desktop", or a theme name such as "Win11"), D-024.
 *
 * While Panero style is on, Panero's look is kept: if a Qt platform theme
 * (qt5ct on Linux Mint, the KDE or GTK integration) replaces the style,
 * palette, font, icon theme or style sheet after Panero applied them (at
 * start or later), they are applied again; a platform theme that keeps
 * fighting is left alone after a few rounds instead of looping.
 */
class PaneroAppearance : public QObject
{
    Q_OBJECT
public:
    static PaneroAppearance *instance();

    /// Apply style, palette and icon theme according to the current settings.
    void apply();

    /// Family of the font Panero ships ("Inter"), empty when it is not installed.
    static QString bundledFontFamily();
    /// B5 look prototypes (D-047): "a" clean, "b" labels, "c" navigation in each panel;
    /// empty = the 0.4.0~dev.2 look. Chosen by PANERO_TOP until the owner picks one.
    static QString topLook();

    /// The icon theme used when none is chosen: "Papirus" when it is installed,
    /// otherwise "desktop" (the desktop's icon theme).
    static QString defaultIconTheme();

    /// Is the icon theme @p name installed (Panero's own icon folder included)?
    static bool iconThemeExists(const QString &name);

    /// Number of times the look was applied again after a platform theme changed it
    /// (for tests).
    int reapplyCount() const { return m_reapplied; }

    /// Checks at once whether a platform theme changed Panero's look and applies it
    /// again (normally runs on its own after palette/font/style/theme changes).
    Q_INVOKABLE void guard();

    /// Desktop preference: 1 = prefer dark, 2 = prefer light, 0 = unknown/no preference.
    int systemColorScheme() const { return m_systemScheme; }

    static QPalette paneroPalette(bool dark);

    /// A GNOME "symbolic" icon of the icon theme (single colour SVG) recoloured to

    /// \a color - Qt does not recolour them, so they would stay dark in dark mode.

    /// Returns a null icon when the theme has no such SVG.

    static QIcon symbolicIcon(const QString &name, const QColor &color);

signals:
    void appearanceChanged();
    /// Quick Settings were applied (sidebar sections, menus, ...)
    void settingsChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void portalSettingChanged(const QString &ns, const QString &key, const QDBusVariant &value);

private:
    PaneroAppearance();
    void readSystemScheme();
    void loadBundledFonts();
    void applyFont(bool paneroStyle);
    void applyIconTheme(bool dark);
    void applyStyleSheet(bool paneroStyle);
    void rememberApplied(bool paneroStyle);
    static bool isFusion(const QStyle *style);

    int m_systemScheme = 0;
    QString m_originalStyle;
    QString m_originalIconTheme;
    bool m_applied = false;
    bool m_fontApplied = false;
    bool m_dark = false;

    // what Panero applied last (the guard compares against it)
    bool m_guarding = false;
    bool m_inGuard = false;
    QPalette m_appliedPalette;
    QFont m_appliedFont;
    QString m_appliedIconTheme;
    QString m_appliedFallbackTheme;
    QString m_appliedSheet;
    QTimer *m_guardTimer = nullptr;
    QElapsedTimer m_guardWindow;
    int m_guardRounds = 0;
    int m_reapplied = 0;
};

#endif // PANEROAPPEARANCE_H
