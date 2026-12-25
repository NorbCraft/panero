/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotabbedwindow.h"
#include "panerotoolicons.h"
#include "panerolabel.h"

#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../Tools/panerowindowfront.h"

#include <KAcceleratorManager>
#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QDrag>
#include <QDragEnterEvent>
#include <QHash>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QShortcut>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
const char DragFormat[] = "application/x-panero-tool-tab";

QHash<QString, PaneroTabbedWindow::Kind> &kinds()
{
    static QHash<QString, PaneroTabbedWindow::Kind> registered;
    return registered;
}

/// every window, the one active last first
QList<QPointer<PaneroTabbedWindow>> &allWindows()
{
    static QList<QPointer<PaneroTabbedWindow>> windows;
    return windows;
}

QPointer<QWidget> s_dragged; ///< the document of the tab being dragged
bool s_detach = false; ///< the tab was let go over its own window's pages
int s_serial = 0;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}
}

/// The tabs: a line under the chosen one in the accent colour, the others in greyed text
/// (as Panero Text's mockup); a tab dragged off the bar leaves it (QDrag).
class PaneroDocumentTabBar : public QTabBar
{
public:
    explicit PaneroDocumentTabBar(PaneroTabbedWindow *owner)
        : QTabBar(owner)
        , m_owner(owner)
    {
        setObjectName(QStringLiteral("paneroDocumentTabs"));
        setDocumentMode(true);
        setDrawBase(false);
        setExpanding(false);
        setMovable(true);
        setUsesScrollButtons(true);
        setElideMode(Qt::ElideMiddle);
        setFocusPolicy(Qt::NoFocus);
        restyle();
    }

    PaneroTabbedWindow *owner() const
    {
        return m_owner;
    }

    void restyle()
    {
        if (m_restyling)
            return;
        m_restyling = true;
        const QColor accent = PaneroPopup::toneColor(PaneroPopup::Information);
        const QColor dimmed = PaneroPopupParts::dimmedText();
        setStyleSheet(QStringLiteral("QTabBar { background: transparent; }"
                                     "QTabBar::tab { padding: 7px 6px 6px 14px; margin: 0 1px; border: none;"
                                     " border-bottom: 2px solid transparent; color: %2; min-width: 90px; max-width: 260px; }"
                                     "QTabBar::tab:selected { border-bottom: 2px solid %1; color: palette(window-text); }"
                                     "QTabBar::tab:hover:!selected { color: palette(window-text); }")
                          .arg(accent.name(), dimmed.name()));
        m_restyling = false;
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QTabBar::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
            restyle();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::MiddleButton) {
            const int index = tabAt(event->pos());
            if (index >= 0) {
                m_owner->closeDocument(m_owner->m_documents.value(index));
                return;
            }
        }
        m_pressed = event->button() == Qt::LeftButton && tabAt(event->pos()) >= 0;
        m_pressPos = event->pos();
        QTabBar::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_pressed && (event->buttons() & Qt::LeftButton)) {
            // off the bar by more than its height, up or down: the tab leaves the bar
            const int margin = qMax(24, height());
            if (event->pos().y() < -margin || event->pos().y() > height() + margin) {
                m_pressed = false;
                // end QTabBar's own moving first: the tab goes back into its place
                QMouseEvent release(QEvent::MouseButtonRelease, m_pressPos, event->screenPos(), Qt::LeftButton, Qt::NoButton,
                                    Qt::NoModifier);
                QTabBar::mouseReleaseEvent(&release);
                m_owner->dragTab(currentIndex());
                return;
            }
        }
        QTabBar::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        m_pressed = false;
        QTabBar::mouseReleaseEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override
    {
        const int index = tabAt(event->pos());
        if (index >= 0)
            m_owner->showTabMenu(index, event->globalPos());
    }

private:
    PaneroTabbedWindow *m_owner;
    QPoint m_pressPos;
    bool m_pressed = false;
    bool m_restyling = false;
};

void PaneroTabbedWindow::registerKind(const Kind &kind)
{
    kinds().insert(kind.id, kind);
}

PaneroTabbedWindow::PaneroTabbedWindow(const QString &kind, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_kind(kind)
    , m_serial(++s_serial)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("paneroTabbedWindow"));
    setAcceptDrops(true);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_bar = new PaneroDocumentTabBar(this);
    KAcceleratorManager::setNoAccel(m_bar); // file names, not menu texts
    m_bar->hide();
    column->addWidget(m_bar);
    m_stack = new QStackedWidget(this);
    column->addWidget(m_stack, 1);

    connect(m_bar, &QTabBar::currentChanged, this, &PaneroTabbedWindow::showCurrent);
    connect(m_bar, &QTabBar::tabMoved, this, &PaneroTabbedWindow::moved);

    const auto key = [this](const QList<QKeySequence> &keys, const std::function<void()> &run) {
        for (const QKeySequence &sequence : keys) {
            auto *shortcut = new QShortcut(sequence, this);
            connect(shortcut, &QShortcut::activated, this, run);
        }
    };
    key({QKeySequence(Qt::CTRL | Qt::Key_Tab)}, [this]() {
        if (count() > 1)
            m_bar->setCurrentIndex((m_bar->currentIndex() + 1) % count());
    });
    key({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Backtab), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab)}, [this]() {
        if (count() > 1)
            m_bar->setCurrentIndex((m_bar->currentIndex() + count() - 1) % count());
    });
    key({QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence(Qt::CTRL | Qt::Key_F4)}, [this]() {
        if (QWidget *document = currentDocument())
            closeDocument(document);
    });

    m_traceTimer.setSingleShot(true);
    m_traceTimer.setInterval(200);
    connect(&m_traceTimer, &QTimer::timeout, this, &PaneroTabbedWindow::trace);

    allWindows().prepend(this);
}

PaneroTabbedWindow::~PaneroTabbedWindow()
{
    for (int i = allWindows().size() - 1; i >= 0; --i) {
        if (!allWindows().at(i) || allWindows().at(i).data() == this)
            allWindows().removeAt(i);
    }
    // the documents are deleted with the window: nothing to tell the tab bar
    for (QWidget *document : qAsConst(m_documents))
        disconnect(document, nullptr, this, nullptr);
    m_documents.clear();
    const QString kind = m_kind;
    QTimer::singleShot(0, [kind]() {
        updateBars(kind);
    });
}

QList<PaneroTabbedWindow *> PaneroTabbedWindow::windows(const QString &kind)
{
    QList<PaneroTabbedWindow *> found;
    for (const QPointer<PaneroTabbedWindow> &window : qAsConst(allWindows())) {
        if (window && window->m_kind == kind)
            found.append(window);
    }
    return found;
}

PaneroTabbedWindow *PaneroTabbedWindow::windowOf(const QWidget *document)
{
    for (const QPointer<PaneroTabbedWindow> &window : qAsConst(allWindows())) {
        if (window && window->m_documents.contains(const_cast<QWidget *>(document)))
            return window;
    }
    return nullptr;
}

QWidget *PaneroTabbedWindow::currentDocument() const
{
    return m_documents.value(m_bar->currentIndex());
}

void PaneroTabbedWindow::setCurrentDocument(QWidget *document)
{
    const int index = m_documents.indexOf(document);
    if (index >= 0)
        m_bar->setCurrentIndex(index);
}

void PaneroTabbedWindow::addDocument(QWidget *document, int index, bool makeCurrent)
{
    if (!document || m_documents.contains(document))
        return;
    if (index < 0 || index > count())
        index = count();
    document->setWindowFlags(Qt::Widget); // the window's content now
    m_stack->addWidget(document);
    m_documents.insert(index, document);
    if (windowIcon().isNull() || count() == 1)
        setWindowIcon(document->windowIcon());

    auto *close = new QToolButton(m_bar);
    close->setObjectName(QStringLiteral("paneroTabClose"));
    close->setAutoRaise(true);
    close->setIcon(PaneroToolIcons::icon(QStringLiteral("window-close")));
    close->setIconSize(QSize(14, 14));
    close->setFixedSize(22, 22);
    close->setFocusPolicy(Qt::NoFocus);
    close->setCursor(Qt::ArrowCursor);
    close->setToolTip(i18n("Close (Ctrl+W)"));
    connect(close, &QToolButton::clicked, this, [this, close]() {
        for (int i = 0; i < m_bar->count(); ++i) {
            if (m_bar->tabButton(i, QTabBar::RightSide) == close) {
                closeDocument(m_documents.value(i));
                return;
            }
        }
    });
    {
        // inserting the first tab makes it current: show it only once it is in the list
        const QSignalBlocker blocker(m_bar);
        m_bar->insertTab(index, paneroLabel(document->windowTitle()));
    }
    m_bar->setTabButton(index, QTabBar::RightSide, close);
    updateTab(document);
    connect(document, &QWidget::windowTitleChanged, this, [this, document]() {
        updateTab(document);
    });
    connect(document, &QObject::destroyed, this, &PaneroTabbedWindow::documentGone);

    if (makeCurrent || count() == 1) {
        if (m_bar->currentIndex() == index)
            showCurrent(index);
        else
            m_bar->setCurrentIndex(index);
    } else {
        document->hide();
    }
    updateBars(m_kind);
    traceLater();
}

void PaneroTabbedWindow::takeDocument(QWidget *document)
{
    const int index = m_documents.indexOf(document);
    if (index < 0)
        return;
    disconnect(document, nullptr, this, nullptr);
    m_documents.removeAt(index);
    m_stack->removeWidget(document);
    m_bar->removeTab(index); // a new current tab: showCurrent()
    if (count() == 0)
        setWindowTitle(QString());
    updateBars(m_kind);
    traceLater();
}

void PaneroTabbedWindow::documentGone(QObject *document)
{
    const int index = m_documents.indexOf(static_cast<QWidget *>(document));
    if (index < 0)
        return;
    m_documents.removeAt(index);
    m_bar->removeTab(index);
    updateBars(m_kind);
    traceLater();
    if (count() == 0)
        close();
}

bool PaneroTabbedWindow::closeDocument(QWidget *document)
{
    if (!document || !m_documents.contains(document))
        return false;
    setCurrentDocument(document);
    if (!document->close()) // its own questions (unsaved changes in a mode)
        return false;
    takeDocument(document);
    if (!document->testAttribute(Qt::WA_DeleteOnClose))
        document->deleteLater();
    if (count() == 0)
        close();
    return true;
}

void PaneroTabbedWindow::updateTab(QWidget *document)
{
    const int index = m_documents.indexOf(document);
    if (index < 0)
        return;
    m_bar->setTabText(index, paneroLabel(document->windowTitle()));
    m_bar->setTabToolTip(index, document->windowFilePath().isEmpty() ? document->windowTitle() : document->windowFilePath());
    if (index == m_bar->currentIndex())
        setWindowTitle(document->windowTitle());
    traceLater();
}

void PaneroTabbedWindow::showCurrent(int index)
{
    QWidget *document = m_documents.value(index);
    if (!document)
        return;
    m_stack->setCurrentWidget(document);
    setWindowTitle(document->windowTitle());
    // the part of the document that had the focus gets it back
    if (isVisible()) {
        QWidget *focus = document->focusWidget();
        (focus ? focus : document)->setFocus(Qt::TabFocusReason);
    }
    traceLater();
}

void PaneroTabbedWindow::moved(int from, int to)
{
    if (from < 0 || from >= count() || to < 0 || to >= count())
        return;
    m_documents.move(from, to);
    traceLater();
}

void PaneroTabbedWindow::showTabMenu(int index, const QPoint &globalPos)
{
    QWidget *document = m_documents.value(index);
    if (!document)
        return;
    QMenu menu(this);
    QAction *newWindow = menu.addAction(PaneroToolIcons::icon(QStringLiteral("window-new")), i18n("Move to New Window"));
    newWindow->setEnabled(count() > 1);
    menu.addSeparator();
    QAction *closeOne = menu.addAction(PaneroToolIcons::icon(QStringLiteral("window-close")), i18n("Close Tab"));
    QAction *closeOthers = menu.addAction(i18n("Close Other Tabs"));
    closeOthers->setEnabled(count() > 1);
    QPointer<QWidget> chosen(document);
    QAction *picked = menu.exec(globalPos);
    if (!picked || !chosen)
        return;
    if (picked == newWindow) {
        moveToNewWindow(chosen, false);
    } else if (picked == closeOne) {
        closeDocument(chosen);
    } else if (picked == closeOthers) {
        const QList<QWidget *> others = m_documents;
        for (QWidget *other : others) {
            if (other != chosen && !closeDocument(other))
                break;
        }
    }
}

PaneroTabbedWindow *PaneroTabbedWindow::moveToNewWindow(QWidget *document, bool atPointer)
{
    const auto kind = kinds().constFind(m_kind);
    if (kind == kinds().constEnd() || !kind->make || !kind->show || count() < 2 || !m_documents.contains(document))
        return nullptr;
    PaneroTabbedWindow *window = kind->make();
    if (!window)
        return nullptr;
    takeDocument(document);
    window->addDocument(document);
    window->resize(size());
    // X11 places it where the tab was let go (or beside this one); Wayland's desktop places windows itself
    if (QGuiApplication::platformName() == QLatin1String("xcb"))
        window->move(atPointer ? QCursor::pos() - QPoint(width() / 3, 16) : pos() + QPoint(40, 40));
    kind->show(window);
    window->raise();
    window->activateWindow();
    if (tracing())
        qInfo("ui: tabs %s moved to a new window %d", qPrintable(m_kind), window->m_serial);
    return window;
}

void PaneroTabbedWindow::dragTab(int index)
{
    QWidget *document = m_documents.value(index);
    if (!document)
        return;
    QPointer<PaneroTabbedWindow> self(this);
    QPointer<QWidget> dragged(document);
    auto *data = new QMimeData;
    data->setData(QString::fromLatin1(DragFormat), m_kind.toUtf8());
    auto *drag = new QDrag(m_bar);
    drag->setMimeData(data);
    // a small picture of the document under the pointer
    QPixmap picture = document->grab();
    if (!picture.isNull()) {
        picture = picture.scaledToWidth(qMin(320, picture.width()), Qt::SmoothTransformation);
        QPainter frame(&picture);
        frame.setPen(QPen(palette().color(QPalette::Mid), 1));
        frame.drawRect(picture.rect().adjusted(0, 0, -1, -1));
        frame.end();
        drag->setPixmap(picture);
        drag->setHotSpot(QPoint(picture.width() / 2, 10));
    }
    s_dragged = document;
    s_detach = false;
    if (tracing())
        qInfo("ui: tabs %s drag %d from window %d", qPrintable(m_kind), index, m_serial);
    const Qt::DropAction action = drag->exec(Qt::MoveAction);
    s_dragged = nullptr;
    const bool detach = s_detach || action == Qt::IgnoreAction;
    s_detach = false;
    if (!self)
        return;
    // let go off the bar, outside the other windows of the tool: the tab becomes a window of its own
    if (detach && dragged && m_documents.contains(dragged) && count() > 1)
        moveToNewWindow(dragged, true);
    // dropped into another window: this one closes with its last tab
    if (self && count() == 0)
        close();
}

bool PaneroTabbedWindow::acceptsDrag(const QDropEvent *event) const
{
    if (!s_dragged || !event->mimeData()->hasFormat(QString::fromLatin1(DragFormat)))
        return false;
    if (QString::fromUtf8(event->mimeData()->data(QString::fromLatin1(DragFormat))) != m_kind)
        return false;
    return dynamic_cast<PaneroDocumentTabBar *>(event->source()) != nullptr;
}

int PaneroTabbedWindow::dropIndex(const QPoint &pos) const
{
    if (!m_bar->isVisible())
        return -1;
    const QPoint onBar = m_bar->mapFrom(this, pos);
    if (onBar.y() < 0 || onBar.y() > m_bar->height() + 8)
        return -1;
    const int index = m_bar->tabAt(QPoint(onBar.x(), m_bar->height() / 2));
    if (index < 0)
        return onBar.x() < 0 ? 0 : -1;
    // the right half of a tab: after it
    return onBar.x() > m_bar->tabRect(index).center().x() ? index + 1 : index;
}

void PaneroTabbedWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (acceptsDrag(event)) {
        event->setDropAction(Qt::MoveAction);
        event->accept();
    } else {
        event->ignore();
    }
}

void PaneroTabbedWindow::dragMoveEvent(QDragMoveEvent *event)
{
    if (acceptsDrag(event)) {
        event->setDropAction(Qt::MoveAction);
        event->accept();
    } else {
        event->ignore();
    }
}

void PaneroTabbedWindow::dropEvent(QDropEvent *event)
{
    if (!acceptsDrag(event)) {
        event->ignore();
        return;
    }
    QWidget *document = s_dragged;
    PaneroTabbedWindow *from = dynamic_cast<PaneroDocumentTabBar *>(event->source())->owner(); // acceptsDrag() checked it
    int index = dropIndex(event->pos());
    if (from == this) {
        // back onto its own bar: where it was let go; over its own pages: a window of its own
        const int at = m_documents.indexOf(document);
        if (index < 0) {
            s_detach = true;
        } else {
            if (index > at)
                --index;
            if (at >= 0 && index != at && index < count())
                m_bar->moveTab(at, index);
        }
    } else {
        from->takeDocument(document);
        addDocument(document, index);
        PaneroWindowFront::bring(this);
        if (tracing())
            qInfo("ui: tabs %s dropped into window %d", qPrintable(m_kind), m_serial);
    }
    event->setDropAction(Qt::MoveAction);
    event->accept();
}

void PaneroTabbedWindow::updateBars(const QString &kind)
{
    const QList<PaneroTabbedWindow *> all = windows(kind);
    int documents = 0;
    for (const PaneroTabbedWindow *window : all)
        documents += window->count();
    for (PaneroTabbedWindow *window : all) {
        const bool show = documents > 1 && window->count() > 0;
        if (window->m_bar->isVisibleTo(window) != show) {
            window->m_bar->setVisible(show);
            window->traceLater();
        }
    }
}

void PaneroTabbedWindow::reloadIfShowing(const QString &path)
{
    for (QWidget *document : qAsConst(m_documents)) {
        if (document->metaObject()->indexOfMethod("reloadIfShowing(QString)") >= 0)
            QMetaObject::invokeMethod(document, "reloadIfShowing", Q_ARG(QString, path));
    }
}

bool PaneroTabbedWindow::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::WindowActivate: {
        // the window used last is first: a file opened from Panero comes here as a tab
        auto &windows = allWindows();
        for (int i = windows.size() - 1; i >= 0; --i) {
            if (!windows.at(i) || windows.at(i).data() == this)
                windows.removeAt(i);
        }
        windows.prepend(this);
        break;
    }
    case QEvent::Show:
    case QEvent::Resize:
    case QEvent::Move:
        traceLater();
        break;
    default:
        break;
    }
    return QWidget::event(event);
}

void PaneroTabbedWindow::closeEvent(QCloseEvent *event)
{
    if (count() > 1) {
        const auto kind = kinds().constFind(m_kind);
        const QString heading = kind != kinds().constEnd() && kind->closeHeading ? kind->closeHeading(count())
                                                                                  : i18np("Close %1 tab?", "Close %1 tabs?", count());
        const QString text = kind != kinds().constEnd() && kind->closeText ? kind->closeText(count()) : QString();
        if (tracing())
            qInfo("ui: tabs %s close asks tabs=%d", qPrintable(m_kind), count());
        PaneroPopup popup(this, PaneroPopup::Question, heading, text);
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("Close All"), QIcon(), 1, PaneroPopup::Primary);
        popup.setDefaultResult(1);
        if (popup.run() != 1) {
            if (tracing())
                qInfo("ui: tabs %s close cancelled", qPrintable(m_kind));
            event->ignore();
            return;
        }
    }
    // each document in turn; one with unsaved changes may keep the window open
    const QList<QWidget *> documents = m_documents;
    for (QWidget *document : documents) {
        if (!m_documents.contains(document))
            continue;
        setCurrentDocument(document);
        if (!document->close()) {
            event->ignore();
            return;
        }
        takeDocument(document);
        if (!document->testAttribute(Qt::WA_DeleteOnClose))
            document->deleteLater();
    }
    if (tracing())
        qInfo("ui: tabs %s window %d closed", qPrintable(m_kind), m_serial);
    QWidget::closeEvent(event);
}

void PaneroTabbedWindow::traceLater()
{
    if (tracing())
        m_traceTimer.start();
}

void PaneroTabbedWindow::trace() const
{
    if (!tracing() || !isVisible())
        return;
    QStringList titles, centres;
    for (int i = 0; i < count(); ++i) {
        titles << m_documents.at(i)->windowTitle();
        const QPoint centre = m_bar->mapToGlobal(m_bar->tabRect(i).center());
        centres << QStringLiteral("%1,%2").arg(centre.x()).arg(centre.y());
    }
    const QPoint below = mapToGlobal(QPoint(width() / 2, m_bar->isVisible() ? m_bar->height() + 160 : 160));
    qInfo("ui: tabs %s window=%d tabs=%d current=%d bar=%d titles=%s at=%s below=%d,%d", qPrintable(m_kind), m_serial, count(),
          m_bar->currentIndex(), m_bar->isVisible() ? 1 : 0, qPrintable(titles.join(QLatin1Char('|'))),
          qPrintable(m_bar->isVisible() ? centres.join(QLatin1Char(';')) : QStringLiteral("-")), below.x(), below.y());
}
