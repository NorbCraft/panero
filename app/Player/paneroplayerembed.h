/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPLAYEREMBED_H
#define PANEROPLAYEREMBED_H

#include "../Tools/paneromediaview.h"

#include <QWidget>

class PaneroMpv;

/**
 * A small player in the program's windows (Quick View, Photos; TOOLS-SPEC
 * §3.3, §3.4): libmpv drawing in memory (paneromediasurface.h), so no
 * OpenGL surface enters Panero's main window. The program reaches it
 * through PaneroMediaView only.
 */
class PaneroPlayerEmbed : public QWidget, public PaneroMediaView
{
public:
    explicit PaneroPlayerEmbed(QWidget *parent);
    ~PaneroPlayerEmbed() override;

    QWidget *widget() override
    {
        return this;
    }
    void open(const QString &path, qint64 start, bool play) override;
    void close() override;
    void setPaused(bool paused) override;
    void seek(qint64 position, bool exact) override;
    void setMuted(bool muted) override;
    State state() const override;
    void setListener(const std::function<void()> &changed) override;

private:
    PaneroMpv *m_player;
    QWidget *m_surface;
    std::function<void()> m_listener;
};

/// What the plugin offers the program (PaneroToolPlugin::mediaProvider()).
class PaneroPlayerProvider : public PaneroMediaProvider
{
public:
    PaneroMediaView *createView(QWidget *parent) const override;
    Probe probe(const QString &path, int frameSide) const override;
};

#endif // PANEROPLAYEREMBED_H
