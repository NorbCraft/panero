/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROQUICKVIEW_H
#define PANEROQUICKVIEW_H

#include "paneroquickviewdata.h"
#include "../ToolKit/panerotypeactions.h"

#include <QDateTime>
#include <QPointer>
#include <QUrl>
#include <QWidget>

#include <memory>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class PaneroImageCanvas;
class QuickHeaderText;
class QuickTextView;
class PaneroMarkdownView;
class QuickPdfView;
class PaneroMediaBar;
class PaneroMediaView;
class QFormLayout;
class QTimer;
namespace KSyntaxHighlighting
{
class SyntaxHighlighter;
}

/**
 * Quick View (D-022, Total Commander's Ctrl+Q): shows the item under the
 * cursor of the active panel in place of the other panel. Images, text and
 * code, folder sizes, archive contents, PDF pages, audio/video, file info and
 * a hex view. Files are read only in worker threads (D-018); on cloud and
 * network mounts and for online-only placeholders nothing is read until the
 * user asks for it (Space or the Load button).
 */
class PaneroQuickView : public QWidget
{
    Q_OBJECT
public:
    struct Item {
        QUrl url;
        QString name;
        QString iconName;
        bool isDir = false;
        bool isParent = false; ///< ".."
        qint64 size = -1;      ///< from the listing (-1: unknown)
        QDateTime modified;
    };

    explicit PaneroQuickView(QWidget *parent = nullptr);
    ~PaneroQuickView() override;

    /// Shows @p item; loading runs in the background. Same URL: nothing happens.
    void showItem(const Item &item);
    /// Stops loading and playback and shows the empty page.
    void clear();
    QUrl currentUrl() const { return m_item.url; }
    /// A cloud/network file is shown with "Press Space to load" and not loaded yet.
    bool waitingForLoad() const { return m_waiting; }
    /// Loads the waiting cloud/network file (Space or a click).
    void loadNow();
    /// Gives the keyboard focus to the content (text, image, list, player).
    void focusContent();
    /// Beside the files of a dialog: no buttons that open the file in a program.
    void setOnlyShows();
    /// The content handles Esc itself (find bar open).
    bool wantsEscape() const;
    /// The page on screen: "empty", "waiting", "loading", "image", "text", "folder",
    /// "archive", "pdf", "media", "info" (used by tests and the GUI test log).
    QString pageName() const;
    /// PANERO_QUICKVIEW_TRACE=1: one line per event on stderr (GUI tests)
    static void trace(const QString &line);

signals:
    void closeRequested();
    void openRequested(const QUrl &url);
    /// A file-type action (FM-1, PaneroTypeActions) chosen in the footer.
    void typeActionRequested(const QString &id, const QUrl &url, const QString &position);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    struct Loaded;
    void startLoad(bool force);
    void showLoaded(const std::shared_ptr<Loaded> &loaded);
    /// The line of the text shown at the top, for Panero Text's "Open in Text".
    int textLine() const;
    void showWaiting();
    void updateFooter(const QString &path);
    void showInfo(const QString &note = QString());
    void startFolderStats();
    void showFolderStats(const PaneroQuickViewData::FolderStats &stats);
    void loadPdfPage(int index, int width);
    void requestHex();
    void setDetails(const QString &text);
    void setPage(QWidget *page);
    void cancelWork();
    void stopMedia();
    void showMedia(const std::shared_ptr<Loaded> &loaded);
    void mediaChanged();
    /// The position to continue at in the Player ("" from the start or resumed there)
    QString mediaPosition() const;
    void openFind();
    void findNext(bool backwards);
    /// Markdown: the formatted view or the source (TOOLS-SPEC §8)
    void updateMarkdownMode();
    /// the text page's view in use: the source or the formatted Markdown
    QWidget *textView() const;
    void updateHeader();
    QString localPath() const;
    template<typename Work, typename Done>
    void runAsync(Work work, Done done);

    QWidget *buildEmptyPage();
    QWidget *buildWaitingPage();
    QWidget *buildTextPage();
    QWidget *buildFolderPage();
    QWidget *buildArchivePage();
    QWidget *buildPdfPage();
    QWidget *buildMediaPage();
    QWidget *buildInfoPage();

    Item m_item;
    std::shared_ptr<Loaded> m_loaded;
    quint64 m_generation = 0;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    bool m_waiting = false;
    bool m_forced = false; ///< a cloud file the user asked to load
    bool m_onlyShows = false; ///< in a dialog (setOnlyShows)

    // header
    QLabel *m_icon = nullptr;
    QuickHeaderText *m_title = nullptr; ///< the name and the details
    QToolButton *m_close = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_footer = nullptr;
    PaneroTypeActions::Type m_footerType = PaneroTypeActions::Type::None;

    // pages
    QWidget *m_emptyPage = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QWidget *m_waitingPage = nullptr;
    QLabel *m_waitingText = nullptr;
    QPushButton *m_loadButton = nullptr;
    QWidget *m_loadingPage = nullptr;
    PaneroImageCanvas *m_image = nullptr;
    QWidget *m_textPage = nullptr;
    QuickTextView *m_text = nullptr;
    PaneroMarkdownView *m_markdown = nullptr;
    QWidget *m_markdownBar = nullptr;
    QToolButton *m_markdownFormatted = nullptr;
    QToolButton *m_markdownSource = nullptr;
    bool m_isMarkdown = false;      ///< the shown text is Markdown (and small enough to format)
    bool m_showMarkdownSource = false; ///< the user chose Source (kept while Panero runs)
    QWidget *m_findBar = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QLabel *m_findStatus = nullptr;
    KSyntaxHighlighting::SyntaxHighlighter *m_highlighter = nullptr;
    QWidget *m_folderPage = nullptr;
    QLabel *m_folderSummary = nullptr;
    QTreeWidget *m_folderList = nullptr;
    QPushButton *m_folderStop = nullptr;
    QWidget *m_archivePage = nullptr;
    QLabel *m_archiveSummary = nullptr;
    QTreeWidget *m_archiveList = nullptr;
    QWidget *m_pdfPage = nullptr;
    QSpinBox *m_pdfPageNumber = nullptr;
    QLabel *m_pdfTotal = nullptr;
    QuickPdfView *m_pdfScroll = nullptr;
    QToolButton *m_pdfPrev = nullptr;
    QToolButton *m_pdfNext = nullptr;
    QWidget *m_mediaPage = nullptr;
    QWidget *m_mediaAudio = nullptr; ///< an audio file: its cover (or icon) and tags
    QLabel *m_mediaCover = nullptr;
    QLabel *m_mediaTitle = nullptr;
    QLabel *m_mediaArtist = nullptr; ///< "artist · album"
    PaneroMediaBar *m_mediaBar = nullptr;
    /// Panero Player's view (libmpv, PaneroMediaProvider): made when the first
    /// audio or video file is shown; nullptr without the Player
    PaneroMediaView *m_mediaView = nullptr;
    QString m_mediaError; ///< the error already shown for the file
    bool m_mediaOpen = false; ///< the view has a file
    bool m_mediaPaused = true; ///< as last traced
    QWidget *m_infoPage = nullptr;
    QFormLayout *m_infoForm = nullptr;
    QLabel *m_infoNote = nullptr;
    QPushButton *m_hexButton = nullptr;
    QPushButton *m_openButton = nullptr;
    QPlainTextEdit *m_hex = nullptr;
    bool m_folderRunning = false;
};

#endif // PANEROQUICKVIEW_H
