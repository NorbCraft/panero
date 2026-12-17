/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLS_H
#define PANEROTOOLS_H

#include <QHash>
#include <QObject>
#include <QStringList>

#include <functional>

class PaneroMediaProvider;
class PaneroPageRenderer;
class PaneroToolPlugin;
class PaneroToolHost;
class QPluginLoader;

/**
 * The tool service (D-055, dev/ARCHITECTURE.md section 7): opens files in one of
 * Panero's tools by name, for the command line (`panero --tool pdf FILE`), for D-Bus
 * (`/Tools`, interface io.github.norbcraft.panero.Tools, so a running Panero takes over)
 * and for Panero itself.
 *
 * Tools:
 * - photos: built in (the image viewer); main() sets its handler;
 * - pdf, player, text: plugins panero_pdf, panero_player, panero_text, loaded the first
 *   time they are used (they come in phases 26, 27 and 31);
 * - test: a small development plugin (panero_test) for the tests; never packaged.
 *
 * A plugin is found in "tools/" below any of the application's library paths (Panero's
 * private plugin folder, or PANERO_PLUGIN_DIR in tests).
 */
class PaneroTools : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", PANERO_APP_ID ".Tools")
public:
    using Handler = std::function<bool(const QStringList &paths, const QString &position, const QString &activationToken)>;

    static PaneroTools *self();

    /// Every tool Panero knows, available or not ("photos", "pdf", "player", "text", "test").
    static QStringList known();
    /// "Panero PDF" for "pdf".
    static QString displayName(const QString &tool);

    /// The handler of a tool that is built into the program (photos).
    void setBuiltin(const QString &tool, const Handler &handler);
    /// Panero's Undo and Activity for the plugins (main.cpp sets the program's).
    void setHost(PaneroToolHost *host) { m_host = host; }
    /// The same for the program's own tools (Photos): none in tests without the program.
    PaneroToolHost *host() const { return m_host; }

    /// True when no tool has a window open (built-in tools count themselves).
    bool isIdle() const;

    /// Why the last open() failed, for the command line; empty after a success.
    QString lastError() const { return m_lastError; }
    /// The page renderer of @p tool for Quick View (loads the plugin; GUI thread), or none.
    const PaneroPageRenderer *pageRenderer(const QString &tool);
    /// The media of @p tool (Panero Player) for Quick View and Photos (loads the plugin; GUI thread), or none.
    const PaneroMediaProvider *mediaProvider(const QString &tool);

public Q_SLOTS:
    /// Opens @p urls (local paths or file: URLs; none for the tool's start page) in
    /// @p tool at @p position (a page or a time; empty for the start). @p activationToken
    /// lets the window come to the front (the launch's Wayland token or X11 startup id).
    Q_SCRIPTABLE bool open(const QString &tool, const QStringList &urls, const QString &position, const QString &activationToken);
    /// The tools that can be opened in this installation.
    Q_SCRIPTABLE QStringList available() const;
    /// The plugins loaded so far (tests: nothing is loaded before its first use).
    Q_SCRIPTABLE QStringList loaded() const;

Q_SIGNALS:
    /// The last window of the plugin tools closed.
    void idle();

private:
    explicit PaneroTools(QObject *parent = nullptr);
    QString pluginFile(const QString &tool) const;
    PaneroToolPlugin *plugin(const QString &tool);

    QHash<QString, Handler> m_builtins;
    PaneroToolHost *m_host = nullptr;
    QHash<QString, QPluginLoader *> m_loaders;
    QString m_lastError;
};

#endif // PANEROTOOLS_H
