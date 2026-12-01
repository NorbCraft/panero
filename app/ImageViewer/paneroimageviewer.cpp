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
#include <QMenu>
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

}

bool PaneroImageViewer::supportsPath(const QString &path)
{
    return PaneroImageDecoder::supportsPath(path);
}

PaneroImageViewer::PaneroImageViewer(PaneroViewerSession *session)
    : m_session(session)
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
    m_strip = new PaneroThumbStrip(m_session->paths(), central);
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
    m_toolbar->addWidgetCommand(QStringLiteral("zoom"), QIcon::fromTheme(QStringLiteral("zoom-fit-best")), i18n("Zoom"),
                                createZoomButton(m_toolbar));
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
    m_fullScreen = addCommand("full-screen", "view-fullscreen", i18n("Full Screen"));
    m_fullScreen->setShortcuts({QKeySequence(Qt::Key_F), QKeySequence(Qt::Key_F11)});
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
    // A chevron centred above the strip shows or hides it (5.5).
    m_stripHandle = new QWidget(central);
    auto *handleLayout = new QHBoxLayout(m_stripHandle);
    handleLayout->setContentsMargins(0, 0, 0, 0);
    m_stripHandle->setBackgroundRole(QPalette::Window);
    m_stripHandle->setAutoFillBackground(true);
    m_strip->viewport()->setBackgroundRole(QPalette::Window);
    m_stripToggle = new QToolButton(m_stripHandle);
    m_stripToggle->setAutoRaise(true);
    m_stripToggle->setCheckable(true);
    // Checked or not, the chevron stays flat; its direction shows the state.
    m_stripToggle->setStyleSheet(QStringLiteral("QToolButton { border: none; background: transparent; }"
                                                " QToolButton:hover { background: palette(midlight); border-radius: 4px; }"));
    m_stripToggle->setIconSize(QSize(16, 16));
    m_stripToggle->setFixedHeight(18);
    m_stripToggle->setMinimumWidth(48);
    handleLayout->addStretch();
    handleLayout->addWidget(m_stripToggle);
    handleLayout->addStretch();
    layout->insertWidget(layout->indexOf(m_strip), m_stripHandle);
    connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this), &QShortcut::activated, this, [this]() {
        if (m_stripToggle->isVisible())
            m_stripToggle->click();
    });
    auto updateStrip = [this](bool shown) {
        m_strip->setVisible(shown && !isFullScreen());
        m_stripToggle->setIcon(shown ? QIcon::fromTheme(QStringLiteral("pan-down-symbolic"), QIcon::fromTheme(QStringLiteral("go-down")))
                                     : QIcon::fromTheme(QStringLiteral("pan-up-symbolic"), QIcon::fromTheme(QStringLiteral("go-up"))));
        m_stripToggle->setToolTip(shown ? i18n("Hide photo strip (Ctrl+Shift+F)") : i18n("Show photo strip (Ctrl+Shift+F)"));
        m_stripToggle->setAccessibleName(shown ? i18n("Hide Photo Strip") : i18n("Show Photo Strip"));
    };
    m_stripToggle->setChecked(viewerSettings().readEntry("Show Thumbnails", true));
    updateStrip(m_stripToggle->isChecked());
    connect(m_stripToggle, &QToolButton::toggled, this, [updateStrip](bool shown) {
        updateStrip(shown);
        auto config = viewerSettings();
        config.writeEntry("Show Thumbnails", shown);
        config.sync();
    });
    connect(m_previousPage, &QToolButton::clicked, this, [this]() { openPhoto(m_session->current(), m_allowSlowRead, m_page - 1); });
    connect(m_nextPage, &QToolButton::clicked, this, [this]() { openPhoto(m_session->current(), m_allowSlowRead, m_page + 1); });
    m_animationTimer = new QTimer(this);
    m_animationTimer->setSingleShot(true);
    connect(m_animationTimer, &QTimer::timeout, this, &PaneroImageViewer::advanceAnimation);
    m_refineTimer = new QTimer(this);
    m_refineTimer->setSingleShot(true);
    m_refineTimer->setInterval(200);
    connect(m_refineTimer, &QTimer::timeout, this, &PaneroImageViewer::refinePreview);

    connect(m_previous, &QAction::triggered, this, [this]() { browse(-1); });
    connect(m_next, &QAction::triggered, this, [this]() { browse(1); });
    connect(m_mark, &QAction::triggered, this, [this]() { toggleMark(m_session->current()); });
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
        const QString path = m_session->currentPath();
        if (m_editing || !m_session->beginDelete(path))
            return;
        updateFileActions();
        Q_EMIT deleteRequested(path);
    });
    connect(m_fullScreen, &QAction::triggered, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_exitFullScreen, &QToolButton::clicked, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_strip, &PaneroThumbStrip::photoChosen, this, [this](int row) {
        choosePhoto(row);
    });
    connect(m_strip, &PaneroThumbStrip::markRequested, this, &PaneroImageViewer::toggleMark);
    connect(m_canvas, &PaneroImageCanvas::browseRequested, this, [this](int step) { browse(step); });
    connect(m_canvas, &PaneroImageCanvas::closeRequested, this, &PaneroImageViewer::close);
    connect(m_canvas, &PaneroImageCanvas::zoomChanged, this, [this]() {
        updateStatus();
        updateZoomButtons();
        if (!m_editing && !m_editSource.hasSidecar && m_animation.isEmpty() && !m_canvas->isFitted() && !m_requestedFull && m_originalSize.isValid()
            && m_loadedSize.width() < m_originalSize.width() * m_canvas->effectiveZoom() * devicePixelRatioF()) {
            m_requestedFull = true;
            m_decoder.show(m_session->currentPath(), QSize(), {}, {}, m_allowSlowRead, m_page);
        }
    });
    connect(m_load, &QToolButton::clicked, this, &PaneroImageViewer::loadRemotePhoto);
    connect(&m_decoder, &PaneroImageDecoder::frameReady, this, [this](const QString &, const PaneroImageFrame &frame) {
        display(frame);
    });
    connect(new QShortcut(QKeySequence(Qt::Key_Space), this), &QShortcut::activated, this, [this]() { browse(1, true); });
    connect(new QShortcut(QKeySequence(Qt::Key_Backspace), this), &QShortcut::activated, this, [this]() { browse(-1, true); });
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
    // The photo sits on the window colour of the light or dark theme (Q7).
    m_canvas->viewport()->setBackgroundRole(QPalette::Window);
    applyPrototype();
    openPhoto(m_session->current());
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
            Q_EMIT showInManager(m_session->currentPath(), m_session->marks());
        };
        if (m_session->current() >= 0 && confirmLeave(showManager))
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
    m_session->setCurrent(row);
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
    // Qt adds " — Panero" (the application's display name), so the title
    // reads "photo.jpg — Panero" (Q13).
    setWindowTitle(QFileInfo(m_session->pathAt(row)).fileName());
    updateStatus();
    m_decoder.show(m_session->pathAt(row), previewBounds(), m_session->pathAt(row + 1), m_session->pathAt(row - 1), allowSlowRead, page);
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
        || !m_originalSize.isValid() || m_pages->currentWidget() != m_canvas || m_session->current() < 0 || m_session->current() >= m_session->count())
        return;
    const QSize bounds = previewBounds();
    // Only a clearly larger frame is worth a new decode.
    const QSize wanted = PaneroImageDecoder::previewSize(m_originalSize, bounds);
    if (wanted.width() <= m_loadedSize.width() * 1.1 && wanted.height() <= m_loadedSize.height() * 1.1)
        return;
    m_refining = true;
    m_decoder.show(m_session->currentPath(), bounds, m_session->pathAt(m_session->current() + 1), m_session->pathAt(m_session->current() - 1),
                   m_allowSlowRead, m_page);
}

void PaneroImageViewer::browse(int step, bool wrap)
{
    int row = m_session->current() + step;
    if (wrap && !m_session->isEmpty())
        row = (row + m_session->count()) % m_session->count();
    if (row >= 0 && row < m_session->count() && row != m_session->current())
        choosePhoto(row);
}

void PaneroImageViewer::choosePhoto(int row)
{
    if (row == m_session->current() || row < 0 || row >= m_session->count())
        return;
    auto next = [this, row]() {
        endEdit();
        openPhoto(row);
    };
    if (confirmLeave(next))
        next();
    else
        m_strip->setCurrentPhoto(m_session->current());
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
            qInfo("ui: image viewer decoded %s %dx%d", qPrintable(QFileInfo(m_session->currentPath()).suffix()),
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
        if (m_canEdit && PaneroImageSave::isRaw(m_session->currentPath()))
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
    if (watched == m_pages && (event->type() == QEvent::Resize || event->type() == QEvent::Move))
        positionOverlays();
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
    if (m_session->current() < 0)
        return;
    const QString name = QFileInfo(m_session->currentPath()).fileName();
    const QString marks = i18n("%1 marked", m_session->marks().size());
    if (m_headerTitle || m_floatingTitle) {
        QString detail = i18n("%1 of %2", m_session->current() + 1, m_session->count());
        if (m_originalSize.isValid())
            detail = i18n("%1 · %2 × %3", detail, m_originalSize.width(), m_originalSize.height());
        if (!m_session->marks().isEmpty())
            detail = i18n("%1 · %2", detail, marks);
        const QString text = QStringLiteral("<b>%1</b>&nbsp;&nbsp;<span style=\"color: palette(placeholder-text)\">%2</span>")
                                 .arg(name.toHtmlEscaped(), detail.toHtmlEscaped());
        for (QLabel *label : {m_headerTitle, m_floatingTitle}) {
            if (label)
                label->setText(text);
        }
        positionOverlays();
    }
    if (!m_originalSize.isValid()) {
        statusBar()->showMessage(i18n("%1 · %2 of %3 · %4", name, m_session->current() + 1, m_session->count(), marks));
        return;
    }
    statusBar()->showMessage(i18n("%1 · %2 × %3 · %4 of %5 · %6% · %7",
        name, m_originalSize.width(), m_originalSize.height(), m_session->current() + 1, m_session->count(),
        qRound(m_canvas->effectiveZoom() * 100), marks));
}

void PaneroImageViewer::setMarkedPhotos(const QSet<QString> &marks)
{
    m_session->setMarks(marks);
    m_strip->setMarks(m_session->marks());
    updateFileActions();
    updateStatus();
}

void PaneroImageViewer::toggleMark(int row)
{
    if (!m_session->isValidRow(row))
        return;
    const bool marked = m_session->toggleMark(row);
    m_strip->setMarks(m_session->marks());
    updateFileActions();
    updateStatus();
    Q_EMIT markChanged(m_session->pathAt(row), marked);
}

void PaneroImageViewer::updateFileActions()
{
    m_previous->setEnabled(m_session->current() > 0);
    m_next->setEnabled(m_session->current() >= 0 && m_session->current() < m_session->count() - 1);
    m_mark->setEnabled(m_session->current() >= 0);
    m_mark->setChecked(m_session->current() >= 0 && m_session->marks().contains(m_session->currentPath()));
    m_delete->setEnabled(!m_editing && m_session->current() >= 0 && !m_session->deletePending());
    m_info->setEnabled(m_showInfo || (m_session->current() >= 0 && m_originalSize.isValid()));
    const bool editable = m_canEdit && !m_saving && !m_session->deletePending() &&
        (m_haveSource || !PaneroImageSave::isRaw(m_session->pathAt(m_session->current())));
    for (auto *action : {m_edit, m_crop, m_rotateLeft, m_rotateRight})
        action->setEnabled(editable);
    m_view->setEnabled(m_editing && !m_saving);
}

void PaneroImageViewer::updateInfo()
{
    if (m_showInfo && m_session->current() >= 0 && m_originalSize.isValid())
        m_infoPane->setPhoto(m_session->currentPath(), m_allowSlowRead);
    else
        m_infoPane->setPhoto({}, false);
}

void PaneroImageViewer::finishDelete(const QString &path, bool removed)
{
    switch (m_session->finishDelete(path, removed)) {
    case PaneroViewerSession::DeleteOutcome::Ignored:
        return;
    case PaneroViewerSession::DeleteOutcome::Kept:
        updateFileActions();
        return;
    case PaneroViewerSession::DeleteOutcome::Emptied:
        close();
        return;
    case PaneroViewerSession::DeleteOutcome::CurrentRemoved:
        m_strip->setPhotos(m_session->paths());
        m_strip->setMarks(m_session->marks());
        openPhoto(m_session->current());
        return;
    case PaneroViewerSession::DeleteOutcome::Removed:
        m_strip->setPhotos(m_session->paths());
        m_strip->setMarks(m_session->marks());
        m_strip->setCurrentPhoto(m_session->current());
        updateFileActions();
        updateStatus();
        return;
    }
}

void PaneroImageViewer::loadRemotePhoto()
{
    if (m_waiting)
        openPhoto(m_session->current(), true);
}

void PaneroImageViewer::toggleFullScreen()
{
    if (isFullScreen()) {
        showNormal();
        m_toolbar->setVisible(m_classicChrome);
        if (m_header)
            m_header->show();
        if (m_floatingBar) {
            m_floatingBar->show();
            m_floatingTitleBox->show();
        }
        m_editBar->setVisible(m_editing);
        m_editorDock->setVisible(m_editing);
        m_strip->setVisible(m_stripToggle->isChecked());
        m_infoPane->setVisible(m_showInfo);
        statusBar()->setVisible(m_classicChrome);
        m_exitFullScreen->hide();
    } else {
        showFullScreen();
        m_toolbar->hide();
        if (m_header)
            m_header->hide();
        if (m_floatingBar) {
            m_floatingBar->hide();
            m_floatingTitleBox->hide();
        }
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

namespace
{
/// The rounded, slightly translucent panel behind floating controls.
class FloatingPanel : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor fill = palette().color(QPalette::Window);
        fill.setAlpha(235);
        QColor border = palette().color(QPalette::WindowText);
        border.setAlpha(40);
        painter.setPen(QPen(border, 1));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
    }
};

QToolButton *actionButton(QAction *action, QWidget *parent, Qt::ToolButtonStyle style = Qt::ToolButtonIconOnly)
{
    auto *button = new QToolButton(parent);
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    button->setIconSize(QSize(20, 20));
    button->setToolButtonStyle(style);
    return button;
}
}

QToolButton *PaneroImageViewer::createZoomButton(QWidget *parent)
{
    if (!m_zoomFit) {
        m_zoomFit = new QAction(QIcon::fromTheme(QStringLiteral("zoom-fit-best")), i18n("Fit to Window"), this);
        m_zoomFit->setShortcut(QKeySequence(Qt::Key_0));
        m_zoomActual = new QAction(i18n("Actual Size (100%)"), this);
        m_zoomActual->setShortcut(QKeySequence(Qt::Key_1));
        m_zoomDouble = new QAction(i18n("200%"), this);
        m_zoomIn = new QAction(QIcon::fromTheme(QStringLiteral("zoom-in")), i18n("Zoom In"), this);
        m_zoomIn->setShortcuts({QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
        m_zoomOut = new QAction(QIcon::fromTheme(QStringLiteral("zoom-out")), i18n("Zoom Out"), this);
        m_zoomOut->setShortcut(QKeySequence(Qt::Key_Minus));
        addActions({m_zoomFit, m_zoomActual, m_zoomIn, m_zoomOut});
        connect(m_zoomFit, &QAction::triggered, m_canvas, &PaneroImageCanvas::setFit);
        connect(m_zoomActual, &QAction::triggered, m_canvas, &PaneroImageCanvas::setActualSize);
        connect(m_zoomDouble, &QAction::triggered, this, [this]() { m_canvas->setZoomPercent(200); });
        connect(m_zoomIn, &QAction::triggered, this, [this]() { m_canvas->zoomBy(1.25); });
        connect(m_zoomOut, &QAction::triggered, this, [this]() { m_canvas->zoomBy(0.8); });
    }
    auto *button = new QToolButton(parent);
    button->setPopupMode(QToolButton::MenuButtonPopup);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setAutoRaise(true);
    button->setIconSize(QSize(20, 20));
    button->setIcon(QIcon::fromTheme(QStringLiteral("zoom-fit-best")));
    button->setAccessibleName(i18n("Zoom"));
    auto *menu = new QMenu(button);
    menu->addActions({m_zoomFit, m_zoomActual, m_zoomDouble});
    menu->addSeparator();
    menu->addActions({m_zoomIn, m_zoomOut});
    button->setMenu(menu);
    // One click switches between Fit and 100% (Q6). When both look the same,
    // the click opens the menu instead of doing nothing visible.
    connect(button, &QToolButton::clicked, this, [this, button]() {
        if (m_canvas->fitsAtActualSize())
            button->showMenu();
        else if (m_canvas->isFitted())
            m_canvas->setActualSize();
        else
            m_canvas->setFit();
    });
    m_zoomButtons.append(button);
    return button;
}

void PaneroImageViewer::updateZoomButtons()
{
    const bool fitted = m_canvas->isFitted();
    const bool same = m_canvas->fitsAtActualSize();
    const QString text = fitted ? (same ? QStringLiteral("100%") : i18n("Fit")) : i18n("%1%", m_canvas->zoomPercent());
    const QString tip = same ? i18n("The whole photo is shown at its actual size. Click for more zoom levels.")
                             : (fitted ? i18n("Show at actual size (1)") : i18n("Fit to window (0)"));
    for (QToolButton *button : qAsConst(m_zoomButtons)) {
        button->setText(text);
        button->setToolTip(tip);
    }
}

void PaneroImageViewer::applyPrototype()
{
    // Prototype layouts for the owner's choice (dev/REVIEW-2026-12.md V2,
    // D-037). The chosen one becomes the only layout in V3.
    const QByteArray look = qgetenv("PANERO_VIEWER_PROTOTYPE");
    if (look == "labels") {
        m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_toolbar->setIconSize(QSize(20, 20));
        return;
    }
    if (look != "header" && look != "floating")
        return;
    m_classicChrome = false;
    m_toolbar->hide();
    statusBar()->hide();
    if (look == "header") {
        m_header = new QToolBar(i18n("Photo"), this);
        m_header->setObjectName(QStringLiteral("imageViewerHeader"));
        m_header->setMovable(false);
        m_header->setFloatable(false);
        m_header->setIconSize(QSize(20, 20));
        m_header->setToolButtonStyle(Qt::ToolButtonIconOnly);
        m_header->addActions({m_previous, m_next});
        m_header->addSeparator();
        m_header->addAction(m_mark);
        auto *left = new QWidget(m_header);
        left->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        m_header->addWidget(left);
        m_headerTitle = new QLabel(m_header);
        m_headerTitle->setAlignment(Qt::AlignCenter);
        m_header->addWidget(m_headerTitle);
        auto *right = new QWidget(m_header);
        right->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        m_header->addWidget(right);
        m_header->addWidget(createZoomButton(m_header));
        m_header->addActions({m_rotateLeft, m_rotateRight});
        auto *edit = actionButton(m_edit, m_header, Qt::ToolButtonTextBesideIcon);
        edit->setAutoRaise(false);
        edit->setStyleSheet(QStringLiteral("QToolButton { background: palette(highlight); color: palette(highlighted-text);"
                                           " border: none; border-radius: 6px; padding: 4px 12px; }"));
        m_header->addWidget(edit);
        m_header->addSeparator();
        m_header->addActions({m_info, m_delete, m_fullScreen});
        addToolBar(Qt::TopToolBarArea, m_header);
        return;
    }
    // Floating controls over the photo.
    auto *bar = new FloatingPanel(centralWidget());
    auto *barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(8, 4, 8, 4);
    barLayout->setSpacing(2);
    for (QAction *action : {m_previous, m_next, m_mark})
        barLayout->addWidget(actionButton(action, bar));
    barLayout->addSpacing(8);
    barLayout->addWidget(createZoomButton(bar));
    for (QAction *action : {m_rotateLeft, m_rotateRight, m_edit})
        barLayout->addWidget(actionButton(action, bar));
    barLayout->addSpacing(8);
    for (QAction *action : {m_info, m_delete, m_fullScreen})
        barLayout->addWidget(actionButton(action, bar));
    m_floatingBar = bar;
    auto *title = new FloatingPanel(centralWidget());
    auto *titleLayout = new QHBoxLayout(title);
    titleLayout->setContentsMargins(12, 6, 12, 6);
    m_floatingTitle = new QLabel(title);
    titleLayout->addWidget(m_floatingTitle);
    m_floatingTitleBox = title;
    m_pages->installEventFilter(this);
    positionOverlays();
}

void PaneroImageViewer::positionOverlays()
{
    if (!m_floatingBar)
        return;
    const QRect area = m_pages->geometry();
    m_floatingBar->adjustSize();
    m_floatingBar->move(area.center().x() - m_floatingBar->width() / 2, area.bottom() - m_floatingBar->height() - 16);
    m_floatingBar->raise();
    m_floatingTitleBox->adjustSize();
    m_floatingTitleBox->move(area.left() + 16, area.top() + 16);
    m_floatingTitleBox->raise();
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
        Q_EMIT finished(m_session->paths(), m_session->current());
}
