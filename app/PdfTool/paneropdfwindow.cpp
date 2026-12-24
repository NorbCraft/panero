/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfwindow.h"
#include "paneropdffillmode.h"
#include "paneropdfpages.h"
#include "paneropdfpagesmode.h"
#include "paneropdfprintmode.h"
#include "paneropdfview.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/panerorecentfiles.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolheader.h"
#include "../ToolKit/panerotoolicons.h"
#include "../ToolKit/panerounsaved.h"
#include "../Tools/panerotoolhost.h"
#include "../Tools/panerowindowfront.h"

#include <KAcceleratorManager>
#include <KConfigGroup>
#include <KFormat>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMutex>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace
{
constexpr int RecentLimit = 50;
PaneroToolHost *s_host = nullptr;
std::function<void(const QString &)> s_opener;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

KConfigGroup pdfSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("PDF"));
}

KConfigGroup pageSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("PDF Pages"));
}

/// The remembered page's key: a file's path can hold characters KConfig keys cannot.
QString pageKey(const QString &path)
{
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
}

struct Opened {
    std::shared_ptr<PaneroPdfDocument> document;
    PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
    PaneroSafeWriter::Original original;
    QByteArray password; ///< the bytes that opened it
    qint64 milliseconds = 0;
};

/// Full screen with one page per screen (TOOLS-SPEC §2.1): arrows, Space,
/// Page Up/Down, Home/End and a click move; Esc ends it on the page shown.
class Presentation : public QWidget
{
public:
    Presentation(const std::shared_ptr<PaneroPdfDocument> &document, int page, const std::function<void(int)> &finished)
        : m_document(document)
        , m_page(page)
        , m_finished(finished)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setObjectName(QStringLiteral("paneroPdfPresentation"));
        setWindowTitle(i18n("Presentation"));
        QPalette black = palette();
        black.setColor(QPalette::Window, Qt::black);
        setPalette(black);
        setAutoFillBackground(true);
        setCursor(Qt::BlankCursor);
        setMouseTracking(true);
        m_hideCursor.setSingleShot(true);
        m_hideCursor.setInterval(2000);
        QObject::connect(&m_hideCursor, &QTimer::timeout, this, [this]() {
            setCursor(Qt::BlankCursor);
        });
    }
    ~Presentation() override
    {
        if (m_finished)
            m_finished(m_page);
    }
    void showPage(int page)
    {
        m_page = qBound(0, page, m_document->pageCount() - 1);
        if (tracing())
            qInfo("ui: pdf presentation page %d", m_page + 1);
        render(m_page);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        const auto shown = m_pictures.constFind(m_page);
        if (shown == m_pictures.constEnd())
            return;
        const QSizeF size = QSizeF(shown->size()) / shown->devicePixelRatio();
        painter.drawImage(QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size), *shown);
    }
    void resizeEvent(QResizeEvent *) override
    {
        m_pictures.clear();
        showPage(m_page);
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        switch (event->key()) {
        case Qt::Key_Escape:
        case Qt::Key_F5:
        case Qt::Key_F11:
        case Qt::Key_F:
            close();
            return;
        case Qt::Key_Right:
        case Qt::Key_Down:
        case Qt::Key_PageDown:
        case Qt::Key_Space:
        case Qt::Key_Return:
        case Qt::Key_Enter:
            showPage(m_page + 1);
            return;
        case Qt::Key_Left:
        case Qt::Key_Up:
        case Qt::Key_PageUp:
        case Qt::Key_Backspace:
            showPage(m_page - 1);
            return;
        case Qt::Key_Home:
            showPage(0);
            return;
        case Qt::Key_End:
            showPage(m_document->pageCount() - 1);
            return;
        default:
            QWidget::keyPressEvent(event);
        }
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        showPage(event->button() == Qt::RightButton ? m_page - 1 : m_page + 1);
    }
    void mouseMoveEvent(QMouseEvent *) override
    {
        unsetCursor();
        m_hideCursor.start();
    }
    void wheelEvent(QWheelEvent *event) override
    {
        if (event->angleDelta().y() < 0)
            showPage(m_page + 1);
        else if (event->angleDelta().y() > 0)
            showPage(m_page - 1);
    }

private:
    void render(int page)
    {
        // the page shown and the next one, at the screen's size
        for (int wanted : {page, page + 1}) {
            if (wanted >= m_document->pageCount() || m_pictures.contains(wanted) || m_rendering.contains(wanted))
                continue;
            const QSizeF size = m_document->pageSize(wanted);
            if (size.isEmpty() || width() <= 0)
                continue;
            const qreal ratio = devicePixelRatioF();
            const qreal dpi = 72.0 * ratio * qMin(width() / size.width(), height() / size.height());
            const std::shared_ptr<PaneroPdfDocument> document = m_document;
            m_rendering.insert(wanted);
            auto *watcher = new QFutureWatcher<QImage>(this);
            QObject::connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, wanted, ratio]() {
                watcher->deleteLater();
                m_rendering.remove(wanted);
                QImage image = watcher->result();
                image.setDevicePixelRatio(ratio);
                m_pictures.insert(wanted, image);
                // keep a few pictures only
                for (auto it = m_pictures.begin(); it != m_pictures.end();) {
                    if (qAbs(it.key() - m_page) > 2)
                        it = m_pictures.erase(it);
                    else
                        ++it;
                }
                if (wanted == m_page)
                    update();
            });
            watcher->setFuture(QtConcurrent::run([document, wanted, dpi]() {
                return document->render(wanted, dpi);
            }));
        }
    }

    std::shared_ptr<PaneroPdfDocument> m_document;
    int m_page;
    std::function<void(int)> m_finished;
    QHash<int, QImage> m_pictures;
    QSet<int> m_rendering;
    QTimer m_hideCursor;
};
}

struct PaneroPdfWindow::SearchState {
    QAtomicInt cancelled;
    QAtomicInt finished;
    QMutex lock;
    QList<QPair<int, QList<QRectF>>> found; ///< taken by the GUI thread
    int searched = 0;
};

PaneroPdfWindow::PaneroPdfWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("paneroPdfWindow"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.norbcraft.panero.pdf")));
    resize(1100, 820);
    setWindowTitle(i18n("Panero PDF")); // until a file is open

    m_stack = new QStackedWidget(this);
    buildStartPage();

    m_reader = new QWidget(m_stack);
    auto *row = new QHBoxLayout(m_reader);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    m_view = new PaneroPdfView(m_reader);
    paneroThinScrollBars(m_view);
    buildSideColumn();
    row->addWidget(m_side);
    row->addWidget(m_view, 1);
    m_stack->addWidget(m_reader);

    m_message = new QLabel(m_stack);
    m_message->setObjectName(QStringLiteral("paneroPdfMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setMargin(40);
    m_stack->addWidget(m_message);
    setCentralWidget(m_stack);

    m_status = new PaneroStatusLine(this);
    setStatusBar(m_status);
    m_notice = new PaneroNotice(m_stack, this);
    KAcceleratorManager::setNoAccel(m_notice);
    // Ctrl+Z is Panero's one Undo, as in the panel and in Photos
    if (s_host)
        m_hostUndo = s_host->createUndoAction(this);

    buildHeader();

    connect(m_view, &PaneroPdfView::currentPageChanged, this, &PaneroPdfWindow::pageChanged);
    connect(m_view, &PaneroPdfView::zoomChanged, this, &PaneroPdfWindow::updateZoomButton);
    connect(m_view, &PaneroPdfView::zoomChanged, this, &PaneroPdfWindow::updateStatus);
    connect(m_view, &PaneroPdfView::linkActivated, this, &PaneroPdfWindow::askToOpenLink);
    connect(m_view, &PaneroPdfView::pageRendered, this, [this](int page) {
        if (page != m_view->currentPage())
            return;
        if (!m_firstPageShown) {
            m_firstPageShown = true;
            if (tracing())
                qInfo("ui: pdf first page shown in %lld ms", static_cast<long long>(m_openTimer.elapsed()));
        }
        traceGeometry();
    });
    connect(m_pages, &PaneroPdfPageColumn::pageChosen, this, [this](int page) {
        goToPage(page);
        m_view->setFocus();
    });

    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(300);
    connect(&m_searchDelay, &QTimer::timeout, this, &PaneroPdfWindow::startSearch);
    m_searchPoll.setInterval(60);
    connect(&m_searchPoll, &QTimer::timeout, this, &PaneroPdfWindow::collectHits);

    for (QAction *action : qAsConst(m_documentActions))
        action->setEnabled(false);
    m_searchField->setEnabled(false);
    m_pageField->setEnabled(false);
    m_stack->setCurrentWidget(m_startPage);
    updateStatus();
}

PaneroPdfWindow::~PaneroPdfWindow()
{
    stopSearch();
}

// ---- building -----------------------------------------------------------

void PaneroPdfWindow::buildHeader()
{
    using Group = PaneroToolHeader::Group;
    m_header = new PaneroToolHeader(i18n("PDF"), QStringLiteral("PDF Header"), this);
    m_header->setObjectName(QStringLiteral("pdfToolbar"));
    m_header->setDefaultOrder({QStringLiteral("open"), QStringLiteral("page-column"), QStringLiteral("previous-page"), QStringLiteral("next-page"),
                               QStringLiteral("page"), QStringLiteral("space"), QStringLiteral("search"), QStringLiteral("select-text"),
                               QStringLiteral("hand"), QStringLiteral("zoom"),
                               QStringLiteral("rotate-view-left"), QStringLiteral("rotate-view-right"), QStringLiteral("presentation"),
                               QStringLiteral("pages"), QStringLiteral("fill-sign"), QStringLiteral("print"), QStringLiteral("properties")});
    // what goes into the "…" menu of a narrow window, the first one first
    m_header->setOverflowOrder({QStringLiteral("rotate-view-left"), QStringLiteral("rotate-view-right"), QStringLiteral("presentation"),
                                QStringLiteral("properties"), QStringLiteral("select-text"), QStringLiteral("hand"),
                                QStringLiteral("previous-page"), QStringLiteral("next-page"), QStringLiteral("page-column"),
                                QStringLiteral("zoom"), QStringLiteral("open"), QStringLiteral("print")});
    addToolBar(Qt::TopToolBarArea, m_header);
    auto icon = [](const char *name) {
        return PaneroToolIcons::icon(QString::fromLatin1(name));
    };

    // Open…: Panero's file chooser in this window (TOOLS-SPEC §1.5); also the start page's button
    m_open = m_header->addCommand(QStringLiteral("open"), Group::Navigate, icon("document-open"), i18n("Open…"));
    m_open->setIconText(i18n("Open"));
    m_open->setShortcut(QKeySequence::Open);
    m_open->setToolTip(i18n("Open a PDF (Ctrl+O)"));
    connect(m_open, &QAction::triggered, this, &PaneroPdfWindow::chooseFile);
    if (auto *openButton = m_startPage->findChild<PaneroHeaderButton *>(QStringLiteral("pdfOpenButton"))) {
        openButton->setDefaultAction(m_open);
        openButton->setText(i18n("Open…"));
    }

    m_sideToggle = m_header->addCommand(QStringLiteral("page-column"), Group::Navigate, icon("panero-sidebar"), i18n("Page Column"));
    m_sideToggle->setCheckable(true);
    m_sideToggle->setChecked(pdfSettings().readEntry("Show Page Column", true));
    m_sideToggle->setShortcut(QKeySequence(Qt::Key_F9));
    m_side->setVisible(m_sideToggle->isChecked());
    connect(m_sideToggle, &QAction::toggled, this, [this](bool on) {
        m_side->setVisible(on);
        KConfigGroup settings = pdfSettings();
        settings.writeEntry("Show Page Column", on);
    });

    m_previous = m_header->addCommand(QStringLiteral("previous-page"), Group::Navigate, icon("pan-up-symbolic"), i18n("Previous Page"));
    m_previous->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp));
    connect(m_previous, &QAction::triggered, this, [this]() {
        goToPage(m_view->currentPage() - 1);
    });
    m_next = m_header->addCommand(QStringLiteral("next-page"), Group::Navigate, icon("pan-down-symbolic"), i18n("Next Page"));
    m_next->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown));
    connect(m_next, &QAction::triggered, this, [this]() {
        goToPage(m_view->currentPage() + 1);
    });

    // the page number: type one and press Enter
    auto *pageBox = new QWidget(m_header);
    auto *pageRow = new QHBoxLayout(pageBox);
    pageRow->setContentsMargins(4, 0, 4, 0);
    pageRow->setSpacing(6);
    m_pageField = new QLineEdit(pageBox);
    m_pageField->setObjectName(QStringLiteral("pdfPageField"));
    m_pageField->setAlignment(Qt::AlignCenter);
    m_pageField->setValidator(new QIntValidator(1, 99999, m_pageField));
    m_pageField->setFixedWidth(m_pageField->fontMetrics().horizontalAdvance(QStringLiteral("00000")) + 16);
    m_pageField->setAccessibleName(i18n("Page"));
    m_pageCount = new QLabel(pageBox);
    m_pageCount->setForegroundRole(QPalette::PlaceholderText);
    pageRow->addWidget(m_pageField);
    pageRow->addWidget(m_pageCount);
    connect(m_pageField, &QLineEdit::returnPressed, this, [this]() {
        goToPage(m_pageField->text().toInt() - 1);
        m_view->setFocus();
    });
    m_header->addWidgetCommand(QStringLiteral("page"), Group::Navigate, icon("document-open-recent"), i18n("Page Number"), pageBox);
    auto *goTo = new QAction(this);
    goTo->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    addAction(goTo);
    connect(goTo, &QAction::triggered, this, [this]() {
        m_pageField->setFocus();
        m_pageField->selectAll();
    });

    m_header->addSpaceCommand();

    // search: a field in the header (Ctrl+F); Enter and Shift+Enter move between hits
    m_searchField = new QLineEdit(m_header);
    m_searchField->setObjectName(QStringLiteral("pdfSearchField"));
    m_searchField->setPlaceholderText(i18n("Search"));
    m_searchField->setClearButtonEnabled(true);
    m_searchField->addAction(icon("edit-find"), QLineEdit::LeadingPosition);
    m_searchField->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    m_searchField->setMinimumWidth(110); // in a narrow window
    m_searchField->setMaximumWidth(180);
    connect(m_searchField, &QLineEdit::textChanged, this, [this]() {
        m_searchDelay.start();
    });
    connect(m_searchField, &QLineEdit::returnPressed, this, [this]() {
        if (m_searchDelay.isActive()) {
            m_searchDelay.stop();
            startSearch();
        } else {
            moveHit(QGuiApplication::keyboardModifiers() & Qt::ShiftModifier ? -1 : 1);
        }
    });
    m_header->addWidgetCommand(QStringLiteral("search"), Group::View, icon("edit-find"), i18n("Search"), m_searchField);
    auto *find = new QAction(this);
    find->setShortcut(QKeySequence::Find);
    addAction(find);
    connect(find, &QAction::triggered, this, [this]() {
        m_searchField->setFocus();
        m_searchField->selectAll();
    });
    auto *nextHit = new QAction(this);
    // F3 only: the platform's Find Next also holds Ctrl+G, which is Go to Page here
    nextHit->setShortcut(QKeySequence(Qt::Key_F3));
    addAction(nextHit);
    connect(nextHit, &QAction::triggered, this, [this]() {
        moveHit(1);
    });
    auto *previousHit = new QAction(this);
    previousHit->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3));
    addAction(previousHit);
    connect(previousHit, &QAction::triggered, this, [this]() {
        moveHit(-1);
    });

    // Select Text and Hand, as in Adobe Reader (the owner's wish on 0.8.0~dev.1): what the
    // left button does on the pages. V and H switch; the middle button always moves them.
    auto *pointers = new QActionGroup(this);
    QAction *selectText = m_header->addCommand(QStringLiteral("select-text"), Group::View, icon("panero-select"), i18n("Select Text"));
    selectText->setToolTip(i18n("Select Text (V): drag over the text to select it"));
    selectText->setShortcut(QKeySequence(Qt::Key_V));
    QAction *hand = m_header->addCommand(QStringLiteral("hand"), Group::View, icon("panero-hand"), i18n("Hand"));
    hand->setToolTip(i18n("Hand (H): drag to move the pages"));
    hand->setShortcut(QKeySequence(Qt::Key_H));
    for (QAction *pointer : {selectText, hand}) {
        pointer->setCheckable(true);
        pointers->addAction(pointer);
    }
    const bool handChosen = pdfSettings().readEntry("Pointer", QString()) == QLatin1String("hand");
    m_view->setPointer(handChosen ? PaneroPdfView::Pointer::Hand : PaneroPdfView::Pointer::Select);
    (handChosen ? hand : selectText)->setChecked(true);
    connect(selectText, &QAction::triggered, this, [this]() {
        m_view->setPointer(PaneroPdfView::Pointer::Select);
    });
    connect(hand, &QAction::triggered, this, [this]() {
        m_view->setPointer(PaneroPdfView::Pointer::Hand);
    });
    connect(m_view, &PaneroPdfView::pointerChanged, this, [this, selectText, hand]() {
        const bool onHand = m_view->pointer() == PaneroPdfView::Pointer::Hand;
        (onHand ? hand : selectText)->setChecked(true);
        KConfigGroup settings = pdfSettings();
        settings.writeEntry("Pointer", onHand ? "hand" : "select");
        settings.sync();
    });

    // zoom: − · the level ⌄ · + (K-4); the menu has Fit Width, Fit Page and sizes
    m_zoomOut = new QAction(icon("zoom-out"), i18n("Zoom Out"), this);
    m_zoomOut->setShortcuts({QKeySequence::ZoomOut, QKeySequence(Qt::Key_Minus)});
    m_zoomIn = new QAction(icon("zoom-in"), i18n("Zoom In"), this);
    m_zoomIn->setShortcuts({QKeySequence::ZoomIn, QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
    m_fitWidth = new QAction(i18n("Fit Width"), this);
    m_fitWidth->setShortcut(QKeySequence(Qt::Key_W));
    m_fitPage = new QAction(icon("zoom-fit-best"), i18n("Fit Page"), this);
    m_fitPage->setShortcut(QKeySequence(Qt::Key_0));
    auto *actual = new QAction(i18n("Actual Size (100%)"), this);
    actual->setShortcut(QKeySequence(Qt::Key_1));
    addActions({m_zoomOut, m_zoomIn, m_fitWidth, m_fitPage, actual});
    connect(m_zoomOut, &QAction::triggered, m_view, &PaneroPdfView::zoomOut);
    connect(m_zoomIn, &QAction::triggered, m_view, &PaneroPdfView::zoomIn);
    connect(m_fitWidth, &QAction::triggered, this, [this]() {
        m_view->setFit(PaneroPdfView::Fit::Width);
    });
    connect(m_fitPage, &QAction::triggered, this, [this]() {
        m_view->setFit(PaneroPdfView::Fit::Page);
    });
    connect(actual, &QAction::triggered, this, [this]() {
        m_view->setZoom(1.0);
    });
    m_zoomButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, m_header);
    m_zoomButton->setObjectName(QStringLiteral("pdfZoomButton"));
    // a magnifier above the zoom level when labels show (as in Photos)
    m_zoomButton->setIcon(paneroUniformIcon(icon("system-search")));
    m_zoomButton->setMinimumWidth(m_zoomButton->fontMetrics().horizontalAdvance(i18n("Fit Width")) + 34);
    m_zoomButton->setAccessibleName(i18n("Zoom"));
    m_zoomButton->setPopupMode(QToolButton::InstantPopup);
    KAcceleratorManager::setNoAccel(m_zoomButton);
    auto *zoomMenu = new QMenu(m_zoomButton);
    zoomMenu->addActions({m_fitWidth, m_fitPage, actual});
    zoomMenu->addSeparator();
    for (int percent : {50, 75, 150, 200, 400}) {
        QAction *size = zoomMenu->addAction(i18n("%1%", percent));
        connect(size, &QAction::triggered, this, [this, percent]() {
            m_view->setZoom(percent / 100.0);
        });
    }
    m_zoomButton->setMenu(zoomMenu);
    m_zoomButton->follow(m_header);
    m_header->addWidgetCommand(QStringLiteral("zoom"), Group::View, icon("zoom-in"), i18n("Zoom"),
                               new PaneroZoomGroup(m_zoomOut, m_zoomButton, m_zoomIn, m_header));

    QAction *rotateLeft = m_header->addCommand(QStringLiteral("rotate-view-left"), Group::View, icon("object-rotate-left"), i18n("Rotate View Left"));
    rotateLeft->setToolTip(i18n("Rotate the view to the left (the file stays as it is)"));
    rotateLeft->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(rotateLeft, &QAction::triggered, this, [this]() {
        m_view->rotateView(-1);
    });
    QAction *rotateRight = m_header->addCommand(QStringLiteral("rotate-view-right"), Group::View, icon("object-rotate-right"), i18n("Rotate View Right"));
    rotateRight->setToolTip(i18n("Rotate the view to the right (the file stays as it is)"));
    rotateRight->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(rotateRight, &QAction::triggered, this, [this]() {
        m_view->rotateView(1);
    });

    m_presentation = m_header->addCommand(QStringLiteral("presentation"), Group::View, icon("view-fullscreen"), i18n("Presentation"));
    m_presentation->setToolTip(i18n("Show one page per screen (F5)"));
    m_presentation->setShortcuts({QKeySequence(Qt::Key_F5), QKeySequence(Qt::Key_F11)});
    connect(m_presentation, &QAction::triggered, this, &PaneroPdfWindow::presentation);

    // Pages is the tool's mode, an accent button as Edit in Photos (mockup "pages").
    m_pagesAction = new QAction(paneroUniformIcon(icon("view-pages-overview")), i18n("Pages"), this);
    m_pagesAction->setToolTip(i18n("Turn, take out, move and insert pages"));
    m_pagesAction->setEnabled(false);
    connect(m_pagesAction, &QAction::triggered, this, &PaneroPdfWindow::beginPages);
    auto *pagesButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_header);
    pagesButton->setObjectName(QStringLiteral("pdfPagesButton"));
    pagesButton->setDefaultAction(m_pagesAction);
    pagesButton->follow(m_header);
    m_header->addWidgetCommand(QStringLiteral("pages"), Group::Change, m_pagesAction->icon(), i18n("Pages"), pagesButton);
    if (tracing()) {
        QTimer::singleShot(1500, pagesButton, [pagesButton]() {
            const QPoint centre = pagesButton->mapToGlobal(pagesButton->rect().center());
            qInfo("ui: pdf header pages=%d,%d", centre.x(), centre.y());
        });
    }

    // Fill & Sign is a mode too: an accent button with its name beside Pages (the owner's
    // Q2 on 0.10.0~dev.1, D-066; filling a form is a main reason to open a PDF).
    m_fillAction = new QAction(paneroUniformIcon(icon("panero-fill-sign")), i18n("Fill & Sign"), this);
    m_fillAction->setIconText(i18nc("@action the header button; && shows one &", "Fill && Sign"));
    m_fillAction->setToolTip(i18n("Fill in a form, sign, highlight and add notes"));
    m_fillAction->setEnabled(false);
    connect(m_fillAction, &QAction::triggered, this, &PaneroPdfWindow::beginFill);
    auto *fillButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_header);
    fillButton->setObjectName(QStringLiteral("pdfFillButton"));
    fillButton->setDefaultAction(m_fillAction);
    fillButton->follow(m_header);
    m_header->addWidgetCommand(QStringLiteral("fill-sign"), Group::Change, m_fillAction->icon(), i18n("Fill & Sign"), fillButton);
    if (tracing()) {
        QTimer::singleShot(1500, fillButton, [this, fillButton]() {
            const QPoint centre = fillButton->mapToGlobal(fillButton->rect().center());
            qInfo("ui: pdf header fill=%d,%d overflow=%d", centre.x(), centre.y(), m_header->overflowing().size());
        });
    }

    m_print = m_header->addCommand(QStringLiteral("print"), Group::Output, icon("document-print"), i18n("Print…"));
    m_print->setIconText(i18n("Print"));
    m_print->setToolTip(i18n("Print this PDF (Ctrl+P)"));
    m_print->setShortcut(QKeySequence::Print);
    connect(m_print, &QAction::triggered, this, [this]() {
        // In Print mode Ctrl+P prints.
        if (m_printMode && m_printMode->isActive())
            m_printMode->print();
        else
            beginPrint();
    });

    QAction *properties = m_header->addCommand(QStringLiteral("properties"), Group::Details, icon("dialog-information"), i18n("Properties"));
    properties->setShortcut(QKeySequence(Qt::Key_I));
    connect(properties, &QAction::triggered, this, &PaneroPdfWindow::showProperties);

    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, &PaneroPdfWindow::escape);

    m_documentActions = {m_previous, m_next, m_zoomIn, m_zoomOut, m_fitWidth, m_fitPage, actual, rotateLeft, rotateRight,
                         m_presentation, m_print, properties, find, nextHit, previousHit, goTo};
    m_readingActions = {m_sideToggle, rotateLeft, rotateRight, m_presentation, properties, find, nextHit, previousHit};
    m_zoomButton->setEnabled(false);
    m_header->restoreCommands();
    KAcceleratorManager::setNoAccel(m_header);
}

void PaneroPdfWindow::buildSideColumn()
{
    m_side = new QWidget(m_reader);
    m_side->setObjectName(QStringLiteral("pdfSideColumn"));
    m_side->setAutoFillBackground(true);
    m_side->setBackgroundRole(QPalette::Window);
    auto *column = new QVBoxLayout(m_side);
    column->setContentsMargins(6, 6, 0, 0);
    column->setSpacing(6);
    m_sideChoice = new PaneroSegmented(m_side);
    m_sideChoice->addOption(i18n("Pages"));
    m_sideChoice->addOption(i18n("Outline"), i18n("The file's chapters and sections"));
    m_sideChoice->setCurrent(0);
    column->addWidget(m_sideChoice, 0, Qt::AlignHCenter);
    m_sideStack = new QStackedWidget(m_side);
    m_pages = new PaneroPdfPageColumn(m_sideStack);
    paneroThinScrollBars(m_pages);
    m_outline = new QTreeWidget(m_sideStack);
    m_outline->setObjectName(QStringLiteral("pdfOutline"));
    m_outline->setHeaderHidden(true);
    m_outline->setFrameShape(QFrame::NoFrame);
    m_outline->setFocusPolicy(Qt::NoFocus);
    m_outline->setColumnCount(1);
    m_outline->header()->setStretchLastSection(true);
    m_outline->setTextElideMode(Qt::ElideRight);
    paneroThinScrollBars(m_outline);
    m_sideStack->addWidget(m_pages);
    m_sideStack->addWidget(m_outline);
    column->addWidget(m_sideStack, 1);
    m_side->setFixedWidth(m_pages->width() + 6);
    connect(m_sideChoice, &PaneroSegmented::currentChanged, m_sideStack, &QStackedWidget::setCurrentIndex);
    connect(m_outline, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
        const int page = item->data(0, Qt::UserRole).toInt();
        if (page >= 0) {
            m_view->goToPage(page, item->data(0, Qt::UserRole + 1).toReal());
            m_view->setFocus();
        }
    });
}

void PaneroPdfWindow::buildStartPage()
{
    m_startPage = new QWidget(m_stack);
    m_startPage->setObjectName(QStringLiteral("pdfStartPage"));
    auto *outer = new QVBoxLayout(m_startPage);
    outer->setContentsMargins(40, 40, 40, 40);
    outer->setSpacing(10);
    outer->addStretch(1);
    auto *title = new QLabel(i18n("Panero PDF"), m_startPage);
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.6);
    big.setBold(true);
    title->setFont(big);
    title->setAlignment(Qt::AlignCenter);
    outer->addWidget(title);
    // Open…: Panero's file chooser in this window (TOOLS-SPEC §1.5)
    // (its action is the header's command "open", made in buildHeader())
    auto *openButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_startPage);
    openButton->setObjectName(QStringLiteral("pdfOpenButton"));
    openButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    outer->addSpacing(6);
    outer->addWidget(openButton, 0, Qt::AlignHCenter);
    outer->addSpacing(10);
    m_recentHint = new QLabel(m_startPage);
    m_recentHint->setAlignment(Qt::AlignCenter);
    m_recentHint->setWordWrap(true);
    m_recentHint->setForegroundRole(QPalette::PlaceholderText);
    outer->addWidget(m_recentHint);
    m_recent = new QListWidget(m_startPage);
    m_recent->setObjectName(QStringLiteral("pdfRecentFiles"));
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setMaximumWidth(560);
    m_recent->setIconSize(QSize(22, 22));
    outer->addWidget(m_recent, 0, Qt::AlignHCenter);
    // the tool's own history, which the user can clear (TOOLS-SPEC §1.5)
    auto *clear = new QPushButton(i18n("Clear the List"), m_startPage);
    clear->setObjectName(QStringLiteral("pdfClearRecent"));
    clear->setFlat(true);
    clear->setCursor(Qt::PointingHandCursor);
    clear->setToolTip(i18n("Forget the recent files and the pages they were left at; the files stay"));
    m_clearRecent = clear;
    outer->addWidget(clear, 0, Qt::AlignHCenter);
    outer->addStretch(2);
    m_stack->addWidget(m_startPage);

    connect(clear, &QPushButton::clicked, this, [this]() {
        KConfigGroup settings = pdfSettings();
        settings.deleteEntry("Recent Files");
        settings.deleteEntry("Chooser Folders");
        pageSettings().deleteGroup();
        pdfSettings().sync();
        if (tracing())
            qInfo("ui: pdf recent cleared");
        fillRecent();
    });
    // through the plugin: a file another tab shows is shown there, else it opens here
    const auto openRecent = [this](QListWidgetItem *item) {
        const QString file = item->data(Qt::UserRole).toString();
        if (s_opener)
            s_opener(file);
        else
            openFile(file);
    };
    connect(m_recent, &QListWidget::itemActivated, this, openRecent);
    connect(m_recent, &QListWidget::itemClicked, this, openRecent);
    PaneroRecentFiles::fillWhenShown(m_startPage, [this]() { fillRecent(); });
    if (tracing()) {
        QTimer::singleShot(1500, openButton, [openButton, clear]() {
            if (!openButton->isVisible())
                return;
            const QPoint open = openButton->mapToGlobal(openButton->rect().center());
            const QPoint forget = clear->mapToGlobal(clear->rect().center());
            qInfo("ui: pdf start open=%d,%d clear=%d,%d", open.x(), open.y(), forget.x(), forget.y());
        });
    }
}

void PaneroPdfWindow::fillRecent()
{
    m_recent->clear();
    for (const QString &file : recentFiles()) {
        if (m_recent->count() == 12)
            break;
        auto *item = new QListWidgetItem(QIcon::fromTheme(QStringLiteral("application-pdf")), QFileInfo(file).fileName(), m_recent);
        item->setToolTip(file);
        item->setData(Qt::UserRole, file);
    }
    showRecent();
    PaneroRecentFiles::dropGone(m_recent, [this]() { showRecent(); });
}

void PaneroPdfWindow::showRecent()
{
    const int shown = m_recent->count();
    m_recent->setVisible(shown > 0);
    m_clearRecent->setVisible(shown > 0);
    m_recent->setFixedHeight(qMin(shown, 12) * (m_recent->sizeHintForRow(0) + 2) + 8);
    m_recentHint->setText(shown > 0 ? i18n("Recent files:") : i18n("Or select a PDF in Panero and press F3."));
    if (tracing())
        qInfo("ui: pdf recent %d", shown);
}

void PaneroPdfWindow::chooseFile()
{
    if (PaneroFileChooser::isOpen(this) || (m_pagesMode && m_pagesMode->isActive()) || (m_fillMode && m_fillMode->isActive()))
        return;
    PaneroFileChooser::Request request;
    request.title = i18n("Open a PDF");
    request.action = i18n("Open");
    request.nameFilters = QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")};
    request.startFolder = m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
    request.settingsGroup = QStringLiteral("PDF");
    QPointer<PaneroPdfWindow> self(this);
    PaneroFileChooser::choose(this, request, [self](const QStringList &paths) {
        if (!self)
            return;
        if (!paths.isEmpty()) {
            // another file comes into a tab of its own (or the tab that already shows it)
            if (self->m_document && s_opener)
                s_opener(paths.first());
            else
                self->openFile(paths.first());
        } else if (self->m_document)
            self->m_view->setFocus();
    });
}

// ---- opening ----------------------------------------------------------------

QStringList PaneroPdfWindow::recentFiles()
{
    return pdfSettings().readEntry("Recent Files", QStringList());
}

void PaneroPdfWindow::openFile(const QString &path, int page, bool print)
{
    endPrint();
    endPages();
    endFill();
    rememberPage();
    stopSearch();
    m_whenOpen = print ? After::Print : After::Nothing;
    m_readAgain = false;
    load(QFileInfo(path).absoluteFilePath(), QByteArray(), page);
}

void PaneroPdfWindow::load(const QString &path, const QByteArray &password, int page)
{
    const quint64 generation = ++m_loadGeneration;
    m_openTimer.start();
    m_firstPageShown = false;
    m_opening = path;
    setWindowFilePath(path); // the tab's tooltip
    setWindowTitle(QFileInfo(path).fileName());
    m_status->nameLabel()->setText(QFileInfo(path).fileName());
    m_status->factsLabel()->setText(i18n("Opening…"));
    auto *watcher = new QFutureWatcher<Opened>(this);
    connect(watcher, &QFutureWatcher<Opened>::finished, this, [this, watcher, generation, path, page]() {
        watcher->deleteLater();
        if (generation != m_loadGeneration)
            return;
        const Opened opened = watcher->result();
        if (tracing())
            qInfo("ui: pdf opened %s status=%d pages=%d outline=%d in %lld ms", qPrintable(QFileInfo(path).fileName()), int(opened.status),
                  opened.document ? opened.document->pageCount() : 0, opened.document ? int(opened.document->outline().size()) : 0,
                  static_cast<long long>(opened.milliseconds));
        loaded(opened.document, opened.status, opened.original, path, opened.password, page);
    });
    watcher->setFuture(QtConcurrent::run([path, password]() {
        QElapsedTimer timer;
        timer.start();
        Opened opened;
        opened.original = PaneroSafeWriter::snapshot(path); // before it is read: a later version is noticed (3-5)
        opened.document = PaneroPdfDocument::open(path, password, &opened.status, &opened.password);
        opened.milliseconds = timer.elapsed();
        return opened;
    }));
}

void PaneroPdfWindow::loaded(const std::shared_ptr<PaneroPdfDocument> &document, PaneroPdfDocument::Status status,
                             const PaneroSafeWriter::Original &original, const QString &path, const QByteArray &password, int page)
{
    const QString name = QFileInfo(path).fileName();
    m_opening.clear();
    if (status == PaneroPdfDocument::Status::NeedsPassword || status == PaneroPdfDocument::Status::WrongPassword) {
        // Panero's pop-up asks; the password is kept only for opening (never saved)
        const bool wrong = status == PaneroPdfDocument::Status::WrongPassword;
        PaneroPopup popup(this, wrong ? PaneroPopup::Warning : PaneroPopup::Question,
                          wrong ? i18n("Wrong password for “%1”", name) : i18n("“%1” is protected", name),
                          i18n("Enter its password to open it."));
        auto *field = new QLineEdit(&popup);
        field->setObjectName(QStringLiteral("pdfPasswordField"));
        field->setEchoMode(QLineEdit::Password);
        field->setAccessibleName(i18n("Password"));
        popup.addContent(field);
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel); // never 0: PaneroPopup takes 0 for no answer
        popup.addButton(i18n("Open"), QIcon(), 1, PaneroPopup::Primary);
        popup.setDefaultResult(1);
        popup.setInitialFocus(field);
        if (popup.run() == 1 && !field->text().isEmpty()) {
            QByteArray typed = field->text().toUtf8();
            field->clear();
            load(path, typed, page);
            typed.fill('\0');
            return;
        }
        m_message->setText(i18n("“%1” is protected with a password.", name));
        m_stack->setCurrentWidget(m_document ? m_reader : m_message);
        if (m_document) {
            setWindowFilePath(m_path);
            setWindowTitle(QFileInfo(m_path).fileName());
        }
        updateStatus();
        return;
    }
    if (status != PaneroPdfDocument::Status::Ok || !document) {
        m_whenOpen = After::Nothing;
        m_readAgain = false;
        m_message->setText(i18n("“%1” could not be opened. It is not a PDF file, or it is damaged.", name));
        if (!m_document) {
            m_stack->setCurrentWidget(m_message);
            m_status->factsLabel()->clear();
        } else {
            setWindowFilePath(m_path);
            setWindowTitle(QFileInfo(m_path).fileName());
            PaneroPopup popup(this, PaneroPopup::Error, i18n("“%1” could not be opened", name),
                              i18n("It is not a PDF file, or it is damaged."));
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
            updateStatus();
        }
        return;
    }

    m_path = path;
    m_original = original;
    m_document = document;
    m_password.fill('\0');
    m_password = password;
    m_view->setDocument(document);
    m_pages->setDocument(document);
    showOutline();
    m_pageCount->setText(i18nc("@label the page count after the page field", "of %1", document->pageCount()));
    for (QAction *action : qAsConst(m_documentActions))
        action->setEnabled(true);
    m_zoomButton->setEnabled(true);
    m_searchField->setEnabled(true);
    m_pageField->setEnabled(true);
    // the pages of a protected PDF are not changed (it would be saved without its protection)
    m_pagesAction->setEnabled(password.isEmpty());
    m_pagesAction->setToolTip(password.isEmpty() ? i18n("Turn, take out, move and insert pages")
                                                 : i18n("The pages of a protected PDF cannot be changed"));
    m_fillAction->setEnabled(password.isEmpty());
    m_fillAction->setToolTip(password.isEmpty() ? i18n("Fill in a form, sign, highlight and add notes")
                                                : i18n("A protected PDF cannot be filled or signed in Panero"));
    m_stack->setCurrentWidget(m_reader);
    m_view->setFocus();

    int start = page;
    if (start < 0)
        start = pageSettings().readEntry(pageKey(path), 1) - 1;
    start = qBound(0, start, document->pageCount() - 1);
    // the layout needs the window's size: go there once it is shown
    QTimer::singleShot(0, this, [this, start]() {
        goToPage(start);
    });
    pageChanged(start);

    KConfigGroup settings = pdfSettings();
    QStringList recent = settings.readEntry("Recent Files", QStringList());
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > RecentLimit) {
        KConfigGroup pages = pageSettings();
        pages.deleteEntry(pageKey(recent.takeLast()));
    }
    settings.writeEntry("Recent Files", recent);
    settings.sync();
    updateZoomButton();
    updateStatus();
    const After after = m_whenOpen;
    m_whenOpen = After::Nothing;
    QTimer::singleShot(0, this, [this, after]() {
        switch (after) {
        case After::Nothing:
            break;
        case After::Print:
            beginPrint();
            break;
        case After::Pages:
            beginPages();
            break;
        case After::Fill:
            beginFill();
            break;
        }
        if (m_readAgain)
            m_notice->showMessage(i18n("“%1” was changed by another program, so it was read again.", QFileInfo(m_path).fileName()));
        else if (after == After::Nothing)
            offerUnsaved();
        m_readAgain = false;
    });
}

void PaneroPdfWindow::offerUnsaved()
{
    const bool pages = !PaneroUnsaved::find(QStringLiteral("pdf-pages"), m_original).isEmpty();
    if (!m_password.isEmpty() || (!pages && PaneroUnsaved::find(QStringLiteral("pdf-fill"), m_original).isEmpty()))
        return;
    m_notice->showMessage(i18n("Your changes to “%1” were not saved when Panero ended.", QFileInfo(m_path).fileName()), i18n("Continue"), [this, pages]() {
        if (pages)
            beginPages();
        else
            beginFill();
    });
}

bool PaneroPdfWindow::readAgainIfChanged(After after)
{
    if (m_readAgain || !PaneroSafeWriter::changed(m_original)) // (just read: Save looks once more)
        return false;
    const QString name = QFileInfo(m_path).fileName();
    if (!QFileInfo::exists(m_path)) {
        if (tracing())
            qInfo("ui: pdf file gone %s", qPrintable(name));
        PaneroPopup popup(this, PaneroPopup::Error, i18n("“%1” is no longer there", name), i18n("Another program moved, renamed or deleted it."));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
        return true;
    }
    if (tracing())
        qInfo("ui: pdf changed outside, read again %s", qPrintable(name));
    m_whenOpen = after;
    m_readAgain = true;
    load(m_path, m_password, m_view->currentPage());
    return true;
}

void PaneroPdfWindow::openInPages(const QString &path)
{
    openFile(path, -1, false);
    m_whenOpen = After::Pages;
}

void PaneroPdfWindow::showOutline()
{
    m_outline->clear();
    const QList<PaneroPdfDocument::OutlineItem> outline = m_document ? m_document->outline() : QList<PaneroPdfDocument::OutlineItem>();
    std::function<void(QTreeWidgetItem *, const QList<PaneroPdfDocument::OutlineItem> &)> add;
    add = [this, &add](QTreeWidgetItem *parent, const QList<PaneroPdfDocument::OutlineItem> &items) {
        for (const PaneroPdfDocument::OutlineItem &entry : items) {
            auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_outline);
            item->setText(0, entry.title);
            item->setToolTip(0, entry.page >= 0 ? i18n("%1 (page %2)", entry.title, entry.page + 1) : entry.title);
            item->setData(0, Qt::UserRole, entry.page);
            item->setData(0, Qt::UserRole + 1, entry.top);
            add(item, entry.children);
        }
    };
    add(nullptr, outline);
    m_sideChoice->setEnabled(!outline.isEmpty());
    if (outline.isEmpty())
        m_sideChoice->setCurrent(0);
    m_sideStack->setCurrentIndex(outline.isEmpty() ? 0 : m_sideStack->currentIndex());
}

// ---- state --------------------------------------------------------------

void PaneroPdfWindow::goToPage(int page)
{
    if (!m_document)
        return;
    m_view->goToPage(qBound(0, page, m_document->pageCount() - 1));
}

void PaneroPdfWindow::traceGeometry()
{
    if (!tracing() || !m_document)
        return;
    const int page = m_view->currentPage();
    const QRect r = m_view->globalPageRect(page);
    qInfo("ui: pdf geometry page=%d x=%d y=%d w=%d h=%d zoom=%d turn=%d", page + 1, r.x(), r.y(), r.width(), r.height(), m_view->zoomPercent(),
          m_view->viewRotation());
}

void PaneroPdfWindow::pageChanged(int page)
{
    if (tracing())
        qInfo("ui: pdf page %d", page + 1);
    if (!m_pageField->hasFocus())
        m_pageField->setText(QString::number(page + 1));
    m_pages->setCurrentPage(page);
    m_previous->setEnabled(m_document && page > 0);
    m_next->setEnabled(m_document && page + 1 < m_document->pageCount());
    updateStatus();
}

void PaneroPdfWindow::updateZoomButton()
{
    QString text;
    switch (m_view->fit()) {
    case PaneroPdfView::Fit::Width:
        text = i18n("Fit Width");
        break;
    case PaneroPdfView::Fit::Page:
        text = i18n("Fit Page");
        break;
    default:
        text = i18n("%1%", m_view->zoomPercent());
    }
    m_zoomButton->setText(text);
    m_zoomButton->setToolTip(i18n("Zoom: %1%", m_view->zoomPercent()));
}

void PaneroPdfWindow::updateStatus()
{
    if (!m_document) {
        if (m_path.isEmpty() && m_stack->currentWidget() == m_startPage) {
            m_status->nameLabel()->clear();
            m_status->factsLabel()->clear();
        }
        return;
    }
    m_status->nameLabel()->setText(QFileInfo(m_path).fileName());
    QStringList facts;
    facts << i18n("Page %1 of %2", m_view->currentPage() + 1, m_document->pageCount());
    facts << i18n("%1%", m_view->zoomPercent());
    if (!m_searchField->text().trimmed().isEmpty()) {
        int total = 0, before = 0;
        for (auto it = m_hits.constBegin(); it != m_hits.constEnd(); ++it) {
            if (it.key() < m_hitPage)
                before += it.value().size();
            total += it.value().size();
        }
        if (total == 0)
            facts << (m_searching ? i18n("Searching…") : i18n("Not found"));
        else if (m_hitPage >= 0)
            facts << i18n("Match %1 of %2", before + m_hitIndex + 1, total) + (m_searching ? QStringLiteral(" …") : QString());
        else
            facts << i18np("1 match", "%1 matches", total);
    }
    m_status->factsLabel()->setText(facts.join(QStringLiteral("  ·  ")));
}

void PaneroPdfWindow::rememberPage()
{
    if (m_path.isEmpty() || !m_document)
        return;
    KConfigGroup pages = pageSettings();
    pages.writeEntry(pageKey(m_path), m_view->currentPage() + 1);
    pages.sync();
}

void PaneroPdfWindow::closeEvent(QCloseEvent *event)
{
    if (m_pagesMode && m_pagesMode->isActive()) {
        // a save in progress finishes first; changes are not lost without asking
        if (!m_pagesMode->confirmLeave()) {
            event->ignore();
            return;
        }
        endPages();
    }
    if (m_fillMode && m_fillMode->isActive()) {
        if (!m_fillMode->confirmLeave()) {
            event->ignore();
            return;
        }
        endFill();
    }
    rememberPage();
    stopSearch();
    endPrint();
    m_password.fill('\0');
    m_password.clear();
    QMainWindow::closeEvent(event);
}

void PaneroPdfWindow::beginPrint()
{
    if (!m_document || (m_printMode && m_printMode->isActive()) || (m_pagesMode && m_pagesMode->isActive())
        || (m_fillMode && m_fillMode->isActive()) || readAgainIfChanged(After::Print))
        return;
    if (!m_printMode) {
        m_printMode = new PaneroPdfPrintMode(this);
        m_reader->layout()->addWidget(m_printMode->panel());
        connect(m_printMode, &PaneroPdfPrintMode::leaveRequested, this, &PaneroPdfWindow::endPrint);
        connect(m_printMode, &PaneroPdfPrintMode::printedPagesChanged, m_view, &PaneroPdfView::setPrintedPages);
        connect(m_view, &PaneroPdfView::currentPageChanged, m_printMode, [this](int page) {
            m_printMode->setCurrentPage(page + 1);
        });
    }
    m_header->hide();
    m_side->hide();
    for (QAction *action : qAsConst(m_readingActions))
        action->setEnabled(false);
    m_searchField->setEnabled(false);
    m_printMode->begin(m_path, m_document->pageCount(), m_view->currentPage() + 1, m_password);
}

void PaneroPdfWindow::endPrint()
{
    if (!m_printMode || !m_printMode->isActive())
        return;
    m_printMode->end();
    m_header->show();
    m_side->setVisible(m_sideToggle->isChecked());
    const bool open = m_document != nullptr;
    for (QAction *action : qAsConst(m_readingActions))
        action->setEnabled(open || action == m_sideToggle);
    m_searchField->setEnabled(open);
    m_view->setFocus();
}

void PaneroPdfWindow::setHost(PaneroToolHost *host)
{
    s_host = host;
}

void PaneroPdfWindow::setOpener(const std::function<void(const QString &)> &opener)
{
    s_opener = opener;
}

void PaneroPdfWindow::beginPages()
{
    if (!m_document || !m_password.isEmpty() || (m_pagesMode && m_pagesMode->isActive()) || (m_fillMode && m_fillMode->isActive()))
        return;
    endPrint();
    stopSearch();
    if (readAgainIfChanged(After::Pages))
        return;
    if (!m_pagesMode) {
        m_pagesMode = new PaneroPdfPagesMode(this, s_host);
        m_stack->addWidget(m_pagesMode->page());
        connect(m_pagesMode, &PaneroPdfPagesMode::leaveRequested, this, &PaneroPdfWindow::endPages);
        connect(m_pagesMode, &PaneroPdfPagesMode::factsChanged, this, [this](const QString &facts) {
            m_status->factsLabel()->setText(facts);
        });
        connect(m_pagesMode, &PaneroPdfPagesMode::created, this, [this](const QStringList &files, const QString &message) {
            // Extract and Split: new files; this one stays open in Pages
            const QString file = files.value(0);
            m_notice->showMessage(message, files.size() == 1 && s_opener ? i18n("Open") : QString(), [file]() {
                if (s_opener)
                    s_opener(file);
            });
        });
        connect(m_pagesMode, &PaneroPdfPagesMode::message, this, [this](const QString &text) {
            m_notice->showMessage(text);
        });
        connect(m_pagesMode, &PaneroPdfPagesMode::savedCopy, this, [this](const QString &path, int page, const QString &message) {
            endPages();
            openFile(path, page);
            m_notice->showMessage(message);
        });
        connect(m_pagesMode, &PaneroPdfPagesMode::saved, this, [this](const QString &path, int page, const QString &message) {
            endPages();
            openFile(path, page);
            m_notice->showMessage(message, m_hostUndo ? i18n("Undo") : QString(), [this]() {
                if (m_hostUndo)
                    m_hostUndo->trigger();
            });
        });
    }
    m_header->hide();
    for (QAction *action : qAsConst(m_documentActions))
        action->setEnabled(false);
    m_sideToggle->setEnabled(false);
    m_pagesAction->setEnabled(false);
    m_fillAction->setEnabled(false);
    m_searchField->setEnabled(false);
    m_pageField->setEnabled(false);
    // Ctrl+Z belongs to the mode's own Undo while it is open
    if (m_hostUndo)
        m_hostUndo->setShortcut(QKeySequence());
    m_stack->setCurrentWidget(m_pagesMode->page());
    m_status->nameLabel()->setText(i18nc("@info status line in the Pages mode", "%1 · Pages", QFileInfo(m_path).fileName()));
    m_pagesMode->begin(m_path, m_original, m_document, m_view->currentPage());
    if (PaneroSafeWriter::readOnly(m_original.path))
        m_notice->showMessage(i18n("“%1” is read-only: Extract and Split work, changes cannot be saved in it.", QFileInfo(m_path).fileName()));
}

void PaneroPdfWindow::endPages()
{
    if (!m_pagesMode || !m_pagesMode->isActive())
        return;
    m_pagesMode->end();
    m_header->show();
    const bool open = m_document != nullptr;
    for (QAction *action : qAsConst(m_documentActions))
        action->setEnabled(open);
    m_sideToggle->setEnabled(true);
    m_pagesAction->setEnabled(open && m_password.isEmpty());
    m_fillAction->setEnabled(open && m_password.isEmpty());
    m_searchField->setEnabled(open);
    m_pageField->setEnabled(open);
    if (m_hostUndo)
        m_hostUndo->setShortcut(QKeySequence::Undo);
    m_stack->setCurrentWidget(open ? m_reader : m_startPage);
    m_status->nameLabel()->setText(QFileInfo(m_path).fileName());
    updateStatus();
    m_view->setFocus();
}

void PaneroPdfWindow::beginFill()
{
    if (!m_document || !m_password.isEmpty() || (m_pagesMode && m_pagesMode->isActive()) || (m_fillMode && m_fillMode->isActive()))
        return;
    endPrint();
    stopSearch();
    if (readAgainIfChanged(After::Fill))
        return;
    if (!m_fillMode) {
        m_fillMode = new PaneroPdfFillMode(this, m_view, s_host);
        m_reader->layout()->addWidget(m_fillMode->panel());
        connect(m_fillMode, &PaneroPdfFillMode::leaveRequested, this, &PaneroPdfWindow::endFill);
        connect(m_fillMode, &PaneroPdfFillMode::message, this, [this](const QString &text) {
            m_notice->showMessage(text);
        });
        connect(m_fillMode, &PaneroPdfFillMode::savedCopy, this, [this](const QString &path, int page, const QString &message) {
            endFill();
            openFile(path, page);
            m_notice->showMessage(message);
        });
        connect(m_fillMode, &PaneroPdfFillMode::saved, this, [this](const QString &path, int page, const QString &message) {
            endFill();
            openFile(path, page);
            m_notice->showMessage(message, m_hostUndo ? i18n("Undo") : QString(), [this]() {
                if (m_hostUndo)
                    m_hostUndo->trigger();
            });
        });
    }
    m_header->hide();
    m_side->hide();
    // the pages stay: moving through them and zooming still work
    for (QAction *action : qAsConst(m_readingActions))
        action->setEnabled(false);
    m_print->setEnabled(false);
    m_pagesAction->setEnabled(false);
    m_fillAction->setEnabled(false);
    m_searchField->setEnabled(false);
    // Ctrl+Z belongs to the mode's own Undo while it is open
    if (m_hostUndo)
        m_hostUndo->setShortcut(QKeySequence());
    // fields and signatures are placed on the page as it is, unturned
    m_rotationBeforeFill = m_view->viewRotation();
    if (m_rotationBeforeFill != 0)
        m_view->rotateView(-m_rotationBeforeFill);
    m_view->clearSelection();
    m_status->nameLabel()->setText(i18nc("@info status line in the Fill & Sign mode", "%1 · Fill & Sign", QFileInfo(m_path).fileName()));
    m_fillMode->begin(m_path, m_original, m_document);
    if (PaneroSafeWriter::readOnly(m_original.path))
        m_notice->showMessage(i18n("“%1” is read-only: changes cannot be saved in it.", QFileInfo(m_path).fileName()));
    m_view->setFocus();
}

void PaneroPdfWindow::endFill()
{
    if (!m_fillMode || !m_fillMode->isActive())
        return;
    m_fillMode->end();
    m_header->show();
    m_side->setVisible(m_sideToggle->isChecked());
    const bool open = m_document != nullptr;
    for (QAction *action : qAsConst(m_readingActions))
        action->setEnabled(open || action == m_sideToggle);
    m_print->setEnabled(open);
    m_pagesAction->setEnabled(open && m_password.isEmpty());
    m_fillAction->setEnabled(open && m_password.isEmpty());
    m_searchField->setEnabled(open);
    if (m_hostUndo)
        m_hostUndo->setShortcut(QKeySequence::Undo);
    if (m_rotationBeforeFill != 0)
        m_view->rotateView(m_rotationBeforeFill);
    m_rotationBeforeFill = 0;
    m_status->nameLabel()->setText(QFileInfo(m_path).fileName());
    updateStatus();
    m_view->setFocus();
}

void PaneroPdfWindow::reloadIfShowing(const QString &path)
{
    if (path != m_path || (m_pagesMode && m_pagesMode->isActive()) || (m_fillMode && m_fillMode->isActive()))
        return;
    openFile(path, m_view->currentPage());
}

void PaneroPdfWindow::escape()
{
    if (m_printMode && m_printMode->isActive()) {
        endPrint();
        return;
    }
    if (m_pagesMode && m_pagesMode->isActive()) {
        if (m_pagesMode->confirmLeave())
            endPages();
        return;
    }
    if (m_fillMode && m_fillMode->isActive()) {
        if (m_fillMode->escape())
            endFill();
        return;
    }
    if (m_searchField->hasFocus() || !m_searchField->text().isEmpty()) {
        m_searchField->clear();
        m_view->setFocus();
        return;
    }
    if (m_view->hasSelection()) {
        m_view->clearSelection();
        return;
    }
    // the window, with all its tabs (it asks first when there are several)
    window()->close();
}

void PaneroPdfWindow::showProperties()
{
    if (!m_document)
        return;
    const QFileInfo file(m_path);
    const QString heading = m_document->title().isEmpty() ? file.fileName() : m_document->title();
    PaneroPopup popup(this, PaneroPopup::Information, heading);
    const QSizeF size = m_document->pageSize(m_view->currentPage());
    const auto mm = [](qreal points) {
        return qRound(points / 72.0 * 25.4);
    };
    QStringList lines;
    lines << i18n("File: %1", file.fileName());
    lines << i18np("1 page", "%1 pages", m_document->pageCount());
    lines << i18n("Page size: %1 × %2 mm", mm(size.width()), mm(size.height()));
    lines << i18n("Size: %1", KFormat().formatByteSize(double(file.size())));
    if (m_document->isEncrypted())
        lines << i18n("Protected with a password");
    popup.setItems(lines);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.run();
}

void PaneroPdfWindow::askToOpenLink(const QString &url)
{
    const QUrl target(url);
    const QString scheme = target.scheme().toLower();
    // only web and mail links leave Panero: a file or program link in a PDF is not followed
    const bool allowed = scheme == QLatin1String("http") || scheme == QLatin1String("https") || scheme == QLatin1String("mailto");
    if (tracing())
        qInfo("ui: pdf link %s allowed=%d", qPrintable(target.toDisplayString()), int(allowed));
    if (!allowed) {
        PaneroPopup popup(this, PaneroPopup::Warning, i18n("This link is not opened"),
                          i18n("Panero PDF opens only web and e-mail links. This one points to: %1", target.toDisplayString()));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
        return;
    }
    PaneroPopup popup(this, PaneroPopup::Question, i18n("Open this link in your browser?"), target.toDisplayString());
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel); // never 0: PaneroPopup takes 0 for no answer
    popup.addButton(i18n("Open Link"), QIcon(), 1, PaneroPopup::Primary);
    popup.setDefaultResult(1);
    if (popup.run() == 1)
        QDesktopServices::openUrl(target);
}

// ---- search -----------------------------------------------------------------

void PaneroPdfWindow::startSearch()
{
    stopSearch();
    m_hits.clear();
    m_hitPage = -1;
    m_hitIndex = -1;
    m_view->setHits({});
    m_view->setCurrentHit(-1, QRectF());
    const QString text = m_searchField->text().trimmed();
    if (text.isEmpty() || !m_document) {
        updateStatus();
        return;
    }
    m_search = std::make_shared<SearchState>();
    const std::shared_ptr<SearchState> state = m_search;
    const std::shared_ptr<PaneroPdfDocument> document = m_document;
    const int start = m_view->currentPage();
    m_searching = true;
    m_searchPoll.start();
    // from the page being read to the end, then from the beginning: the first hits are near
    QtConcurrent::run([state, document, text, start]() {
        const int count = document->pageCount();
        for (int i = 0; i < count && !state->cancelled.loadRelaxed(); ++i) {
            const int page = (start + i) % count;
            const QList<QRectF> hits = document->search(page, text, false);
            QMutexLocker locker(&state->lock);
            ++state->searched;
            if (!hits.isEmpty())
                state->found << qMakePair(page, hits);
        }
        state->finished.storeRelease(1);
    });
    updateStatus();
}

void PaneroPdfWindow::stopSearch()
{
    if (m_search)
        m_search->cancelled.storeRelaxed(1);
    m_search.reset();
    m_searchPoll.stop();
    m_searching = false;
}

void PaneroPdfWindow::collectHits()
{
    if (!m_search)
        return;
    QList<QPair<int, QList<QRectF>>> found;
    {
        QMutexLocker locker(&m_search->lock);
        found.swap(m_search->found);
    }
    const bool finished = m_search->finished.loadAcquire();
    if (!found.isEmpty()) {
        for (const auto &page : qAsConst(found))
            m_hits.insert(page.first, page.second);
        QHash<int, QList<QRectF>> all;
        for (auto it = m_hits.constBegin(); it != m_hits.constEnd(); ++it)
            all.insert(it.key(), it.value());
        m_view->setHits(all);
        if (m_hitPage < 0) {
            // the first hit from where the search began
            m_hitPage = found.first().first;
            m_hitIndex = 0;
            m_view->setCurrentHit(m_hitPage, m_hits.value(m_hitPage).value(0));
        }
    }
    if (finished) {
        m_searchPoll.stop();
        m_searching = false;
        if (tracing()) {
            int total = 0;
            for (const auto &hits : qAsConst(m_hits))
                total += hits.size();
            qInfo("ui: pdf search \"%s\" %d hits on %d pages", qPrintable(m_searchField->text().trimmed()), total, int(m_hits.size()));
        }
    }
    updateStatus();
}

void PaneroPdfWindow::moveHit(int step)
{
    if (m_hits.isEmpty())
        return;
    if (m_hitPage < 0 || !m_hits.contains(m_hitPage)) {
        m_hitPage = m_hits.firstKey();
        m_hitIndex = 0;
    } else {
        m_hitIndex += step;
        if (m_hitIndex >= m_hits.value(m_hitPage).size()) {
            auto next = m_hits.upperBound(m_hitPage);
            m_hitPage = next == m_hits.constEnd() ? m_hits.firstKey() : next.key();
            m_hitIndex = 0;
        } else if (m_hitIndex < 0) {
            auto it = m_hits.lowerBound(m_hitPage);
            m_hitPage = it == m_hits.constBegin() ? m_hits.lastKey() : (--it).key();
            m_hitIndex = m_hits.value(m_hitPage).size() - 1;
        }
    }
    m_view->setCurrentHit(m_hitPage, m_hits.value(m_hitPage).value(m_hitIndex));
    if (tracing())
        qInfo("ui: pdf hit page %d index %d", m_hitPage + 1, m_hitIndex + 1);
    updateStatus();
}

// ---- presentation -----------------------------------------------------------

void PaneroPdfWindow::presentation()
{
    if (!m_document)
        return;
    QPointer<PaneroPdfWindow> self(this);
    auto *show = new Presentation(m_document, m_view->currentPage(), [self](int page) {
        if (self) {
            self->goToPage(page);
            PaneroWindowFront::bring(self);
        }
    });
    if (QScreen *screen = this->screen())
        show->setGeometry(screen->geometry());
    show->showFullScreen();
    show->showPage(m_view->currentPage());
    show->activateWindow();
    show->setFocus();
    if (tracing())
        qInfo("ui: pdf presentation on");
}
