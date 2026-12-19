/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromediasurface.h"
#include "panerompv.h"

#include <QImage>
#include <QMutex>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QPainter>
#include <QThread>
#include <QTransform>
#include <QWaitCondition>

#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_gl.h>

#include <atomic>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// OpenGL drawn by the processor (llvmpipe and the like: virtual machines, no
/// driver): drawing in memory is faster there. Asked once, with a small context.
bool softwareOpenGL()
{
    static const bool software = []() {
        QOffscreenSurface surface;
        surface.create();
        QOpenGLContext context;
        if (!context.create() || !context.makeCurrent(&surface))
            return true; // no OpenGL at all
        const QByteArray renderer = reinterpret_cast<const char *>(context.functions()->glGetString(GL_RENDERER));
        context.doneCurrent();
        const bool slow = renderer.contains("llvmpipe") || renderer.contains("softpipe") || renderer.contains("swrast");
        if (tracing())
            qInfo("ui: player opengl renderer %s%s", renderer.constData(), slow ? " (software: drawing in memory)" : "");
        return slow;
    }();
    return software;
}

void *glProcAddress(void *, const char *name)
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    return context ? reinterpret_cast<void *>(context->getProcAddress(QByteArray(name))) : nullptr;
}

/// The Player window's surface: libmpv draws with OpenGL into the widget's framebuffer.
class GlSurface : public QOpenGLWidget
{
public:
    GlSurface(PaneroMpv *player, QWidget *parent)
        : QOpenGLWidget(parent)
        , m_player(player)
    {
        setObjectName(QStringLiteral("playerSurface"));
        setAttribute(Qt::WA_OpaquePaintEvent);
        // libmpv times the next frames better when it knows when one was shown
        connect(this, &QOpenGLWidget::frameSwapped, this, [this]() {
            if (m_context)
                mpv_render_context_report_swap(m_context);
        });
    }

    ~GlSurface() override
    {
        makeCurrent();
        release();
        doneCurrent();
    }

protected:
    void initializeGL() override
    {
        release();
        if (!m_player->isValid())
            return;
        mpv_opengl_init_params gl{&glProcAddress, nullptr};
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        if (mpv_render_context_create(&m_context, m_player->handle(), params) < 0) {
            qWarning("Panero Player: libmpv cannot draw with OpenGL here");
            m_context = nullptr;
            return;
        }
        mpv_render_context_set_update_callback(m_context, &GlSurface::frameWaiting, this);
        // a new top-level window gives the widget a new context: draw again there
        connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, [this]() {
            makeCurrent();
            release();
            doneCurrent();
        }, Qt::DirectConnection);
        if (tracing())
            qInfo("ui: player surface opengl");
        m_player->setSurfaceReady(true);
    }

    void paintGL() override
    {
        if (!m_context) {
            QOpenGLContext::currentContext()->functions()->glClearColor(0, 0, 0, 1);
            QOpenGLContext::currentContext()->functions()->glClear(GL_COLOR_BUFFER_BIT);
            return;
        }
        const qreal ratio = devicePixelRatioF();
        mpv_opengl_fbo fbo{int(defaultFramebufferObject()), qRound(width() * ratio), qRound(height() * ratio), 0};
        int flip = 1;
        int wait = 0; // the GUI thread never waits for a frame's time: Qt shows it at the next refresh
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &wait},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        if (mpv_render_context_render(m_context, params) >= 0 && m_newFrame)
            m_player->frameShown();
        m_newFrame = false;
    }

private:
    static void frameWaiting(void *context)
    {
        // on one of mpv's threads
        auto *self = static_cast<GlSurface *>(context);
        if (!self->m_waiting.exchange(true)) {
            QMetaObject::invokeMethod(self, [self]() {
                self->m_waiting = false;
                if (self->m_context && (mpv_render_context_update(self->m_context) & MPV_RENDER_UPDATE_FRAME)) {
                    self->m_newFrame = true;
                    self->update();
                }
            }, Qt::QueuedConnection);
        }
    }

    void release()
    {
        if (!m_context)
            return;
        m_player->setSurfaceReady(false);
        mpv_render_context_free(m_context);
        m_context = nullptr;
    }

    PaneroMpv *m_player;
    mpv_render_context *m_context = nullptr;
    std::atomic<bool> m_waiting{false};
    bool m_newFrame = false; ///< the next paint shows a new frame (statistics)
};

/// Quick View's and Photos' surface: libmpv draws into memory on a thread of
/// this surface, at the widget's size; the GUI thread only paints the image.
class MemorySurface : public QWidget
{
public:
    MemorySurface(PaneroMpv *player, QWidget *parent)
        : QWidget(parent)
        , m_player(player)
        , m_thread(this)
    {
        setObjectName(QStringLiteral("playerSurface"));
        setAttribute(Qt::WA_OpaquePaintEvent);
        if (!m_player->isValid())
            return;
        // libmpv's own advice for drawing in memory: faster scaling
        mpv_set_property_string(m_player->handle(), "sw-fast", "yes");
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        if (mpv_render_context_create(&m_context, m_player->handle(), params) < 0) {
            qWarning("Panero Player: libmpv cannot draw in memory");
            m_context = nullptr;
            return;
        }
        // libmpv cannot turn a picture in memory (a turned phone video aborted the
        // program, found on 2026-12-17): the surface turns it
        m_player->setSurfaceTurnsPicture(true);
        m_turn = m_player->pictureTurn();
        connect(m_player, &PaneroMpv::changed, this, [this]() {
            const int turn = m_player->pictureTurn();
            QMutexLocker lock(&m_lock);
            if (turn == m_turn)
                return;
            m_turn = turn;
            m_redraw = true;
            m_wake.wakeAll();
        });
        mpv_render_context_set_update_callback(m_context, &MemorySurface::frameWaiting, this);
        m_thread.start();
        if (tracing())
            qInfo("ui: player surface memory");
        m_player->setSurfaceReady(true);
    }

    ~MemorySurface() override
    {
        if (!m_context)
            return;
        m_player->setSurfaceReady(false);
        {
            QMutexLocker lock(&m_lock);
            m_quit = true;
            m_wake.wakeAll();
        }
        m_thread.wait();
        mpv_render_context_free(m_context);
        m_player->setSurfaceTurnsPicture(false);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        QImage image;
        bool fresh = false;
        {
            QMutexLocker lock(&m_lock);
            image = m_shown;
            fresh = m_fresh;
            m_fresh = false;
        }
        if (fresh)
            m_player->frameShown();
        if (image.isNull()) {
            painter.fillRect(rect(), Qt::black);
            return;
        }
        // the image is drawn at the widget's size; while the size changes, scaled
        const QRectF source(0, 0, image.width(), image.height());
        painter.drawImage(QRectF(rect()), image, source);
    }

    void resizeEvent(QResizeEvent *) override
    {
        QMutexLocker lock(&m_lock);
        m_size = size() * devicePixelRatioF();
        m_redraw = true; // the last frame again, at the new size
        m_wake.wakeAll();
    }

private:
    class Thread : public QThread
    {
    public:
        explicit Thread(MemorySurface *surface)
            : m_surface(surface)
        {
        }

    protected:
        void run() override
        {
            m_surface->renderLoop();
        }

    private:
        MemorySurface *m_surface;
    };

    static void frameWaiting(void *context)
    {
        // on one of mpv's threads: the render thread does the work
        auto *self = static_cast<MemorySurface *>(context);
        QMutexLocker lock(&self->m_lock);
        self->m_frameWaiting = true;
        self->m_wake.wakeAll();
    }

    void renderLoop()
    {
        QImage target;
        for (;;) {
            QSize size;
            int turn = 0;
            bool redraw = false;
            {
                QMutexLocker lock(&m_lock);
                while (!m_quit && !m_frameWaiting && !m_redraw)
                    m_wake.wait(&m_lock);
                if (m_quit)
                    return;
                m_frameWaiting = false;
                redraw = m_redraw;
                m_redraw = false;
                size = m_size;
                turn = m_turn;
            }
            const bool frame = mpv_render_context_update(m_context) & MPV_RENDER_UPDATE_FRAME;
            if ((!frame && !redraw) || size.isEmpty())
                continue;
            // a picture turned sideways is drawn into the turned size, then turned
            const QSize drawn = (turn == 90 || turn == 270) ? size.transposed() : size;
            // a stride of a multiple of 64 bytes: libmpv's fast path
            const int width = (drawn.width() + 15) / 16 * 16;
            if (target.size() != QSize(width, drawn.height()))
                target = QImage(width, drawn.height(), QImage::Format_RGB32);
            int dimensions[2] = {drawn.width(), drawn.height()};
            size_t stride = size_t(target.bytesPerLine());
            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_SW_SIZE, dimensions},
                {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char *>(PaneroMpv::frameFormat())},
                {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                {MPV_RENDER_PARAM_SW_POINTER, target.bits()},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };
            if (mpv_render_context_render(m_context, params) < 0)
                continue;
            // the padding byte made opaque: Qt reads it as alpha (PaneroMpv::opaqueFrame)
            QImage shown = PaneroMpv::opaqueFrame(target.constBits(), drawn, target.bytesPerLine());
            if (turn)
                shown = shown.transformed(QTransform().rotate(turn));
            {
                QMutexLocker lock(&m_lock);
                m_shown = shown;
                m_fresh = m_fresh || frame;
            }
            QMetaObject::invokeMethod(this, [this]() {
                update();
            }, Qt::QueuedConnection);
        }
    }

    PaneroMpv *m_player;
    mpv_render_context *m_context = nullptr;
    Thread m_thread;
    QMutex m_lock;
    QWaitCondition m_wake;
    bool m_quit = false;
    bool m_frameWaiting = false;
    bool m_redraw = false;
    QSize m_size;
    int m_turn = 0; ///< the file's turn, applied here (libmpv does not turn in memory)
    QImage m_shown;
    bool m_fresh = false; ///< m_shown is a new frame, not painted yet (statistics)
};
}

QWidget *PaneroMediaSurface::create(PaneroMpv *player, Kind kind, QWidget *parent)
{
    const QString wanted = qEnvironmentVariable("PANERO_PLAYER_RENDER");
    if (kind == Kind::OpenGL && wanted != QLatin1String("memory") && (wanted == QLatin1String("opengl") || !softwareOpenGL()))
        return new GlSurface(player, parent);
    return new MemorySurface(player, parent);
}
