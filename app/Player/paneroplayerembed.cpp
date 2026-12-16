/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroplayerembed.h"

#include "paneromediaprobe.h"
#include "paneromediasurface.h"
#include "panerompv.h"

#include <QVBoxLayout>

PaneroPlayerEmbed::PaneroPlayerEmbed(QWidget *parent)
    : QWidget(parent)
    , m_player(new PaneroMpv(this))
{
    setObjectName(QStringLiteral("mediaView"));
    m_surface = PaneroMediaSurface::create(m_player, PaneroMediaSurface::Kind::Memory, this);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_surface);
    QObject::connect(m_player, &PaneroMpv::changed, this, [this]() {
        if (m_listener)
            m_listener();
    });
}

PaneroPlayerEmbed::~PaneroPlayerEmbed()
{
    // the surface frees its render context before libmpv ends
    m_listener = nullptr;
    delete m_surface;
    delete m_player;
}

void PaneroPlayerEmbed::open(const QString &path, qint64 start, bool play)
{
    m_player->load(path, start, play);
}

void PaneroPlayerEmbed::close()
{
    m_player->stop();
}

void PaneroPlayerEmbed::setPaused(bool paused)
{
    m_player->setPaused(paused);
}

void PaneroPlayerEmbed::seek(qint64 position, bool exact)
{
    m_player->seek(position, exact || m_player->state().paused);
}

void PaneroPlayerEmbed::setMuted(bool muted)
{
    m_player->setMuted(muted);
}

PaneroMediaView::State PaneroPlayerEmbed::state() const
{
    return m_player->state();
}

void PaneroPlayerEmbed::setListener(const std::function<void()> &changed)
{
    m_listener = changed;
}

PaneroMediaView *PaneroPlayerProvider::createView(QWidget *parent) const
{
    return new PaneroPlayerEmbed(parent);
}

PaneroMediaProvider::Probe PaneroPlayerProvider::probe(const QString &path, int frameSide) const
{
    return PaneroMediaProbe::probe(path, frameSide);
}
