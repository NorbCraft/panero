/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero Player as a tool plugin (D-055, Phase 27): loaded the first time Panero
// plays a video or an audio file (F3, "Open in Player", Quick View, `panero --tool player`).

#include "paneroplayerembed.h"
#include "paneroplayerwindow.h"

#include "../Tools/panerotoolidentity.h"
#include "../Tools/panerotoolplugin.h"

#include <QObject>
#include <QPointer>

class PaneroPlayerTool : public QObject, public PaneroToolPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PaneroToolPlugin_iid)
    Q_INTERFACES(PaneroToolPlugin)
public:
    /// One window (agent decision, Phase 27): another file plays in it. @p position
    /// is where to start in ms ("Open in Player" from Quick View continues there);
    /// empty: where the file was left, when it is long; "trim": in Trim (MED-3).
    bool open(const QStringList &paths, const QString &position) override
    {
        bool ok = false;
        const bool trim = position == QLatin1String("trim");
        const qint64 start = trim ? 0 : position.toLongLong(&ok);
        ok = ok || trim;
        if (!m_window) {
            m_window = new PaneroPlayerWindow;
            // destroyed() comes before the QPointer is cleared: windowCount() must already be 0
            connect(m_window.data(), &QObject::destroyed, this, [this]() {
                m_window = nullptr;
                Q_EMIT idle();
            });
            PaneroToolIdentity::show(m_window, QStringLiteral("player"));
        } else {
            m_window->show();
            m_window->raise();
            m_window->activateWindow();
        }
        if (!paths.isEmpty() || m_window->currentPath().isEmpty())
            m_window->openFiles(paths, ok ? qMax<qint64>(0, start) : -1, trim);
        return true;
    }

    const PaneroMediaProvider *mediaProvider() const override
    {
        return &m_provider;
    }

    void setHost(PaneroToolHost *host) override
    {
        PaneroPlayerWindow::setHost(host);
    }

    int windowCount() const override
    {
        return m_window ? 1 : 0;
    }

Q_SIGNALS:
    void idle();

private:
    QPointer<PaneroPlayerWindow> m_window;
    PaneroPlayerProvider m_provider; ///< Quick View's and Photos' videos
};

#include "paneroplayertool.moc"
