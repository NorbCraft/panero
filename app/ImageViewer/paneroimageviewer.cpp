/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewer.h"
#include "paneroimagecanvas.h"
#include "paneroimageinfo.h"
#include "paneroeditorpanel.h"
#include "panerothumbstrip.h"
#include "paneroviewertoolbar.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QCloseEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOptionButton>
#include <QTimer>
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

QIcon markIcon(const QWidget *widget)
{
    QIcon result;
    for (bool checked : {false, true}) {
        for (int size : {16, 22, 32, 44, 64}) {
            QPixmap icon(size, size);
            icon.fill(Qt::transparent);
            QPainter painter(&icon);
            painter.scale(size / 20.0, size / 20.0);
            QStyleOptionButton box;
            box.initFrom(widget);
            box.rect = QRect(2, 2, 16, 16);
            box.state = QStyle::State_Enabled | (checked ? QStyle::State_On : QStyle::State_Off);
            widget->style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &box, &painter, widget);
            result.addPixmap(icon, QIcon::Normal, checked ? QIcon::On : QIcon::Off);
        }
    }
    return result;
}

QIcon fitIcon(const QWidget *widget)
{
    QIcon result;
    for (int size : {16, 22, 32, 44, 64}) {
        QPixmap icon(size, size);
        icon.fill(Qt::transparent);
        QPainter painter(&icon);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(size / 24.0, size / 24.0);
        painter.setPen(QPen(widget->palette().color(QPalette::WindowText), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawRoundedRect(QRectF(2.5, 5, 19, 14), 2, 2);
        painter.drawPolyline(QPolygonF({QPointF(5.5, 15), QPointF(9, 11), QPointF(12, 14), QPointF(15, 10), QPointF(18.5, 15)}));
        result.addPixmap(icon);
    }
    return result;
}
}

bool PaneroImageViewer::supportsPath(const QString &path)
{
    return PaneroImageDecoder::supportsPath(path);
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
    m_messagePage->installEventFilter(this);
    auto *messageLayout = new QVBoxLayout(m_messagePage);
    m_message = new QLabel(m_messagePage);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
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

    m_toolbar = new PaneroViewerToolbar(this);
    addToolBar(m_toolbar);
    auto addCommand = [this](const char *id, const char *icon, const QString &label) {
        return m_toolbar->addCommand(QLatin1String(id), QIcon::fromTheme(QLatin1String(icon)), label);
    };
    m_previous = addCommand("previous", "go-previous", i18n("Previous"));
    m_next = addCommand("next", "go-next", i18n("Next"));
    m_previous->setShortcut(QKeySequence(Qt::Key_Left));
    m_next->setShortcut(QKeySequence(Qt::Key_Right));
    m_mark = m_toolbar->addCommand(QStringLiteral("mark"), markIcon(this), i18n("Mark"));
    m_mark->setCheckable(true);
    m_mark->setShortcut(QKeySequence(Qt::Key_Insert));
    m_mark->setAutoRepeat(false);
    auto *fit = m_toolbar->addCommand(QStringLiteral("fit"), fitIcon(this), i18n("Fit"));
    fit->setToolTip(i18n("Fit image to window (0)"));
    auto *actual = addCommand("actual", "zoom-original", i18n("100%"));
    auto *fullScreen = addCommand("full-screen", "view-fullscreen", i18n("Full Screen"));
    setupEditor(layout);
    m_info = addCommand("info", "dialog-information", i18n("Info"));
    m_info->setShortcut(QKeySequence(Qt::Key_I));
    m_info->setCheckable(true);
    m_infoPane = new PaneroImageInfo(this);
    addDockWidget(Qt::RightDockWidgetArea, m_infoPane);
    m_infoPane->hide();
    m_delete = addCommand("delete", "user-trash", i18n("Delete"));
    m_delete->setShortcut(QKeySequence(Qt::Key_Delete));
    m_delete->setAutoRepeat(false);
    m_exitFullScreen = new QToolButton(this);
    m_exitFullScreen->setText(i18n("Exit Full Screen"));
    m_exitFullScreen->hide();

    auto *pageControls = new QWidget(this);
    auto *pageLayout = new QHBoxLayout(pageControls);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    m_previousPage = new QToolButton(pageControls);
    m_previousPage->setIcon(QIcon::fromTheme(QStringLiteral("go-previous")));
    m_previousPage->setAccessibleName(i18n("Previous page"));
    m_previousPage->setToolTip(m_previousPage->accessibleName());
    m_previousPage->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp));
    m_pageLabel = new QLabel(pageControls);
    m_nextPage = new QToolButton(pageControls);
    m_nextPage->setIcon(QIcon::fromTheme(QStringLiteral("go-next")));
    m_nextPage->setAccessibleName(i18n("Next page"));
    m_nextPage->setToolTip(m_nextPage->accessibleName());
    m_nextPage->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown));
    pageLayout->addWidget(m_previousPage);
    pageLayout->addWidget(m_pageLabel);
    pageLayout->addWidget(m_nextPage);
    statusBar()->addPermanentWidget(pageControls);
    m_stripToggle = new QToolButton(this);
    m_stripToggle->setAutoRaise(true);
    m_stripToggle->setCheckable(true);
    connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this), &QShortcut::activated, this, [this]() {
        if (m_stripToggle->isVisible())
            m_stripToggle->click();
    });
    statusBar()->addPermanentWidget(m_stripToggle);
    auto updateStrip = [this](bool shown) {
        m_strip->setVisible(shown && !isFullScreen());
        m_stripToggle->setText(shown ? i18n("Hide Photo Strip") : i18n("Show Photo Strip"));
    };
    m_stripToggle->setChecked(viewerSettings().readEntry("Show Thumbnails", true));
    updateStrip(m_stripToggle->isChecked());
    connect(m_stripToggle, &QToolButton::toggled, this, [updateStrip](bool shown) {
        updateStrip(shown);
        auto config = viewerSettings();
        config.writeEntry("Show Thumbnails", shown);
        config.sync();
    });
    connect(m_previousPage, &QToolButton::clicked, this, [this]() { openPhoto(m_current, m_allowSlowRead, m_page - 1); });
    connect(m_nextPage, &QToolButton::clicked, this, [this]() { openPhoto(m_current, m_allowSlowRead, m_page + 1); });
    m_animationTimer = new QTimer(this);
    m_animationTimer->setSingleShot(true);
    connect(m_animationTimer, &QTimer::timeout, this, &PaneroImageViewer::advanceAnimation);
    m_refineTimer = new QTimer(this);
    m_refineTimer->setSingleShot(true);
    m_refineTimer->setInterval(200);
    connect(m_refineTimer, &QTimer::timeout, this, &PaneroImageViewer::refinePreview);

    connect(m_previous, &QAction::triggered, this, [this]() { browse(-1); });
    connect(m_next, &QAction::triggered, this, [this]() { browse(1); });
    connect(m_mark, &QAction::triggered, this, [this]() { toggleMark(m_current); });
    connect(m_info, &QAction::toggled, this, [this](bool shown) {
        m_showInfo = shown;
        updateInfo();
        m_infoPane->setVisible(shown && !isFullScreen());
    });
    connect(m_infoPane, &QDockWidget::visibilityChanged, this, [this](bool shown) {
        if (!shown && isVisible() && !isFullScreen() && m_infoPane->isHidden())
            m_info->setChecked(false);
    });
    connect(m_delete, &QAction::triggered, this, [this]() {
        if (m_editing || m_current < 0 || !m_pendingDelete.isEmpty())
            return;
        m_pendingDelete = m_paths.at(m_current);
        updateFileActions();
        const QString path = m_pendingDelete;
        Q_EMIT deleteRequested(path);
    });
    connect(fit, &QAction::triggered, m_canvas, &PaneroImageCanvas::setFit);
    connect(actual, &QAction::triggered, m_canvas, &PaneroImageCanvas::setActualSize);
    connect(fullScreen, &QAction::triggered, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_exitFullScreen, &QToolButton::clicked, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_strip, &PaneroThumbStrip::photoChosen, this, [this](int row) {
        choosePhoto(row);
    });
    connect(m_strip, &PaneroThumbStrip::markRequested, this, &PaneroImageViewer::toggleMark);
    connect(m_canvas, &PaneroImageCanvas::browseRequested, this, [this](int step) { browse(step); });
    connect(m_canvas, &PaneroImageCanvas::closeRequested, this, &PaneroImageViewer::close);
    connect(m_canvas, &PaneroImageCanvas::zoomChanged, this, [this]() {
        updateStatus();
        if (!m_editing && !m_editSource.hasSidecar && m_animation.isEmpty() && !m_canvas->isFitted() && !m_requestedFull && m_originalSize.isValid()
            && m_loadedSize.width() < m_originalSize.width() * m_canvas->effectiveZoom() * devicePixelRatioF()) {
            m_requestedFull = true;
            m_decoder.show(m_paths.at(m_current), QSize(), {}, {}, m_allowSlowRead, m_page);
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
        else if (m_editing) {
            if (confirmLeave([this]() { endEdit(); }))
                endEdit();
        }
        else
            close();
    });
    connect(new QShortcut(QKeySequence(Qt::Key_Return), this), &QShortcut::activated, this, &PaneroImageViewer::loadRemotePhoto);
    connect(new QShortcut(QKeySequence(Qt::Key_Enter), this), &QShortcut::activated, this, &PaneroImageViewer::loadRemotePhoto);

    m_toolbar->restoreCommands();
    openPhoto(current);
}

void PaneroImageViewer::showViewer()
{
    // Qt 5 takes the Wayland app ID when it builds each native window.
    const QString previousDesktopId = QGuiApplication::desktopFileName();
    QGuiApplication::setDesktopFileName(QLatin1String(viewerDesktopId));
    winId();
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
    show();
    QGuiApplication::setDesktopFileName(previousDesktopId);
}

void PaneroImageViewer::enableShowInManager()
{
    auto *show = m_toolbar->addCommand(QStringLiteral("show-in-panero"), QIcon::fromTheme(QStringLiteral("system-file-manager")), i18n("Show in Panero"));
    show->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    m_toolbar->restoreCommands();
    connect(show, &QAction::triggered, this, [this]() {
        auto showManager = [this]() {
            endEdit();
            Q_EMIT showInManager(m_paths.at(m_current), m_marked);
        };
        if (m_current >= 0 && confirmLeave(showManager))
            showManager();
    });
}

void PaneroImageViewer::openPhoto(int row, bool allowSlowRead, int page)
{
    ++m_photoRevision;
    ++m_previewRevision;
    m_baseImage = QImage();
    m_editedPreview = QImage();
    m_editDisplaySize = QSize();
    m_haveSource = false;
    m_canEdit = false;
    m_editSource = PaneroImageSave::Source();
    m_current = row;
    m_page = page;
    m_animationTimer->stop();
    m_animation.clear();
    m_waiting = false;
    m_allowSlowRead = allowSlowRead;
    m_requestedFull = false;
    m_refining = false;
    m_refineTimer->stop();
    m_originalSize = QSize();
    m_loadedSize = QSize();
    m_pageLabel->parentWidget()->hide();
    m_canvas->clear();
    m_load->hide();
    m_message->setText(i18n("Opening image…"));
    m_pages->setCurrentWidget(m_messagePage);
    m_strip->setCurrentPhoto(row);
    updateFileActions();
    updateInfo();
    setWindowTitle(i18n("%1 — Panero Image Viewer", QFileInfo(m_paths.at(row)).fileName()));
    updateStatus();
    m_decoder.show(m_paths.at(row), previewBounds(), m_paths.value(row + 1), m_paths.value(row - 1), allowSlowRead, page);
}

QSize PaneroImageViewer::previewBounds() const
{
    // The photo area before the first layout is unknown; the window is an upper bound.
    const QSize logical = isVisible() ? m_pages->size() : size();
    return (QSizeF(logical.expandedTo(QSize(320, 240))) * devicePixelRatioF()).toSize();
}

void PaneroImageViewer::refinePreview()
{
    if (m_editing || m_editSource.hasSidecar || m_requestedFull || m_refining || !m_animation.isEmpty()
        || !m_originalSize.isValid() || m_pages->currentWidget() != m_canvas || m_current < 0 || m_current >= m_paths.size())
        return;
    const QSize bounds = previewBounds();
    // Only a clearly larger frame is worth a new decode.
    const QSize wanted = PaneroImageDecoder::previewSize(m_originalSize, bounds);
    if (wanted.width() <= m_loadedSize.width() * 1.1 && wanted.height() <= m_loadedSize.height() * 1.1)
        return;
    m_refining = true;
    m_decoder.show(m_paths.at(m_current), bounds, m_paths.value(m_current + 1), m_paths.value(m_current - 1),
                   m_allowSlowRead, m_page);
}

void PaneroImageViewer::browse(int step, bool wrap)
{
    int row = m_current + step;
    if (wrap && !m_paths.isEmpty())
        row = (row + m_paths.size()) % m_paths.size();
    if (row >= 0 && row < m_paths.size() && row != m_current)
        choosePhoto(row);
}

void PaneroImageViewer::choosePhoto(int row)
{
    if (row == m_current || row < 0 || row >= m_paths.size())
        return;
    auto next = [this, row]() {
        endEdit();
        openPhoto(row);
    };
    if (confirmLeave(next))
        next();
    else
        m_strip->setCurrentPhoto(m_current);
}

void PaneroImageViewer::display(const PaneroImageFrame &frame)
{
    if (m_requestedFull || m_refining) {
        if (!m_editing && !m_editSource.hasSidecar && frame.status == PaneroImageFrame::Status::Ready) {
            m_loadedSize = frame.image.size();
            if (m_refining)
                m_baseImage = frame.image;
            m_canvas->replaceFrame(frame.image);
        }
        m_refining = false;
        return;
    }
    if (frame.status == PaneroImageFrame::Status::Ready) {
        m_originalSize = frame.originalSize;
        m_loadedSize = frame.image.size();
        m_baseImage = frame.image;
        m_openedBytes = frame.sourceBytes;
        m_openedModified = frame.sourceModified;
        m_canEdit = frame.canEdit;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image viewer decoded %s %dx%d", qPrintable(QFileInfo(m_paths.at(m_current)).suffix()),
                  m_originalSize.width(), m_originalSize.height());
        updateFileActions();
        updateInfo();
        m_pageLabel->parentWidget()->setVisible(frame.pageCount > 1);
        m_pageLabel->setText(i18n("Page %1 of %2", m_page + 1, frame.pageCount));
        m_previousPage->setEnabled(m_page > 0);
        m_nextPage->setEnabled(m_page + 1 < frame.pageCount);
        m_pages->setCurrentWidget(m_canvas);
        m_animation = frame.animation;
        m_animationFrame = 0;
        m_loopsLeft = frame.loops;
        m_canvas->setImage(m_animation.isEmpty() ? frame.image : m_animation.first().first, frame.originalSize);
        if (!m_animation.isEmpty())
            m_animationTimer->start(m_animation.first().second);
        if (m_canEdit && PaneroImageSave::isRaw(m_paths.at(m_current)))
            inspectSource();
        m_canvas->setFocus();
        return;
    }

    m_waiting = frame.status == PaneroImageFrame::Status::NeedsExplicitLoad;
    m_load->setVisible(m_waiting);
    m_message->setText(m_waiting ? i18n("Press Enter or click Load image to read this remote photo.") : frame.error);
}

void PaneroImageViewer::advanceAnimation()
{
    if (m_animation.isEmpty())
        return;
    ++m_animationFrame;
    if (m_animationFrame == m_animation.size()) {
        if (m_loopsLeft == 0)
            return;
        if (m_loopsLeft > 0)
            --m_loopsLeft;
        m_animationFrame = 0;
    }
    const auto &frame = m_animation.at(m_animationFrame);
    m_canvas->replaceFrame(frame.first);
    m_animationTimer->start(frame.second);
}

bool PaneroImageViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (editorKeyEvent(event))
        return true;
    if (watched == m_beforeButton && event->type() == QEvent::UngrabMouse)
        setBefore(false);
    if (watched == m_messagePage && m_waiting && event->type() == QEvent::MouseButtonRelease
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        loadRemotePhoto();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void PaneroImageViewer::updateStatus()
{
    if (m_current < 0)
        return;
    const QString name = QFileInfo(m_paths.at(m_current)).fileName();
    const QString marks = i18n("%1 marked", m_marked.size());
    if (!m_originalSize.isValid()) {
        statusBar()->showMessage(i18n("%1 · %2 of %3 · %4", name, m_current + 1, m_paths.size(), marks));
        return;
    }
    statusBar()->showMessage(i18n("%1 · %2 × %3 · %4 of %5 · %6% · %7",
        name, m_originalSize.width(), m_originalSize.height(), m_current + 1, m_paths.size(),
        qRound(m_canvas->effectiveZoom() * 100), marks));
}

void PaneroImageViewer::setMarkedPhotos(const QSet<QString> &marks)
{
    m_marked.clear();
    for (const QString &path : qAsConst(m_paths)) {
        if (marks.contains(path))
            m_marked.insert(path);
    }
    m_strip->setMarks(m_marked);
    updateFileActions();
    updateStatus();
}

void PaneroImageViewer::toggleMark(int row)
{
    if (row < 0 || row >= m_paths.size())
        return;
    const QString path = m_paths.at(row);
    const bool marked = !m_marked.remove(path);
    if (marked)
        m_marked.insert(path);
    m_strip->setMarks(m_marked);
    updateFileActions();
    updateStatus();
    Q_EMIT markChanged(path, marked);
}

void PaneroImageViewer::updateFileActions()
{
    m_previous->setEnabled(m_current > 0);
    m_next->setEnabled(m_current >= 0 && m_current < m_paths.size() - 1);
    m_mark->setEnabled(m_current >= 0);
    m_mark->setChecked(m_current >= 0 && m_marked.contains(m_paths.at(m_current)));
    m_delete->setEnabled(!m_editing && m_current >= 0 && m_pendingDelete.isEmpty());
    m_info->setEnabled(m_showInfo || (m_current >= 0 && m_originalSize.isValid()));
    const bool editable = m_canEdit && !m_saving && m_pendingDelete.isEmpty() &&
        (m_haveSource || !PaneroImageSave::isRaw(m_paths.value(m_current)));
    for (auto *action : {m_edit, m_crop, m_rotateLeft, m_rotateRight})
        action->setEnabled(editable);
    m_view->setEnabled(m_editing && !m_saving);
}

void PaneroImageViewer::updateInfo()
{
    if (m_showInfo && m_current >= 0 && m_originalSize.isValid())
        m_infoPane->setPhoto(m_paths.at(m_current), m_allowSlowRead);
    else
        m_infoPane->setPhoto({}, false);
}

void PaneroImageViewer::finishDelete(const QString &path, bool removed)
{
    if (m_pendingDelete != path)
        return;
    m_pendingDelete.clear();
    const int row = m_paths.indexOf(path);
    if (!removed || row < 0) {
        updateFileActions();
        return;
    }
    m_paths.removeAt(row);
    m_marked.remove(path);
    if (m_paths.isEmpty()) {
        m_current = -1;
        close();
        return;
    }
    m_strip->setPhotos(m_paths);
    m_strip->setMarks(m_marked);
    if (row == m_current)
        openPhoto(qMin(row, m_paths.size() - 1));
    else {
        if (row < m_current)
            --m_current;
        m_strip->setCurrentPhoto(m_current);
        updateFileActions();
        updateStatus();
    }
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
        m_editBar->setVisible(m_editing);
        m_editorDock->setVisible(m_editing);
        m_strip->setVisible(m_stripToggle->isChecked());
        m_infoPane->setVisible(m_showInfo);
        statusBar()->show();
        m_exitFullScreen->hide();
    } else {
        showFullScreen();
        m_toolbar->hide();
        m_editBar->hide();
        m_editorDock->hide();
        m_strip->hide();
        m_infoPane->hide();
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
    if (m_refineTimer)
        m_refineTimer->start();
    if (m_exitFullScreen && m_exitFullScreen->isVisible())
        positionExitControl();
}

void PaneroImageViewer::closeEvent(QCloseEvent *event)
{
    if (!confirmLeave([this]() { close(); })) {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
    if (event->isAccepted())
        Q_EMIT finished(m_paths, m_current);
}
