/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewer.h"
#include "paneroimagecanvas.h"
#include "panerothumbstrip.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QCloseEvent>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QLabel>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#ifdef PANERO_HAVE_VIEWER_XCB
#include <xcb/xcb.h>
#include <cstdlib>
#endif

namespace
{
const char viewerDesktopId[] = "io.github.norbcraft.panero.imageviewer";

KConfigGroup viewerSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), "Image Viewer");
}
}

bool PaneroImageViewer::supportsPath(const QString &path)
{
    static const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    return formats.contains(QFileInfo(path).suffix().toLower().toLatin1());
}

PaneroImageViewer::PaneroImageViewer(const QStringList &paths, int current)
    : m_paths(paths)
    , m_current(current)
{
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1000, 740);
    setWindowIcon(QIcon::fromTheme(QLatin1String(viewerDesktopId)));
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    m_pages = new QStackedWidget(central);
    m_canvas = new PaneroImageCanvas(m_pages, PaneroImageCanvas::WheelMode::Browse);
    m_messagePage = new QWidget(m_pages);
    auto *messageLayout = new QVBoxLayout(m_messagePage);
    m_message = new QLabel(m_messagePage);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_load = new QToolButton(m_messagePage);
    m_load->setText(i18n("Load image"));
    messageLayout->addStretch();
    messageLayout->addWidget(m_message);
    messageLayout->addWidget(m_load, 0, Qt::AlignHCenter);
    messageLayout->addStretch();
    m_pages->addWidget(m_canvas);
    m_pages->addWidget(m_messagePage);
    layout->addWidget(m_pages, 1);
    m_strip = new PaneroThumbStrip(m_paths, central);
    layout->addWidget(m_strip);
    setCentralWidget(central);

    m_toolbar = addToolBar(i18n("Image Viewer"));
    m_toolbar->setMovable(false);
    m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_previous = m_toolbar->addAction(QIcon::fromTheme(QStringLiteral("go-previous")), i18n("Previous"));
    m_next = m_toolbar->addAction(QIcon::fromTheme(QStringLiteral("go-next")), i18n("Next"));
    m_previous->setShortcut(QKeySequence(Qt::Key_Left));
    m_next->setShortcut(QKeySequence(Qt::Key_Right));
    m_toolbar->addSeparator();
    m_thumbnails = m_toolbar->addAction(QIcon::fromTheme(QStringLiteral("view-preview")), i18n("Thumbnails"));
    m_thumbnails->setCheckable(true);
    m_thumbnails->setChecked(viewerSettings().readEntry("Show Thumbnails", true));
    m_strip->setVisible(m_thumbnails->isChecked());
    m_toolbar->addSeparator();
    auto *fit = m_toolbar->addAction(QIcon::fromTheme(QStringLiteral("zoom-fit-best")), i18n("Fit"));
    auto *actual = m_toolbar->addAction(QIcon::fromTheme(QStringLiteral("zoom-original")), i18n("100%"));
    auto *fullScreen = m_toolbar->addAction(QIcon::fromTheme(QStringLiteral("view-fullscreen")), i18n("Full Screen"));
    m_exitFullScreen = new QToolButton(this);
    m_exitFullScreen->setText(i18n("Exit Full Screen"));
    m_exitFullScreen->hide();

    connect(m_previous, &QAction::triggered, this, [this]() { browse(-1); });
    connect(m_next, &QAction::triggered, this, [this]() { browse(1); });
    connect(m_thumbnails, &QAction::toggled, this, [this](bool shown) {
        m_strip->setVisible(shown && !isFullScreen());
        KConfigGroup settings = viewerSettings();
        settings.writeEntry("Show Thumbnails", shown);
        settings.sync();
    });
    connect(fit, &QAction::triggered, m_canvas, &PaneroImageCanvas::setFit);
    connect(actual, &QAction::triggered, m_canvas, &PaneroImageCanvas::setActualSize);
    connect(fullScreen, &QAction::triggered, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_exitFullScreen, &QToolButton::clicked, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_strip, &PaneroThumbStrip::photoChosen, this, [this](int row) {
        if (row != m_current)
            openPhoto(row);
    });
    connect(m_canvas, &PaneroImageCanvas::browseRequested, this, [this](int step) { browse(step); });
    connect(m_canvas, &PaneroImageCanvas::closeRequested, this, &PaneroImageViewer::close);
    connect(m_canvas, &PaneroImageCanvas::zoomChanged, this, [this]() {
        updateStatus();
        if (!m_canvas->isFitted() && !m_requestedFull && m_originalSize.isValid()
            && m_loadedSize.width() < m_originalSize.width() * m_canvas->effectiveZoom()) {
            m_requestedFull = true;
            m_decoder.show(m_paths.at(m_current), QSize(), QString(), QString(), m_allowSlowRead);
        }
    });
    connect(m_load, &QToolButton::clicked, this, &PaneroImageViewer::loadRemotePhoto);
    connect(&m_decoder, &PaneroImageDecoder::frameReady, this, [this](const QString &, const PaneroImageFrame &frame) {
        display(frame);
    });
    connect(new QShortcut(QKeySequence(Qt::Key_Space), this), &QShortcut::activated, this, [this]() { browse(1, true); });
    connect(new QShortcut(QKeySequence(Qt::Key_Backspace), this), &QShortcut::activated, this, [this]() { browse(-1, true); });
    connect(new QShortcut(QKeySequence(Qt::Key_F11), this), &QShortcut::activated, this, &PaneroImageViewer::toggleFullScreen);
    connect(new QShortcut(QKeySequence(Qt::Key_Escape), this), &QShortcut::activated, this, [this]() {
        if (isFullScreen())
            toggleFullScreen();
        else
            close();
    });
    connect(new QShortcut(QKeySequence(Qt::Key_Return), this), &QShortcut::activated, this, &PaneroImageViewer::loadRemotePhoto);
    connect(new QShortcut(QKeySequence(Qt::Key_Enter), this), &QShortcut::activated, this, &PaneroImageViewer::loadRemotePhoto);

    openPhoto(current);
}

void PaneroImageViewer::showViewer()
{
    // Qt 5 takes the Wayland app ID when it builds each native window.
    const QString previousDesktopId = QGuiApplication::desktopFileName();
    QGuiApplication::setDesktopFileName(QLatin1String(viewerDesktopId));
    winId();
    show();
    QGuiApplication::setDesktopFileName(previousDesktopId);
#ifdef PANERO_HAVE_VIEWER_XCB
    if (QGuiApplication::platformName() == QLatin1String("xcb")) {
        QGuiApplication::sync();
        xcb_connection_t *connection = xcb_connect(nullptr, nullptr);
        if (!xcb_connection_has_error(connection)) {
            const QByteArray desktopId(viewerDesktopId);
            QByteArray windowClass = desktopId;
            windowClass.append(char(0));
            windowClass.append(desktopId);
            windowClass.append(char(0));
            const auto request = xcb_change_property_checked(connection, XCB_PROP_MODE_REPLACE,
                static_cast<xcb_window_t>(winId()), XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8,
                static_cast<uint32_t>(windowClass.size()), windowClass.constData());
            if (xcb_generic_error_t *error = xcb_request_check(connection, request)) {
                qWarning("Could not set the image viewer window class (XCB error %u).", unsigned(error->error_code));
                std::free(error);
            }
        }
        xcb_disconnect(connection);
    }
#endif
}

void PaneroImageViewer::openPhoto(int row, bool allowSlowRead)
{
    m_current = row;
    m_waiting = false;
    m_allowSlowRead = allowSlowRead;
    m_requestedFull = false;
    m_originalSize = QSize();
    m_loadedSize = QSize();
    m_canvas->clear();
    m_load->hide();
    m_message->setText(i18n("Opening image…"));
    m_pages->setCurrentWidget(m_messagePage);
    m_strip->setCurrentPhoto(row);
    m_previous->setEnabled(row > 0);
    m_next->setEnabled(row < m_paths.size() - 1);
    setWindowTitle(i18n("%1 — Panero Image Viewer", QFileInfo(m_paths.at(row)).fileName()));
    updateStatus();
    m_decoder.show(m_paths.at(row), size(), m_paths.value(row + 1), m_paths.value(row - 1), allowSlowRead);
}

void PaneroImageViewer::browse(int step, bool wrap)
{
    int row = m_current + step;
    if (wrap)
        row = (row + m_paths.size()) % m_paths.size();
    if (row >= 0 && row < m_paths.size() && row != m_current)
        openPhoto(row);
}

void PaneroImageViewer::display(const PaneroImageFrame &frame)
{
    if (m_requestedFull) {
        if (frame.status == PaneroImageFrame::Status::Ready) {
            m_loadedSize = frame.image.size();
            m_canvas->replaceFrame(frame.image);
        }
        return;
    }
    if (frame.status == PaneroImageFrame::Status::Ready) {
        m_originalSize = frame.originalSize;
        m_loadedSize = frame.image.size();
        m_pages->setCurrentWidget(m_canvas);
        m_canvas->setImage(frame.image, frame.originalSize);
        m_canvas->setFocus();
        return;
    }

    m_waiting = frame.status == PaneroImageFrame::Status::NeedsExplicitLoad;
    m_load->setVisible(m_waiting);
    m_message->setText(m_waiting ? i18n("Press Enter or click Load image to read this remote photo.") : frame.error);
}

void PaneroImageViewer::updateStatus()
{
    const QString name = QFileInfo(m_paths.at(m_current)).fileName();
    if (!m_originalSize.isValid()) {
        statusBar()->showMessage(i18n("%1 · %2 of %3", name, m_current + 1, m_paths.size()));
        return;
    }
    statusBar()->showMessage(i18n("%1 · %2 × %3 · %4 of %5 · %6%",
        name, m_originalSize.width(), m_originalSize.height(), m_current + 1, m_paths.size(),
        qRound(m_canvas->effectiveZoom() * 100)));
}

void PaneroImageViewer::loadRemotePhoto()
{
    if (m_waiting)
        openPhoto(m_current, true);
}

void PaneroImageViewer::toggleFullScreen()
{
    if (isFullScreen()) {
        showNormal();
        m_toolbar->show();
        m_strip->setVisible(m_thumbnails->isChecked());
        statusBar()->show();
        m_exitFullScreen->hide();
    } else {
        showFullScreen();
        m_toolbar->hide();
        m_strip->hide();
        statusBar()->hide();
        positionExitControl();
        m_exitFullScreen->show();
        m_exitFullScreen->raise();
    }
}

void PaneroImageViewer::positionExitControl()
{
    m_exitFullScreen->adjustSize();
    m_exitFullScreen->move(width() - m_exitFullScreen->width() - 12, 12);
}

void PaneroImageViewer::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_exitFullScreen && m_exitFullScreen->isVisible())
        positionExitControl();
}

void PaneroImageViewer::closeEvent(QCloseEvent *event)
{
    QMainWindow::closeEvent(event);
    if (event->isAccepted())
        Q_EMIT finished(m_paths, m_current);
}
