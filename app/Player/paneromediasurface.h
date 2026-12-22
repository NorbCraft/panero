/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMEDIASURFACE_H
#define PANEROMEDIASURFACE_H

class PaneroMpv;
class QWidget;

/**
 * Where a PaneroMpv draws its picture (Panero Player, Phase 27):
 * - OpenGL, for the Player's window: libmpv scales and converts on the
 *   graphics card (QOpenGLWidget, libmpv's render API); on Wayland into a
 *   framebuffer of its own, read back and painted, as Qt 5 shows no
 *   QOpenGLWidget in full screen there;
 * - Memory, for the small views in the program's windows (Quick View,
 *   Photos): libmpv draws into an image on a thread of its own and the
 *   widget paints it, so no OpenGL surface enters Panero's main window and
 *   the GUI thread never waits for a frame.
 * A surface must be deleted before its player.
 */
namespace PaneroMediaSurface
{
enum class Kind { OpenGL, Memory };

/// The surface for @p player. OpenGL becomes Memory where OpenGL is drawn by
/// the processor (llvmpipe: virtual machines, no driver), where it is slower;
/// PANERO_PLAYER_RENDER=memory or =opengl decides instead (tests); =widget
/// keeps the QOpenGLWidget on Wayland too.
QWidget *create(PaneroMpv *player, Kind kind, QWidget *parent);
}

#endif // PANEROMEDIASURFACE_H
