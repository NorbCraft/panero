/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFWINDOW_H
#define PANEROPDFWINDOW_H

#include "../ToolKit/panerosafewriter.h"
#include "paneropdfdocument.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QMap>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <memory>

class PaneroNotice;
class PaneroPdfFillMode;
class PaneroPdfPageColumn;
class PaneroPdfPagesMode;
class PaneroPdfPrintMode;
class PaneroToolHost;
class PaneroPdfView;
class PaneroSegmented;
class PaneroStartPage;
class PaneroStatusLine;
class PaneroHeaderButton;
class PaneroToolHeader;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class QTreeWidget;

/**
 * A Panero PDF document (Phase 26, TOOLS-SPEC §2.1), a tab of a PaneroTabbedWindow
 * (D-066): the tool header, the page
 * column (pages or outline, can be hidden), the pages one below the other,
 * and the status line. Search is a field in the header (Ctrl+F); the hits
 * are found on a worker, page by page from the page being read. Full screen
 * is a presentation: one page per screen. The last page read is remembered
 * per file. Without a file the window shows its start page with the recent
 * files.
 */
class PaneroPdfWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit PaneroPdfWindow(QWidget *parent = nullptr);
    ~PaneroPdfWindow() override;

    /// Opens @p path at @p page (0-based); -1: where the reader left it.
    /// @p print: Print mode once it is open.
    void openFile(const QString &path, int page = -1, bool print = false);
    /// Opens @p path in the Pages mode (the file manager's "Extract Pages…").
    void openInPages(const QString &path);
    /// The file shown, or the one being opened.
    QString path() const { return m_opening.isEmpty() ? m_path : m_opening; }
    /// No file shown and none being opened (the start page, or a file that could not
    /// be opened): a file opened from Panero comes into this tab.
    bool isBlank() const { return !m_document && m_opening.isEmpty(); }
    void goToPage(int page);
    /// Print mode (Ctrl+P): the mode bar and the print panel.
    void beginPrint();
    void endPrint();
    /// Pages mode: the pages as a grid to turn, take out, move and insert.
    void beginPages();
    void endPages();
    /// Fill & Sign mode: the form's fields, signatures and notes on the pages.
    void beginFill();
    void endFill();
    /// Reads the file again when this window shows @p path (Panero's Undo put it back).
    Q_INVOKABLE void reloadIfShowing(const QString &path);

    /// Panero's Undo and Activity, from the plugin's host (paneropdftool.cpp).
    static void setHost(PaneroToolHost *host);
    /// How a document opens another PDF: in a tab of its window, or the tab that
    /// already shows it (set by the plugin, which keeps the windows).
    static void setOpener(const std::function<void(const QString &)> &opener);

    /// The recent files of Panero PDF, most recent first.
    static QStringList recentFiles();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    struct SearchState;

    void buildHeader();
    void buildSideColumn();
    void buildStartPage();
    /// Panero's file chooser in this window (TOOLS-SPEC §1.5).
    void chooseFile();
    void load(const QString &path, const QByteArray &password, int page);
    void loaded(const std::shared_ptr<PaneroPdfDocument> &document, PaneroPdfDocument::Status status, const PaneroSafeWriter::Original &original,
                const QString &path, const QByteArray &password, int page, const QString &problem);
    /// What starts when the file is open.
    enum class After { Nothing, Print, Pages, Fill };
    /// Changes kept when Panero ended without a question (review 3-8): the notice has Continue.
    void offerUnsaved();
    /// Print, Pages or Fill & Sign starts. First the file is looked at on a worker thread:
    /// when another program wrote a new version since it was read, that one is read before;
    /// when it is gone, the user is told and nothing starts.
    void begin(After after);
    bool canBegin(After after) const;
    void startPrint();
    void startPages();
    void startFill();
    void showOutline();
    void updateStatus();
    void updateZoomButton();
    void pageChanged(int page);
    void rememberPage();
    void showProperties();
    void askToOpenLink(const QString &url);
    void escape();
    void traceGeometry();

    void startSearch();
    void stopSearch();
    void collectHits();
    void moveHit(int step);

    void presentation();

    QString m_path;
    QString m_opening; ///< the file being opened, until it is shown or refused
    std::shared_ptr<PaneroPdfDocument> m_document;
    quint64 m_loadGeneration = 0;
    QElapsedTimer m_openTimer; ///< from asking to open to the first page shown
    bool m_firstPageShown = false;

    PaneroToolHeader *m_header = nullptr;
    QStackedWidget *m_stack = nullptr;
    PaneroStartPage *m_startPage = nullptr;
    QAction *m_open = nullptr;
    QLabel *m_message = nullptr;
    QWidget *m_reader = nullptr;
    QWidget *m_side = nullptr;
    PaneroSegmented *m_sideChoice = nullptr;
    QStackedWidget *m_sideStack = nullptr;
    PaneroPdfPageColumn *m_pages = nullptr;
    QTreeWidget *m_outline = nullptr;
    PaneroPdfView *m_view = nullptr;
    PaneroStatusLine *m_status = nullptr;

    QAction *m_sideToggle = nullptr;
    QAction *m_previous = nullptr;
    QAction *m_next = nullptr;
    QLineEdit *m_pageField = nullptr;
    QLabel *m_pageCount = nullptr;
    QLineEdit *m_searchField = nullptr;
    PaneroHeaderButton *m_zoomButton = nullptr;
    QAction *m_zoomIn = nullptr;
    QAction *m_zoomOut = nullptr;
    QAction *m_fitWidth = nullptr;
    QAction *m_fitPage = nullptr;
    QAction *m_presentation = nullptr;
    QAction *m_print = nullptr;
    QList<QAction *> m_documentActions; ///< enabled once a file is open
    QList<QAction *> m_readingActions; ///< not in Print mode

    PaneroPdfPrintMode *m_printMode = nullptr;
    PaneroPdfPagesMode *m_pagesMode = nullptr;
    QAction *m_pagesAction = nullptr;
    PaneroPdfFillMode *m_fillMode = nullptr;
    QAction *m_fillAction = nullptr;
    int m_rotationBeforeFill = 0; ///< the view is unturned in Fill & Sign
    QAction *m_hostUndo = nullptr; ///< Panero's one Undo (Ctrl+Z)
    PaneroNotice *m_notice = nullptr;
    QByteArray m_password; ///< the open file's, in memory only, for printing it
    PaneroSafeWriter::Original m_original; ///< the open file as it was just before it was read
    After m_whenOpen = After::Nothing;
    bool m_readAgain = false;
    bool m_looking = false; ///< begin() waits for the drive
    bool m_readOnly = false; ///< the file, when a mode began

    std::shared_ptr<SearchState> m_search;
    QTimer m_searchDelay;
    QTimer m_searchPoll;
    QMap<int, QList<QRectF>> m_hits; ///< page → hits in reading order
    int m_hitPage = -1;
    int m_hitIndex = -1;
    bool m_searching = false;
};

#endif // PANEROPDFWINDOW_H
