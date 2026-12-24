/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroquickview.h"
#include "paneroquickviewwidgets.h"
#include "../ToolKit/paneromarkdownview.h"
#include "../ImageViewer/paneroimagecanvas.h"
#include "../ImageViewer/paneroimageviewer.h"
#include "../ToolKit/paneromediabar.h"
#include "../ToolKit/panerotoolicons.h"
#include "../Tools/paneromediaview.h"
#include "../Tools/paneropagerenderer.h"
#include "../Tools/panerotools.h"

#include "../Archive/krarchandler.h"
#include "../FileSystem/paneroslowpaths.h"
#ifdef Q_OS_WIN
#include "../FileSystem/panerocloudfiles.h"
#endif
#include "../icon.h"

#include <QApplication>

#include <cstdio>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMimeDatabase>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QButtonGroup>
#include <QElapsedTimer>
#include <QTextEdit>
#include <QTextBlock>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KAcceleratorManager>

#ifdef PANERO_HAVE_SYNTAX
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/SyntaxHighlighter>
#include <KSyntaxHighlighting/Theme>
#endif

using namespace PaneroQuickViewData;

struct PaneroQuickView::Loaded {
    Kind kind = Kind::Other;
    bool exists = true;
    bool gated = false; ///< online-only placeholder (Windows), found in the worker
    QString mime;
    QString mimeComment;
    qint64 size = -1;
    QDateTime modified;
    QDateTime created;
    QString permissions;
    QString owner;
    QString linkTarget;
    QString error;
    TextResult text;
    ImageResult image;
    ArchiveResult archive;
    PdfResult pdf;
    bool needsPdfEngine = false; ///< a PDF found before Panero PDF's engine was loaded
    PaneroMediaProvider::Probe media; ///< audio and video: length, size, an audio file's cover and tags
    bool needsMediaEngine = false; ///< audio or video found before Panero Player's engine was loaded
};

namespace
{
/// Panero PDF's engine for the PDF pages (the program links no Poppler): loaded
/// with the plugin the first time a PDF is shown, on the GUI thread; it stays.
const PaneroPageRenderer *s_pdfRenderer = nullptr;
bool s_pdfRendererTried = false;

const PaneroPageRenderer *pdfRenderer(bool load)
{
    if (load && !s_pdfRendererTried) {
        s_pdfRendererTried = true;
        s_pdfRenderer = PaneroTools::self()->pageRenderer(QStringLiteral("pdf"));
        if (!s_pdfRenderer)
            setPdfSupported(false);
    }
    return s_pdfRenderer;
}

/// Panero Player's engine for audio and video (the program links neither libmpv
/// nor FFmpeg, TOOLS-SPEC §3.3): loaded with the plugin the first time an audio
/// or video file is shown, on the GUI thread; it stays.
const PaneroMediaProvider *s_mediaProvider = nullptr;
bool s_mediaProviderTried = false;

const PaneroMediaProvider *mediaProvider(bool load)
{
    if (load && !s_mediaProviderTried) {
        s_mediaProviderTried = true;
        s_mediaProvider = PaneroTools::self()->mediaProvider(QStringLiteral("player"));
    }
    return s_mediaProvider;
}

/// an audio file's cover, read at most this large (device pixels)
const int CoverSide = 480;

QThreadPool *workerPool()
{
    // own pool: a read stuck on a network drive does not block Qt's global pool
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool(qApp);
        p->setMaxThreadCount(4);
        p->setExpiryTimeout(20000);
        return p;
    }();
    return pool;
}

QString formatSize(qint64 size)
{
    if (size < 0)
        return QString();
    if (size < 1024)
        return i18np("1 byte", "%1 bytes", size);
    return i18nc("size (bytes)", "%1 (%2 bytes)", KFormat().formatByteSize(double(size), 1),
                 QLocale().toString(size));
}

QString shortSize(qint64 size)
{
    return size < 0 ? QString() : KFormat().formatByteSize(double(size), 1);
}

QString formatDate(const QDateTime &dt)
{
    return dt.isValid() ? QLocale().toString(dt.toLocalTime(), QLocale::ShortFormat) : QString();
}

QString permissionString(const QFileInfo &fi)
{
    QString s = fi.isDir() ? QStringLiteral("d") : fi.isSymLink() ? QStringLiteral("l") : QStringLiteral("-");
    const QFile::Permissions p = fi.permissions();
    s += p & QFile::ReadOwner ? QLatin1Char('r') : QLatin1Char('-');
    s += p & QFile::WriteOwner ? QLatin1Char('w') : QLatin1Char('-');
    s += p & QFile::ExeOwner ? QLatin1Char('x') : QLatin1Char('-');
    s += p & QFile::ReadGroup ? QLatin1Char('r') : QLatin1Char('-');
    s += p & QFile::WriteGroup ? QLatin1Char('w') : QLatin1Char('-');
    s += p & QFile::ExeGroup ? QLatin1Char('x') : QLatin1Char('-');
    s += p & QFile::ReadOther ? QLatin1Char('r') : QLatin1Char('-');
    s += p & QFile::WriteOther ? QLatin1Char('w') : QLatin1Char('-');
    s += p & QFile::ExeOther ? QLatin1Char('x') : QLatin1Char('-');
    return s;
}

QLabel *wrapLabel(QWidget *parent, Qt::Alignment align = Qt::AlignCenter)
{
    auto *l = new QLabel(parent);
    l->setWordWrap(true);
    l->setAlignment(align);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}

#ifdef PANERO_HAVE_SYNTAX
KSyntaxHighlighting::Repository *syntaxRepository()
{
    static KSyntaxHighlighting::Repository *repo = new KSyntaxHighlighting::Repository;
    return repo;
}
#endif

/// highlighting a long file blocks the window (QSyntaxHighlighter runs in the GUI thread)
constexpr int HighlightLimit = 384 * 1024;
} // namespace

PaneroQuickView::PaneroQuickView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("paneroQuickView"));
    // PDF pages when Panero PDF is installed (its plugin is loaded with the first PDF)
    setPdfSupported(PaneroTools::self()->available().contains(QStringLiteral("pdf")));
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setFocusPolicy(Qt::NoFocus);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // header: icon, name, details, close
    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("paneroQuickViewHeader"));
    header->setAutoFillBackground(true);
    header->setBackgroundRole(QPalette::Window);
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(8, 4, 4, 4);
    hl->setSpacing(8);
    m_icon = new QLabel(header);
    m_icon->setFixedSize(22, 22);
    m_name = new QLabel(header);
    QFont bold = m_name->font();
    bold.setBold(true);
    m_name->setFont(bold);
    m_name->setTextFormat(Qt::PlainText);
    m_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_details = new QLabel(header);
    m_details->setTextFormat(Qt::PlainText);
    m_details->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred); // the name gives way
    m_details->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_details->setForegroundRole(QPalette::PlaceholderText);
    m_close = new QToolButton(header);
    m_close->setAutoRaise(true);
    m_close->setIcon(Icon(QStringLiteral("window-close")));
    m_close->setToolTip(i18n("Close Quick View (Ctrl+Q)"));
    m_close->setFocusPolicy(Qt::NoFocus);
    connect(m_close, &QToolButton::clicked, this, &PaneroQuickView::closeRequested);
    hl->addWidget(m_icon);
    hl->addWidget(m_name, 1);
    hl->addWidget(m_details);
    hl->addWidget(m_close);
    layout->addWidget(header);

    m_stack = new QStackedWidget(this);
    layout->addWidget(m_stack, 1);

    // footer: the file type's actions (FM-1), as in the context menu's section
    m_footer = new QWidget(this);
    m_footer->setObjectName(QStringLiteral("paneroQuickViewFooter"));
    m_footer->setAutoFillBackground(true);
    m_footer->setBackgroundRole(QPalette::Window);
    auto *fl = new QHBoxLayout(m_footer);
    fl->setContentsMargins(6, 3, 6, 3);
    fl->setSpacing(2);
    fl->addStretch();
    m_footer->hide();
    layout->addWidget(m_footer);

    m_emptyPage = buildEmptyPage();
    m_waitingPage = buildWaitingPage();
    m_loadingPage = new QWidget(m_stack);
    {
        auto *l = new QVBoxLayout(m_loadingPage);
        auto *label = wrapLabel(m_loadingPage);
        label->setText(i18n("Loading…"));
        label->setForegroundRole(QPalette::PlaceholderText);
        l->addWidget(label);
    }
    m_image = new PaneroImageCanvas(m_stack);
    connect(m_image, &PaneroImageCanvas::zoomChanged, this, [this]() { updateHeader(); });
    m_textPage = buildTextPage();
    m_folderPage = buildFolderPage();
    m_archivePage = buildArchivePage();
    m_pdfPage = buildPdfPage();
    m_mediaPage = buildMediaPage();
    m_infoPage = buildInfoPage();
    for (QWidget *w : {m_emptyPage, m_waitingPage, m_loadingPage, static_cast<QWidget *>(m_image), m_textPage, m_folderPage,
                       m_archivePage, m_pdfPage, m_mediaPage, m_infoPage})
        m_stack->addWidget(w);
    setPage(m_emptyPage);
}

PaneroQuickView::~PaneroQuickView()
{
    cancelWork();
    stopMedia();
    if (m_mediaView) {
        m_mediaView->setListener(nullptr);
        delete m_mediaView->widget(); // the view, before this widget's parts go
        m_mediaView = nullptr;
    }
}

// ---------------------------------------------------------------- pages

QWidget *PaneroQuickView::buildEmptyPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    m_emptyLabel = wrapLabel(page);
    m_emptyLabel->setForegroundRole(QPalette::PlaceholderText);
    m_emptyLabel->setText(i18n("Quick View shows the file under the cursor of the other panel."));
    l->addWidget(m_emptyLabel);
    return page;
}

QWidget *PaneroQuickView::buildWaitingPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->addStretch(2);
    auto *icon = new QLabel(page);
    icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(Icon(QStringLiteral("cloud-download"), Icon(QStringLiteral("folder-cloud"))).pixmap(64, 64));
    l->addWidget(icon);
    m_waitingText = wrapLabel(page);
    l->addWidget(m_waitingText);
    m_loadButton = new QPushButton(Icon(QStringLiteral("download")), i18n("Load"), page);
    m_loadButton->setToolTip(i18n("Read this file now (Space)"));
    connect(m_loadButton, &QPushButton::clicked, this, &PaneroQuickView::loadNow);
    auto *bl = new QHBoxLayout;
    bl->addStretch();
    bl->addWidget(m_loadButton);
    bl->addStretch();
    l->addLayout(bl);
    l->addStretch(3);
    return page;
}

QWidget *PaneroQuickView::buildTextPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    // Markdown: Formatted | Source (TOOLS-SPEC §8); shown only for Markdown files
    m_markdownBar = new QWidget(page);
    m_markdownBar->setObjectName(QStringLiteral("quickViewMarkdownBar"));
    auto *ml = new QHBoxLayout(m_markdownBar);
    ml->setContentsMargins(6, 4, 6, 4);
    ml->setSpacing(0);
    auto *modes = new QButtonGroup(m_markdownBar);
    m_markdownFormatted = new QToolButton(m_markdownBar);
    m_markdownFormatted->setText(i18nc("Markdown shown formatted", "Formatted"));
    m_markdownSource = new QToolButton(m_markdownBar);
    m_markdownSource->setText(i18nc("Markdown shown as its source text", "Source"));
    for (QToolButton *b : {m_markdownFormatted, m_markdownSource}) {
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        modes->addButton(b);
        ml->addWidget(b);
    }
    ml->addStretch(1);
    connect(m_markdownFormatted, &QToolButton::clicked, this, [this]() {
        m_showMarkdownSource = false;
        updateMarkdownMode();
    });
    connect(m_markdownSource, &QToolButton::clicked, this, [this]() {
        m_showMarkdownSource = true;
        updateMarkdownMode();
    });
    m_markdownBar->hide();
    l->addWidget(m_markdownBar);

    m_text = new QuickTextView(page);
    l->addWidget(m_text, 1);
    m_text->installEventFilter(this);
    m_markdown = new PaneroMarkdownView(page);
    m_markdown->setObjectName(QStringLiteral("quickViewMarkdown"));
    m_markdown->installEventFilter(this);
    m_markdown->hide();
    l->addWidget(m_markdown, 1);

    m_findBar = new QWidget(page);
    auto *fl = new QHBoxLayout(m_findBar);
    fl->setContentsMargins(4, 2, 4, 2);
    auto *findLabel = new QLabel(i18n("Find:"), m_findBar);
    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setClearButtonEnabled(true);
    m_findEdit->installEventFilter(this);
    m_findStatus = new QLabel(m_findBar);
    auto *prev = new QToolButton(m_findBar);
    prev->setIcon(Icon(QStringLiteral("go-up")));
    prev->setToolTip(i18n("Previous (Shift+Enter)"));
    prev->setAutoRaise(true);
    auto *next = new QToolButton(m_findBar);
    next->setIcon(Icon(QStringLiteral("go-down")));
    next->setToolTip(i18n("Next (Enter)"));
    next->setAutoRaise(true);
    fl->addWidget(findLabel);
    fl->addWidget(m_findEdit, 1);
    fl->addWidget(prev);
    fl->addWidget(next);
    fl->addWidget(m_findStatus);
    connect(prev, &QToolButton::clicked, this, [this]() { findNext(true); });
    connect(next, &QToolButton::clicked, this, [this]() { findNext(false); });
    connect(m_findEdit, &QLineEdit::textEdited, this, [this]() {
        // search as you type, from the top of the current match
        if (m_markdown->isVisible()) {
            QTextCursor c = m_markdown->textCursor();
            c.setPosition(c.selectionStart());
            m_markdown->setTextCursor(c);
        } else {
            QTextCursor c = m_text->textCursor();
            c.setPosition(c.selectionStart());
            m_text->setTextCursor(c);
        }
        findNext(false);
    });
    m_findBar->hide();
    l->addWidget(m_findBar);

    return page;
}

QWidget *PaneroQuickView::buildFolderPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(12, 12, 12, 8);
    m_folderSummary = wrapLabel(page, Qt::AlignLeft | Qt::AlignTop);
    m_folderSummary->setTextFormat(Qt::RichText);
    l->addWidget(m_folderSummary);
    m_folderList = new QTreeWidget(page);
    m_folderList->setRootIsDecorated(false);
    m_folderList->setHeaderLabels({i18n("Largest items"), i18n("Size"), i18n("Share")});
    m_folderList->header()->setStretchLastSection(false);
    m_folderList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_folderList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_folderList->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_folderList->setSelectionMode(QAbstractItemView::NoSelection);
    m_folderList->setFrameShape(QFrame::NoFrame);
    l->addWidget(m_folderList, 1);
    m_folderStop = new QPushButton(page);
    connect(m_folderStop, &QPushButton::clicked, this, [this]() {
        if (m_folderRunning) {
            cancelWork();
            m_folderRunning = false;
            m_folderStop->setText(i18n("Calculate"));
            setDetails(i18n("stopped"));
        } else {
            startFolderStats();
        }
    });
    auto *bl = new QHBoxLayout;
    bl->addStretch();
    bl->addWidget(m_folderStop);
    l->addLayout(bl);
    return page;
}

QWidget *PaneroQuickView::buildArchivePage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 6, 0, 0);
    m_archiveSummary = wrapLabel(page, Qt::AlignLeft | Qt::AlignTop);
    m_archiveSummary->setContentsMargins(8, 0, 8, 4);
    l->addWidget(m_archiveSummary);
    m_archiveList = new QTreeWidget(page);
    m_archiveList->setRootIsDecorated(false);
    m_archiveList->setUniformRowHeights(true);
    m_archiveList->setHeaderLabels({i18n("Name"), i18n("Size"), i18n("Modified")});
    m_archiveList->header()->setStretchLastSection(false);
    m_archiveList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_archiveList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_archiveList->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_archiveList->setFrameShape(QFrame::NoFrame);
    l->addWidget(m_archiveList, 1);
    return page;
}

QWidget *PaneroQuickView::buildPdfPage()
{
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    auto *bar = new QWidget(page);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(4, 2, 4, 2);
    m_pdfPrev = new QToolButton(bar);
    m_pdfPrev->setIcon(Icon(QStringLiteral("go-previous")));
    m_pdfPrev->setToolTip(i18n("Previous page"));
    m_pdfPrev->setAutoRaise(true);
    m_pdfNext = new QToolButton(bar);
    m_pdfNext->setIcon(Icon(QStringLiteral("go-next")));
    m_pdfNext->setToolTip(i18n("Next page"));
    m_pdfNext->setAutoRaise(true);
    m_pdfPageNumber = new QSpinBox(bar);
    m_pdfPageNumber->setAccessibleName(i18n("Page number"));
    m_pdfPageNumber->setKeyboardTracking(false);
    m_pdfTotal = new QLabel(bar);
    bl->addWidget(m_pdfPrev);
    bl->addWidget(new QLabel(i18n("Page"), bar));
    bl->addWidget(m_pdfPageNumber);
    bl->addWidget(m_pdfTotal);
    bl->addWidget(m_pdfNext);
    bl->addStretch();
    l->addWidget(bar);
    m_pdfScroll = new QuickPdfView(page);
    l->addWidget(m_pdfScroll, 1);
    connect(m_pdfPrev, &QToolButton::clicked, this, [this]() { m_pdfScroll->goToPage(m_pdfScroll->currentPage() - 1); });
    connect(m_pdfNext, &QToolButton::clicked, this, [this]() { m_pdfScroll->goToPage(m_pdfScroll->currentPage() + 1); });
    connect(m_pdfPageNumber, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int number) { m_pdfScroll->goToPage(number - 1); });
    connect(m_pdfScroll, &QuickPdfView::pageChanged, this, [this](int index) {
        const QSignalBlocker blocker(m_pdfPageNumber);
        m_pdfPageNumber->setValue(index + 1);
        m_pdfPrev->setEnabled(index > 0);
        m_pdfNext->setEnabled(index + 1 < m_pdfPageNumber->maximum());
    });
    connect(m_pdfScroll, &QuickPdfView::pageNeeded, this, &PaneroQuickView::loadPdfPage);
    return page;
}

QWidget *PaneroQuickView::buildMediaPage()
{
    // Panero Player's view goes on top when the first audio or video file is shown (showMedia)
    auto *page = new QWidget(m_stack);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(0, 0, 0, 4);
    m_mediaAudio = new QWidget(page);
    auto *audio = new QVBoxLayout(m_mediaAudio);
    audio->addStretch(1);
    m_mediaCover = new QLabel(m_mediaAudio);
    m_mediaCover->setObjectName(QStringLiteral("quickViewMediaCover"));
    m_mediaCover->setAlignment(Qt::AlignCenter);
    audio->addWidget(m_mediaCover);
    m_mediaTitle = wrapLabel(m_mediaAudio);
    m_mediaTitle->setObjectName(QStringLiteral("quickViewMediaTitle"));
    m_mediaTitle->setTextFormat(Qt::PlainText);
    QFont titleFont = m_mediaTitle->font();
    titleFont.setBold(true);
    m_mediaTitle->setFont(titleFont);
    audio->addSpacing(8);
    audio->addWidget(m_mediaTitle);
    m_mediaArtist = wrapLabel(m_mediaAudio);
    m_mediaArtist->setObjectName(QStringLiteral("quickViewMediaArtist"));
    m_mediaArtist->setTextFormat(Qt::PlainText);
    m_mediaArtist->setForegroundRole(QPalette::PlaceholderText);
    audio->addWidget(m_mediaArtist);
    audio->addStretch(1);
    l->addWidget(m_mediaAudio, 1);

    m_mediaBar = new PaneroMediaBar(page);
    m_mediaBar->setContentsMargins(6, 0, 6, 0);
    m_mediaBar->setOpenInPlayerVisible(true);
    m_mediaBar->playButton()->installEventFilter(this);
    l->addWidget(m_mediaBar);
    connect(m_mediaBar, &PaneroMediaBar::pauseRequested, this, [this](bool paused) {
        if (m_mediaView)
            m_mediaView->setPaused(paused);
    });
    connect(m_mediaBar, &PaneroMediaBar::seekRequested, this, [this](qint64 ms, bool exact) {
        if (m_mediaView)
            m_mediaView->seek(ms, exact);
    });
    connect(m_mediaBar, &PaneroMediaBar::muteRequested, this, [this](bool muted) {
        if (m_mediaView)
            m_mediaView->setMuted(muted);
    });
    // the Player continues at the time shown here (TOOLS-SPEC §1.4, §3.3)
    connect(m_mediaBar, &PaneroMediaBar::openInPlayerRequested, this, [this]() {
        const QString position = mediaPosition();
        if (m_mediaView)
            m_mediaView->setPaused(true);
        emit typeActionRequested(QStringLiteral("open-player"), m_item.url, position);
    });
    return page;
}

QWidget *PaneroQuickView::buildInfoPage()
{
    auto *scroll = new QScrollArea(m_stack);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *page = new QWidget(scroll);
    auto *l = new QVBoxLayout(page);
    l->setContentsMargins(12, 12, 12, 12);
    m_infoForm = new QFormLayout;
    m_infoForm->setLabelAlignment(Qt::AlignRight);
    m_infoForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    l->addLayout(m_infoForm);
    m_infoNote = wrapLabel(page, Qt::AlignLeft);
    m_infoNote->setForegroundRole(QPalette::PlaceholderText);
    l->addWidget(m_infoNote);
    auto *bl = new QHBoxLayout;
    m_openButton = new QPushButton(Icon(QStringLiteral("document-open")), i18n("Open"), page);
    m_openButton->setToolTip(i18n("Open with the default application"));
    connect(m_openButton, &QPushButton::clicked, this, [this]() { emit openRequested(m_item.url); });
    m_hexButton = new QPushButton(Icon(QStringLiteral("format-number-percent"), Icon(QStringLiteral("document-preview"))),
                                  i18n("Show as Hex"), page);
    m_hexButton->setToolTip(i18n("Show the first %1 as hexadecimal bytes", KFormat().formatByteSize(double(HexLimit))));
    connect(m_hexButton, &QPushButton::clicked, this, &PaneroQuickView::requestHex);
    bl->addWidget(m_openButton);
    bl->addWidget(m_hexButton);
    bl->addStretch();
    l->addLayout(bl);
    m_hex = new QPlainTextEdit(page);
    m_hex->setReadOnly(true);
    m_hex->setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_hex->setFont(mono);
    m_hex->hide();
    l->addWidget(m_hex, 1);
    l->addStretch();
    scroll->setWidget(page);
    KAcceleratorManager::setNoAccel(page); // no automatic &-shortcuts in the field names
    return scroll;
}

// ---------------------------------------------------------------- state

QString PaneroQuickView::pageName() const
{
    QWidget *w = m_stack->currentWidget();
    if (w == m_emptyPage)
        return QStringLiteral("empty");
    if (w == m_waitingPage)
        return QStringLiteral("waiting");
    if (w == m_loadingPage)
        return QStringLiteral("loading");
    if (w == m_image)
        return QStringLiteral("image");
    if (w == m_textPage)
        return QStringLiteral("text");
    if (w == m_folderPage)
        return QStringLiteral("folder");
    if (w == m_archivePage)
        return QStringLiteral("archive");
    if (w == m_pdfPage)
        return QStringLiteral("pdf");
    if (w == m_mediaPage)
        return QStringLiteral("media");
    return QStringLiteral("info");
}

void PaneroQuickView::trace(const QString &line)
{
    static const bool enabled = qEnvironmentVariableIsSet("PANERO_QUICKVIEW_TRACE");
    if (enabled) {
        fprintf(stderr, "quickview: %s\n", line.toLocal8Bit().constData());
        fflush(stderr);
    }
}

void PaneroQuickView::setPage(QWidget *page)
{
    m_stack->setCurrentWidget(page);
    trace(QStringLiteral("page=%1 item=%2").arg(pageName(), m_item.name));
}

void PaneroQuickView::setDetails(const QString &text)
{
    m_details->setText(text);
    m_details->setToolTip(text);
}

QString PaneroQuickView::localPath() const
{
    return m_item.url.isLocalFile() ? m_item.url.toLocalFile() : QString();
}

void PaneroQuickView::cancelWork()
{
    ++m_generation;
    if (m_cancel)
        *m_cancel = true;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    m_folderRunning = false;
    m_pdfScroll->setDocument({}, {});
}

void PaneroQuickView::stopMedia()
{
    if (m_mediaView && m_mediaOpen)
        m_mediaView->close();
    m_mediaOpen = false;
}

void PaneroQuickView::showMedia(const std::shared_ptr<Loaded> &r)
{
    const PaneroMediaProvider *provider = mediaProvider(false);
    if (!provider) {
        showInfo(i18n("Audio and video play in Panero Player, which is not part of this installation. Use Open to play this file in another application."));
        return;
    }
    if (!r->media.error.isEmpty()) {
        showInfo(i18n("This file cannot be played. It may be damaged or in a format Panero does not know."));
        return;
    }
    if (!m_mediaView) {
        m_mediaView = provider->createView(m_mediaPage);
        QWidget *view = m_mediaView->widget();
        view->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        view->installEventFilter(this);
        static_cast<QVBoxLayout *>(m_mediaPage->layout())->insertWidget(0, view, 1);
        m_mediaView->setListener([this]() {
            mediaChanged();
        });
    }
    const bool video = r->media.video;
    m_mediaView->widget()->setVisible(video);
    m_mediaAudio->setVisible(!video);
    if (!video) {
        const qreal ratio = devicePixelRatioF();
        const int side = qMax(96, qMin(qMin(m_stack->width(), m_stack->height()) * 6 / 10, 300));
        if (!r->media.frame.isNull()) {
            QPixmap cover = QPixmap::fromImage(r->media.frame.scaled(QSize(side, side) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            cover.setDevicePixelRatio(ratio);
            m_mediaCover->setPixmap(cover);
        } else {
            m_mediaCover->setPixmap(Icon(QStringLiteral("audio-x-generic")).pixmap(96, 96));
        }
        m_mediaTitle->setText(r->media.title.isEmpty() ? m_item.name : r->media.title);
        QStringList more;
        for (const QString &part : {r->media.artist, r->media.album})
            if (!part.isEmpty())
                more << part;
        m_mediaArtist->setText(more.join(QStringLiteral(" · ")));
        m_mediaArtist->setVisible(!more.isEmpty());
    }
    m_mediaError.clear();
    m_mediaPaused = true;
    m_mediaBar->setState(0, qMax<qint64>(0, r->media.duration), true, m_mediaView->state().muted);
    // shown paused, a video at its first frame: played with Space or the play button
    m_mediaView->open(localPath(), 0, false);
    m_mediaOpen = true;
    setPage(m_mediaPage);
    updateHeader();
    trace(QStringLiteral("media item=%1 video=%2 cover=%3 length=%4")
              .arg(m_item.name)
              .arg(int(video))
              .arg(int(!r->media.frame.isNull()))
              .arg(r->media.duration));
    // where "Open in Player" is, in the window (the window tests click it)
    if (qEnvironmentVariableIsSet("PANERO_QUICKVIEW_TRACE"))
        QTimer::singleShot(300, this, [this]() {
            QToolButton *open = m_mediaBar->openInPlayerButton();
            if (m_mediaOpen && open->isVisible()) {
                const QPoint at = open->mapTo(window(), open->rect().center());
                trace(QStringLiteral("media open-in-player=%1,%2").arg(at.x()).arg(at.y()));
            }
        });
}

void PaneroQuickView::mediaChanged()
{
    if (!m_mediaView || !m_mediaOpen)
        return;
    const PaneroMediaView::State state = m_mediaView->state();
    m_mediaBar->setState(state.position, state.duration, state.paused, state.muted);
    if (state.paused != m_mediaPaused) {
        m_mediaPaused = state.paused;
        trace(QStringLiteral("media paused=%1 at=%2").arg(int(state.paused)).arg(state.position));
    }
    if (!state.error.isEmpty() && state.error != m_mediaError && m_stack->currentWidget() == m_mediaPage) {
        m_mediaError = state.error;
        showInfo(i18n("This file cannot be played here: %1", state.error));
    }
}

QString PaneroQuickView::mediaPosition() const
{
    if (!m_mediaView || !m_mediaOpen)
        return QString();
    const PaneroMediaView::State state = m_mediaView->state();
    // not played yet, or played to the end: the Player starts or resumes as it would
    if (state.ended || state.position < 500)
        return QString();
    return QString::number(state.position);
}

template<typename Work, typename Done>
void PaneroQuickView::runAsync(Work work, Done done)
{
    QPointer<PaneroQuickView> self(this);
    const quint64 generation = m_generation;
    QtConcurrent::run(workerPool(), [self, generation, work, done]() mutable {
        auto result = work();
        // back in the GUI thread; qApp outlives every view
        QMetaObject::invokeMethod(
            qApp,
            [self, generation, result, done]() mutable {
                if (self && self->m_generation == generation)
                    done(result);
            },
            Qt::QueuedConnection);
    });
}

void PaneroQuickView::clear()
{
    cancelWork();
    stopMedia();
    m_item = Item();
    m_loaded.reset();
    m_waiting = false;
    m_icon->clear();
    m_name->clear();
    setDetails(QString());
    setPage(m_emptyPage);
}

void PaneroQuickView::showItem(const Item &item)
{
    if (item.url == m_item.url && item.url.isValid() && item.isParent == m_item.isParent && item.modified == m_item.modified
        && item.size == m_item.size)
        return;
    cancelWork();
    stopMedia();
    m_item = item;
    m_loaded.reset();
    m_waiting = false;
    m_forced = false;
    m_hex->clear();
    m_hex->hide();
    m_findBar->hide();

    const QString iconName = item.iconName.isEmpty() ? (item.isDir ? QStringLiteral("folder") : QStringLiteral("unknown")) : item.iconName;
    m_icon->setPixmap(Icon(iconName).pixmap(22, 22));
    m_name->setText(item.name);
    m_name->setToolTip(item.url.toDisplayString(QUrl::PreferLocalFile));
    setDetails(QString());

    if (item.isParent || !item.url.isValid()) {
        updateFooter(QString());
        m_icon->setPixmap(Icon(QStringLiteral("go-up")).pixmap(22, 22));
        m_emptyLabel->setText(i18n("Move the cursor to a file or folder to see it here."));
        setPage(m_emptyPage);
        return;
    }
    const QString path = localPath();
    updateFooter(path);
    if (path.isEmpty()) {
        // remote or virtual (sftp, archives, trash): only what the listing knows
        showInfo(i18n("Preview is available for local files."));
        return;
    }
    // cloud and network mounts: nothing is read until asked (D-018, D-022) -
    // unless the file is already completely on this PC (D-024)
    if (PaneroSlowPaths::isSlowPath(path)
        && (m_item.isDir || !PaneroSlowPaths::isAvailableLocally(path, m_item.size))) {
        showWaiting();
        return;
    }
    startLoad(false);
}

void PaneroQuickView::setOnlyShows()
{
    m_onlyShows = true;
    m_footer->hide();
    m_mediaBar->setOpenInPlayerVisible(false);
}

void PaneroQuickView::updateFooter(const QString &path)
{
    if (m_onlyShows)
        return;
    // the type comes from the name (no file is read here)
    auto type = m_item.isDir || path.isEmpty() ? PaneroTypeActions::Type::None
                                               : PaneroTypeActions::typeOfName(path, PaneroImageViewer::supportsPath(path));
    // an archive Panero can extract (it depends on the installed programs), local only as in the menu
    if (type == PaneroTypeActions::Type::None && !m_item.isDir && !path.isEmpty() && m_item.url.isLocalFile()
        && KrArcHandler::arcSupported(QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name()))
        type = PaneroTypeActions::Type::Archive;
    if (type == m_footerType)
        return;
    m_footerType = type;
    QLayout *row = m_footer->layout();
    while (row->count() > 1) {
        QLayoutItem *item = row->takeAt(0);
        delete item->widget();
        delete item;
    }
    const auto actions = PaneroTypeActions::actions(type, 1, PaneroTools::self()->available());
    int index = 0;
    for (const auto &action : actions) {
        auto *button = new QToolButton(m_footer);
        button->setObjectName(QStringLiteral("quickViewAction-") + action.id);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setIcon(PaneroToolIcons::icon(action.icon));
        const QString text = KLocalizedString::removeAcceleratorMarker(action.text);
        button->setToolTip(text);
        // the first action (Open in …) is named; the others are icons with tooltips
        if (index == 0) {
            button->setText(text);
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }
        const QString id = action.id;
        connect(button, &QToolButton::clicked, this, [this, id]() {
            // a PDF continues at the page shown here, audio and video at the time (TOOLS-SPEC §1.4)
            QString position;
            if (m_loaded && m_loaded->kind == Kind::Pdf)
                position = QString::number(m_pdfPageNumber->value());
            else if (m_loaded && m_loaded->kind == Kind::Text && id == QLatin1String("open-text"))
                position = QString::number(textLine()); // Panero Text continues at this line
            else if (m_loaded && m_loaded->kind == Kind::Media && (id == QLatin1String("open-player") || id == QLatin1String("trim-video"))) {
                position = mediaPosition();
                if (m_mediaView && m_mediaOpen)
                    m_mediaView->setPaused(true);
            }
            emit typeActionRequested(id, m_item.url, position);
        });
        static_cast<QHBoxLayout *>(row)->insertWidget(index++, button);
    }
    m_footer->setVisible(!actions.isEmpty());
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QStringList ids;
        for (const auto &action : actions)
            ids << action.id;
        qInfo("ui: quick view actions %s", ids.isEmpty() ? "none" : qPrintable(ids.join(QLatin1Char(','))));
        // where the buttons are once laid out, for the window tests (screen coordinates)
        QWidget *footer = m_footer;
        QTimer::singleShot(300, footer, [footer]() {
            QStringList places;
            for (QToolButton *button : footer->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly)) {
                if (!button->isVisible() || !button->objectName().startsWith(QLatin1String("quickViewAction-")))
                    continue;
                const QPoint centre = button->mapToGlobal(button->rect().center());
                places << QStringLiteral("%1=%2,%3").arg(button->objectName().mid(16)).arg(centre.x()).arg(centre.y());
            }
            if (!places.isEmpty())
                qInfo("ui: quick view footer %s", qPrintable(places.join(QLatin1Char(' '))));
        });
    }
}

int PaneroQuickView::textLine() const
{
    // the source's first line in view; formatted Markdown has no lines, so
    // the place is the same share of the source as of the formatted text
    if (m_markdown->isVisible()) {
        const QScrollBar *bar = m_markdown->verticalScrollBar();
        if (bar->maximum() <= 0)
            return 1;
        const double share = double(bar->value()) / bar->maximum();
        return 1 + int(share * (m_text->document()->blockCount() - 1));
    }
    return m_text->fileLine(m_text->cursorForPosition(QPoint(0, 0)).blockNumber());
}

void PaneroQuickView::showWaiting()
{
    m_waiting = true;
    const QString size = m_item.isDir ? QString() : shortSize(m_item.size);
    m_waitingText->setText(m_item.isDir ? i18n("This folder is on a cloud or network drive.\nPress Space to calculate its size.")
                                        : i18n("This file is on a cloud or network drive (%1).\nPress Space to load it.",
                                               size.isEmpty() ? i18n("size unknown") : size));
    m_loadButton->setText(m_item.isDir ? i18n("Calculate") : i18n("Load"));
    setDetails(m_item.isDir ? i18n("not calculated") : size);
    setPage(m_waitingPage);
}

void PaneroQuickView::loadNow()
{
    if (!m_waiting)
        return;
    m_waiting = false;
    m_forced = true;
    startLoad(true);
}

void PaneroQuickView::startLoad(bool force)
{
    const QString path = localPath();
    const bool isDir = m_item.isDir;
    const int pdfWidth = qMax(200, int((m_stack->width() - 24) * devicePixelRatioF()));
    // a file named .pdf: Panero PDF's engine now, so the worker can render the first page
    const bool triedBefore = s_pdfRendererTried;
    const PaneroPageRenderer *renderer =
        pdfRenderer(pdfSupported() && !isDir && m_item.name.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive));
    if (!triedBefore && s_pdfRendererTried)
        trace(QStringLiteral("pdf engine %1").arg(renderer ? QStringLiteral("loaded") : QStringLiteral("missing")));
    // audio and video by their names: Panero Player's engine now, so the worker can read them
    const bool mediaTriedBefore = s_mediaProviderTried;
    const PaneroMediaProvider *media =
        mediaProvider(!isDir && (m_footerType == PaneroTypeActions::Type::Video || m_footerType == PaneroTypeActions::Type::Audio));
    if (!mediaTriedBefore && s_mediaProviderTried)
        trace(QStringLiteral("media engine %1").arg(media ? QStringLiteral("loaded") : QStringLiteral("missing")));
    trace(QStringLiteral("load item=%1 forced=%2").arg(m_item.name).arg(force));
    setPage(m_loadingPage);
    auto cancel = m_cancel;
    runAsync(
        [path, isDir, force, pdfWidth, renderer, media, cancel]() {
            auto r = std::make_shared<Loaded>();
#ifdef Q_OS_WIN
            // online-only placeholders and streaming drives (Google Drive G:): reading downloads
            if (!force && (isDir ? PaneroCloudFiles::isInSyncRoot(path) && PaneroCloudFiles::avoidReading(path)
                                 : PaneroCloudFiles::avoidReading(path))) {
                r->gated = true;
                return r;
            }
#else
            Q_UNUSED(force)
#endif
            const QFileInfo fi(path);
            if (!fi.exists() && !fi.isSymLink()) {
                r->exists = false;
                return r;
            }
            r->size = fi.isDir() ? -1 : fi.size();
            r->modified = fi.lastModified();
            r->created = fi.birthTime();
            r->permissions = permissionString(fi);
            r->owner = fi.owner();
            if (!r->owner.isEmpty() && !fi.group().isEmpty())
                r->owner += QLatin1Char(':') + fi.group();
            if (fi.isSymLink())
                r->linkTarget = fi.symLinkTarget();
            const QMimeDatabase db;
            if (!fi.isDir() && !fi.isFile()) {
                // pipes, sockets, devices: reading could wait forever
                r->mime = db.mimeTypeForFile(fi, QMimeDatabase::MatchExtension).name();
                r->mimeComment = db.mimeTypeForName(r->mime).comment();
                r->kind = Kind::Other;
                return r;
            }
            r->mime = isDir || fi.isDir() ? QStringLiteral("inode/directory") : mimeTypeOf(path);
            r->mimeComment = db.mimeTypeForName(r->mime).comment();
            if (*cancel)
                return r;
            const QByteArray head = fi.isDir() ? QByteArray() : readHead(path, 4096);
            r->kind = classify(r->mime, fi.isDir(), head);
            if (!fi.isDir() && !fi.isReadable()) {
                r->kind = Kind::Other;
                r->error = QStringLiteral("unreadable");
                return r;
            }
            switch (r->kind) {
            case Kind::Text:
                r->text = loadText(path);
                if (!r->text.error.isEmpty())
                    r->kind = Kind::Other;
                break;
            case Kind::Image:
                r->image = loadImage(path);
                if (r->image.image.isNull())
                    r->kind = Kind::Other;
                break;
            case Kind::Archive:
                r->archive = listArchive(path, r->mime, ArchiveLimit, cancel.get());
                if (r->archive.entries.isEmpty() && !r->archive.error.isEmpty())
                    r->kind = Kind::Other;
                break;
            case Kind::Pdf:
                if (!renderer) {
                    r->needsPdfEngine = true; // a PDF without the .pdf name: loaded, then read again
                    break;
                }
                r->pdf = renderer->renderPage(path, 0, pdfWidth, true);
                if (r->pdf.page.isNull())
                    r->kind = Kind::Other;
                break;
            case Kind::Media:
                if (!media) {
                    r->needsMediaEngine = true; // audio or video under another name: loaded, then read again
                    break;
                }
                // an audio file's cover and tags; a video's length and size (its first frame comes from the player)
                r->media = media->probe(path, r->mime.startsWith(QLatin1String("audio/")) ? CoverSide : 0);
                break;
            default:
                break;
            }
            return r;
        },
        [this, force](const std::shared_ptr<Loaded> &r) {
            if (r->needsPdfEngine) {
                if (!s_pdfRendererTried && pdfRenderer(true)) {
                    trace(QStringLiteral("pdf engine loaded"));
                    startLoad(force);
                    return;
                }
                r->kind = Kind::Other;
            }
            if (r->needsMediaEngine && !s_mediaProviderTried && mediaProvider(true)) {
                trace(QStringLiteral("media engine loaded"));
                startLoad(force);
                return;
            }
            showLoaded(r);
        });
}

void PaneroQuickView::showLoaded(const std::shared_ptr<Loaded> &r)
{
    m_loaded = r;
    if (r->gated) {
        showWaiting();
        return;
    }
    if (!r->exists) {
        m_emptyLabel->setText(i18n("This item no longer exists."));
        setPage(m_emptyPage);
        return;
    }
    switch (r->kind) {
    case Kind::Folder:
        startFolderStats();
        return;
    case Kind::Image: {
        const ImageResult &img = r->image;
        if (!img.animationData.isEmpty())
            m_image->setAnimation(img.animationData, img.format, img.image);
        else
            m_image->setImage(img.image, img.originalSize);
        setPage(m_image);
        updateHeader();
        return;
    }
    case Kind::Text: {
        const TextResult &t = r->text;
#ifdef PANERO_HAVE_SYNTAX
        // Destruction removes queued rehighlights that refer to the old text blocks.
        delete m_highlighter;
        m_highlighter = nullptr;
#endif
        bool code = false;
#ifdef PANERO_HAVE_SYNTAX
        const bool dark = palette().color(QPalette::Base).lightness() < 128;
        const KSyntaxHighlighting::Theme theme = syntaxRepository()->defaultTheme(dark ? KSyntaxHighlighting::Repository::DarkTheme
                                                                                        : KSyntaxHighlighting::Repository::LightTheme);
        KSyntaxHighlighting::Definition def = syntaxRepository()->definitionForFileName(m_item.name);
        if (!def.isValid())
            def = syntaxRepository()->definitionForMimeType(r->mime);
        code = def.isValid() && def.name() != QLatin1String("None");
#endif
        const bool prose = !code && (r->mime == QLatin1String("text/plain") || r->mime == QLatin1String("text/markdown"));
        m_text->clear();
        m_text->setLineWrapMode(prose ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
        m_text->setText(t.shown, t.breaks);
#ifdef PANERO_HAVE_SYNTAX
        // (one line of 380 KB is minified: its colours tell nothing and take a second)
        if (code && t.breaks.isEmpty() && t.text.size() <= HighlightLimit) {
            m_highlighter = new KSyntaxHighlighting::SyntaxHighlighter(m_text->document());
            m_highlighter->setTheme(theme);
            m_highlighter->setDefinition(def);
            m_text->setThemeColors(QColor::fromRgba(theme.editorColor(KSyntaxHighlighting::Theme::BackgroundColor)),
                                   QColor::fromRgba(theme.textColor(KSyntaxHighlighting::Theme::Normal)));
        } else {
            m_text->setThemeColors(QColor(), QColor());
        }
#endif
        m_text->moveCursor(QTextCursor::Start);
        m_isMarkdown = isMarkdown(r->mime, m_item.name) && t.text.size() <= MarkdownFormatLimit;
        if (m_isMarkdown) {
            QElapsedTimer formatting;
            formatting.start();
            m_markdown->showMarkdown(t.text, QFileInfo(m_item.url.toLocalFile()).absolutePath());
            trace(QStringLiteral("markdown formatted in %1 ms").arg(formatting.elapsed()));
        }
        updateMarkdownMode();
        setPage(m_textPage);
        updateHeader();
        return;
    }
    case Kind::Archive: {
        const ArchiveResult &a = r->archive;
        m_archiveList->setUpdatesEnabled(false);
        m_archiveList->clear();
        QList<QTreeWidgetItem *> items;
        items.reserve(a.entries.size());
        const QIcon folderIcon = Icon(QStringLiteral("folder"));
        const QIcon fileIcon = Icon(QStringLiteral("text-x-generic"));
        for (const ArchiveEntry &e : a.entries) {
            auto *it = new QTreeWidgetItem;
            it->setText(0, e.path);
            it->setIcon(0, e.isDir ? folderIcon : fileIcon);
            if (!e.isDir) {
                it->setText(1, shortSize(e.size));
                it->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            }
            it->setText(2, formatDate(e.date));
            items.append(it);
        }
        m_archiveList->addTopLevelItems(items);
        m_archiveList->setUpdatesEnabled(true);
        QString summary = i18np("1 file", "%1 files", a.files) + QStringLiteral(", ") + i18np("1 folder", "%1 folders", a.folders);
        if (a.totalSize > 0)
            summary += QStringLiteral(", ") + i18n("%1 unpacked", shortSize(a.totalSize));
        if (a.truncated)
            summary += QStringLiteral(" - ") + i18n("only the first %1 entries are listed", a.entries.size());
        m_archiveSummary->setText(summary);
        setPage(m_archivePage);
        updateHeader();
        return;
    }
    case Kind::Pdf:
        {
            const QSignalBlocker blocker(m_pdfPageNumber);
            m_pdfPageNumber->setRange(1, r->pdf.pageCount);
            m_pdfTotal->setText(i18n("of %1", r->pdf.pageCount));
        }
        setPage(m_pdfPage);
        m_pdfScroll->setDocument(r->pdf.pageSizes, r->pdf.page);
        updateHeader();
        return;
    case Kind::Media:
        showMedia(r);
        return;
    case Kind::None:
    case Kind::Other:
        break;
    }
    QString note;
    if (r->error == QLatin1String("unreadable"))
        note = i18n("This file cannot be read (no permission).");
    else if (r->mime == QLatin1String("application/pdf") && !pdfSupported())
        note = i18n("PDF pages are not shown in this build of Panero. Use Open to read it.");
    else if (!r->archive.error.isEmpty())
        note = r->archive.error == QLatin1String("no-tool")
            ? i18n("This archive type needs 7-Zip or unrar to list its contents.")
            : i18n("The archive could not be read: %1", r->archive.error);
    else if (!r->image.error.isEmpty())
        note = i18n("The image could not be read: %1", r->image.error);
    else if (!r->pdf.error.isEmpty() && r->pdf.error != QLatin1String("unsupported"))
        note = r->pdf.error == QLatin1String("locked") ? i18n("This PDF is password protected.") : i18n("The PDF could not be read.");
    showInfo(note);
}

void PaneroQuickView::updateHeader()
{
    if (!m_loaded)
        return;
    const Loaded &r = *m_loaded;
    QStringList parts;
    switch (r.kind) {
    case Kind::Image: {
        const ImageResult &img = r.image;
        if (img.originalSize.isValid())
            parts << QStringLiteral("%1 × %2").arg(img.originalSize.width()).arg(img.originalSize.height());
        if (!img.format.isEmpty())
            parts << QString::fromLatin1(img.format).toUpper();
        if (img.frameCount > 1)
            parts << i18np("1 frame", "%1 frames", img.frameCount);
        parts << shortSize(r.size);
        if (!img.exifDate.isEmpty())
            parts << i18nc("photo taken at date", "taken %1", img.exifDate);
        parts << QStringLiteral("%1%").arg(qRound(m_image->effectiveZoom() * 100));
        break;
    }
    case Kind::Text:
        parts << QString::fromLatin1(r.text.encoding) << shortSize(r.size);
        if (r.text.truncated)
            parts << i18n("first %1 shown", KFormat().formatByteSize(double(TextLimit)));
        break;
    case Kind::Archive:
        parts << r.mimeComment << shortSize(r.size);
        break;
    case Kind::Pdf:
        parts << i18np("1 page", "%1 pages", r.pdf.pageCount) << shortSize(r.size);
        break;
    case Kind::Media:
        if (r.media.duration > 0)
            parts << PaneroMediaBar::timeText(r.media.duration, r.media.duration);
        if (r.media.size.isValid())
            parts << QStringLiteral("%1 × %2").arg(r.media.size.width()).arg(r.media.size.height());
        parts << r.mimeComment << shortSize(r.size);
        break;
    default:
        parts << r.mimeComment << shortSize(r.size);
        break;
    }
    parts.removeAll(QString());
    setDetails(parts.join(QStringLiteral(" · ")));
}

void PaneroQuickView::showInfo(const QString &note)
{
    while (m_infoForm->rowCount() > 0)
        m_infoForm->removeRow(0);
    auto addRow = [this](const QString &label, const QString &value) {
        if (value.isEmpty())
            return;
        auto *v = new QLabel(value);
        v->setTextFormat(Qt::PlainText);
        v->setWordWrap(true);
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_infoForm->addRow(label, v);
    };
    const Loaded *r = m_loaded.get();
    addRow(i18n("Name:"), m_item.name);
    QString type;
    if (r && !r->mimeComment.isEmpty()) {
        type = r->mimeComment;
    } else {
        // from the name only: nothing is read here
        const QList<QMimeType> byName = QMimeDatabase().mimeTypesForFileName(m_item.name);
        type = m_item.isDir ? i18n("Folder") : !byName.isEmpty() ? byName.first().comment() : QString();
    }
    addRow(i18n("Type:"), type);
    addRow(i18n("Size:"), formatSize(r && r->size >= 0 ? r->size : m_item.size));
    addRow(i18n("Modified:"), formatDate(r && r->modified.isValid() ? r->modified : m_item.modified));
    if (r) {
        addRow(i18n("Created:"), formatDate(r->created));
        addRow(i18n("Permissions:"), r->permissions);
        addRow(i18n("Owner:"), r->owner);
        addRow(i18n("Link to:"), r->linkTarget);
    }
    addRow(i18n("Location:"), m_item.url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash).toDisplayString(QUrl::PreferLocalFile));
    m_infoNote->setText(note);
    m_infoNote->setVisible(!note.isEmpty());
    m_hexButton->setVisible(!m_item.isDir && !localPath().isEmpty() && r && !r->mime.startsWith(QLatin1String("inode/")));
    m_openButton->setVisible(!m_item.isDir && !m_onlyShows);
    setPage(m_infoPage);
    if (r) {
        QStringList parts{r->mimeComment, shortSize(r->size)};
        parts.removeAll(QString());
        setDetails(parts.join(QStringLiteral(" · ")));
    } else {
        setDetails(shortSize(m_item.size));
    }
}

void PaneroQuickView::requestHex()
{
    const QString path = localPath();
    if (path.isEmpty())
        return;
    m_hex->setPlainText(i18n("Loading…"));
    m_hex->show();
    runAsync(
        [path]() {
            QString error;
            const QByteArray data = readHead(path, HexLimit, &error);
            return error.isEmpty() ? hexDump(data) : error;
        },
        [this](const QString &text) {
            m_hex->setPlainText(text);
            m_hex->setFocus();
        });
}

// ---------------------------------------------------------------- folders

void PaneroQuickView::startFolderStats()
{
    const QString path = localPath();
    if (path.isEmpty())
        return;
    cancelWork();
    m_folderRunning = true;
    m_folderStop->setText(i18n("Stop"));
    m_folderStop->show();
    m_folderList->clear();
    m_folderSummary->setText(i18n("Calculating…"));
    setDetails(i18n("calculating…"));
    setPage(m_folderPage);
    auto cancel = m_cancel;
    QPointer<PaneroQuickView> self(this);
    const quint64 generation = m_generation;
    runAsync(
        [path, cancel, self, generation]() {
            return folderStats(path, *cancel, [self, generation](const FolderStats &partial) {
                QMetaObject::invokeMethod(
                    qApp,
                    [self, generation, partial]() {
                        if (self && self->m_generation == generation)
                            self->showFolderStats(partial);
                    },
                    Qt::QueuedConnection);
            });
        },
        [this](const FolderStats &stats) {
            m_folderRunning = false;
            showFolderStats(stats);
        });
}

void PaneroQuickView::showFolderStats(const FolderStats &s)
{
    QString text = QStringLiteral("<p style='font-size:large'><b>%1</b></p>").arg(formatSize(s.totalSize).toHtmlEscaped());
    text += QStringLiteral("<p>%1<br>%2</p>")
                .arg(i18np("1 file", "%1 files", s.files).toHtmlEscaped(), i18np("1 folder", "%1 folders", s.folders).toHtmlEscaped());
    if (s.errors > 0)
        text += QStringLiteral("<p>%1</p>").arg(i18np("1 folder could not be read", "%1 folders could not be read", s.errors).toHtmlEscaped());
    if (!s.finished)
        text += QStringLiteral("<p><i>%1</i></p>").arg(i18n("Calculating…").toHtmlEscaped());
    m_folderSummary->setText(text);
    m_folderList->clear();
    for (const FolderEntry &e : s.largest) {
        auto *it = new QTreeWidgetItem(m_folderList);
        it->setText(0, e.name);
        it->setIcon(0, Icon(e.isDir ? QStringLiteral("folder") : QStringLiteral("text-x-generic")));
        it->setText(1, shortSize(e.size));
        it->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        if (s.totalSize > 0) {
            it->setText(2, QStringLiteral("%1%").arg(double(e.size) * 100.0 / double(s.totalSize), 0, 'f', 1));
            it->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        }
    }
    if (s.finished) {
        trace(QStringLiteral("folder done item=%1 files=%2 folders=%3 size=%4").arg(m_item.name).arg(s.files).arg(s.folders).arg(s.totalSize));
        m_folderStop->setText(i18n("Calculate Again"));
        setDetails(shortSize(s.totalSize));
    } else {
        setDetails(i18n("%1 so far", shortSize(s.totalSize)));
    }
}

// ---------------------------------------------------------------- PDF

void PaneroQuickView::loadPdfPage(int index, int width)
{
    const QString path = localPath();
    const auto cancel = m_cancel;
    const PaneroPageRenderer *renderer = pdfRenderer(false);
    if (!renderer)
        return;
    runAsync([path, index, width, renderer, cancel]() { return *cancel ? PdfResult{} : renderer->renderPage(path, index, width, false); },
             [this, index](const PdfResult &result) {
                 m_pdfScroll->setPageImage(index, result.pageIndex == index ? result.page : QImage());
                 if (result.pageIndex == index && !result.page.isNull())
                     trace(QStringLiteral("pdf rendered page=%1 item=%2").arg(index + 1).arg(m_item.name));
             });
}

// ---------------------------------------------------------------- text search

void PaneroQuickView::openFind()
{
    m_findBar->show();
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

namespace
{
template<class View>
bool findWrapping(View *view, const QString &needle, QTextDocument::FindFlags flags, bool backwards)
{
    bool found = view->find(needle, flags);
    if (!found) {
        // wrap around
        QTextCursor c = view->textCursor();
        c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
        view->setTextCursor(c);
        found = view->find(needle, flags);
    }
    return found;
}

bool findInView(QTextEdit *rich, QPlainTextEdit *plain, const QString &needle, QTextDocument::FindFlags flags, bool backwards)
{
    return rich ? findWrapping(rich, needle, flags, backwards) : findWrapping(plain, needle, flags, backwards);
}
} // namespace

void PaneroQuickView::updateMarkdownMode()
{
    const bool formatted = m_isMarkdown && !m_showMarkdownSource;
    m_markdownBar->setVisible(m_isMarkdown);
    m_markdownFormatted->setChecked(formatted);
    m_markdownSource->setChecked(!formatted);
    const bool hadFocus = m_text->hasFocus() || m_markdown->hasFocus();
    m_markdown->setVisible(formatted);
    m_text->setVisible(!formatted);
    if (hadFocus)
        textView()->setFocus();
}

QWidget *PaneroQuickView::textView() const
{
    return m_markdown->isVisibleTo(m_textPage) ? static_cast<QWidget *>(m_markdown) : m_text;
}

void PaneroQuickView::findNext(bool backwards)
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty()) {
        m_findStatus->clear();
        return;
    }
    QTextDocument::FindFlags flags;
    if (backwards)
        flags |= QTextDocument::FindBackward;
    bool found = findInView(m_markdown->isVisible() ? static_cast<QTextEdit *>(m_markdown) : nullptr,
                            m_markdown->isVisible() ? nullptr : m_text, needle, flags, backwards);
    m_findStatus->setText(found ? QString() : i18n("Not found"));
}

// ---------------------------------------------------------------- keyboard / focus

void PaneroQuickView::focusContent()
{
    QWidget *page = m_stack->currentWidget();
    QWidget *target = page;
    if (page == m_textPage)
        target = textView();
    else if (page == m_pdfPage)
        target = m_pdfScroll;
    else if (page == m_archivePage)
        target = m_archiveList;
    else if (page == m_folderPage)
        target = m_folderList;
    else if (page == m_waitingPage)
        target = m_loadButton;
    else if (page == m_mediaPage)
        target = m_mediaBar->playButton();
    else if (page == m_infoPage)
        target = m_hex->isVisible() ? static_cast<QWidget *>(m_hex) : m_onlyShows ? m_hexButton : m_openButton;
    trace(QStringLiteral("focus=view"));
    if (target) {
        if (target->focusPolicy() == Qt::NoFocus)
            target->setFocusPolicy(Qt::StrongFocus);
        target->setFocus(Qt::TabFocusReason);
    }
}

bool PaneroQuickView::wantsEscape() const
{
    return m_findBar->isVisible() && m_findEdit->hasFocus();
}

bool PaneroQuickView::eventFilter(QObject *watched, QEvent *event)
{
    if (m_mediaView && m_mediaOpen && (watched == m_mediaBar->playButton() || watched == m_mediaView->widget())) {
        // the media page: Space plays (the focused play button), ←/→ five seconds, M mutes; a click on a video plays
        if (event->type() == QEvent::ShortcutOverride) {
            // these keys are the page's, not the main window's shortcuts
            auto *ke = static_cast<QKeyEvent *>(event);
            if ((ke->key() == Qt::Key_Left || ke->key() == Qt::Key_Right || ke->key() == Qt::Key_M) && ke->modifiers() == Qt::NoModifier) {
                event->accept();
                return true;
            }
        } else if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            const PaneroMediaView::State state = m_mediaView->state();
            if ((ke->key() == Qt::Key_Left || ke->key() == Qt::Key_Right) && ke->modifiers() == Qt::NoModifier) {
                const qint64 to = state.position + (ke->key() == Qt::Key_Left ? -5000 : 5000);
                m_mediaView->seek(qBound<qint64>(0, to, state.duration > 0 ? state.duration : to), true);
                return true;
            }
            if (ke->key() == Qt::Key_M && ke->modifiers() == Qt::NoModifier) {
                m_mediaView->setMuted(!state.muted);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease && watched == m_mediaView->widget()
                   && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            m_mediaView->setPaused(!m_mediaView->state().paused);
            m_mediaBar->playButton()->setFocus(Qt::MouseFocusReason);
            return true;
        }
    }
    if ((watched == m_text || watched == m_markdown) && (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)
        && static_cast<QKeyEvent *>(event)->matches(QKeySequence::Copy)) {
        // the text that is marked here; without any, Ctrl+C copies the file as in the panel
        const bool marked = watched == m_text ? m_text->textCursor().hasSelection() : m_markdown->textCursor().hasSelection();
        if (marked) {
            event->accept();
            if (event->type() == QEvent::KeyPress) {
                if (watched == m_text)
                    m_text->copy();
                else
                    m_markdown->copy();
            }
            return true;
        }
    }
    if (event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (watched == m_text || watched == m_markdown) {
            if ((ke->key() == Qt::Key_F && ke->modifiers() == Qt::ControlModifier) || ke->key() == Qt::Key_F7
                || (ke->key() == Qt::Key_Slash && ke->modifiers() == Qt::NoModifier)) {
                openFind();
                return true;
            }
            if (ke->key() == Qt::Key_F3) {
                if (m_findEdit->text().isEmpty())
                    openFind();
                else
                    findNext(ke->modifiers() & Qt::ShiftModifier);
                return true;
            }
        } else if (watched == m_findEdit) {
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                findNext(ke->modifiers() & Qt::ShiftModifier);
                return true;
            }
            if (ke->key() == Qt::Key_Escape) {
                m_findBar->hide();
                textView()->setFocus();
                return true;
            }

        }
    }
    return QWidget::eventFilter(watched, event);
}

void PaneroQuickView::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange && m_loaded && m_loaded->kind == Kind::Text) {
        // dark/light theme switch: highlight with the matching colours
        auto loaded = m_loaded;
        showLoaded(loaded);
    }
    QWidget::changeEvent(event);
}
