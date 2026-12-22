/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTEXTDOCUMENT_H
#define PANEROTEXTDOCUMENT_H

#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include <functional>

namespace KTextEditor
{
class Document;
class View;
}
class PaneroMarkdownView;
class PaneroNotice;
class PaneroPanelNotice;
class PaneroStatusLine;
class PaneroToolHeader;
class PaneroToolHost;
class QLabel;
class QListWidget;
class QSplitter;
class QStackedWidget;
class QToolButton;

/**
 * A Panero Text document (Phase 31, TOOLS-SPEC §8.1), a tab of a PaneroTabbedWindow:
 * the tool header, Kate's editor component (KTextEditor) with the Markdown preview
 * beside it, and Panero's status line. Saving is KTextEditor's own (a new file next to
 * the old one, flushed, then renamed over it; permissions kept); the first save of a
 * file in a session first puts the version from before into the Trash, which Panero's
 * Undo brings back. Kate's recovery files stay in Panero's data folder. Without a file
 * the tab shows its start page with the recent files.
 */
class PaneroTextDocument : public QMainWindow
{
    Q_OBJECT
public:
    explicit PaneroTextDocument(QWidget *parent = nullptr);
    ~PaneroTextDocument() override;

    /// Opens @p path at @p line (from 1); 0: where it was left.
    void openFile(const QString &path, int line = 0);
    QString path() const
    {
        return m_path;
    }
    /// No file shown (the start page, or a file that could not be opened): a file
    /// opened from Panero comes into this tab.
    bool isBlank() const;
    void goToLine(int line);
    /// Reads the file again when this tab shows @p path (Panero's Undo put it back).
    Q_INVOKABLE void reloadIfShowing(const QString &path);

    /// Panero's Undo and Activity, from the plugin's host (panerotexttool.cpp).
    static void setHost(PaneroToolHost *host);
    /// How a document opens another file: in a tab of its window, or the tab that
    /// already shows it (set by the plugin, which keeps the windows).
    static void setOpener(const std::function<void(const QString &)> &opener);
    /// The recent files of Panero Text, most recent first.
    static QStringList recentFiles();
    /// The file Panero Text edits for @p path: absolute, a link's target.
    static QString resolvedPath(const QString &path);
    /// Kate's settings as Panero wants them, before the editor's first use: its
    /// recovery files in Panero's data folder (never next to the user's files).
    static void prepareEditor();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildHeader();
    void buildStartPage();
    void buildStatus();
    void fillRecent();
    void chooseFile();
    void showMessage(const QString &text, const QString &button = QString(), const std::function<void()> &action = {});
    /// The file is read: checks, then into the editor.
    void load(const QString &path, int line, bool anyway);
    void loaded(int line);
    void save();
    bool saveNow();
    void saved();
    void updateTitle();
    void updateStatus();
    void updateActions();
    void updatePreview();
    void syncPreviewScroll();
    void rememberPlace();
    void addRecent();
    void showInfo();
    bool isMarkdown() const;
    QAction *editorAction(const char *name) const;
    int lineCount() const;
    /// Word wrap, line numbers, spaces and tabs, code folding, the mini map and the
    /// text size as the user last chose them under View (kept in panerorc [Text]).
    void applyViewSettings();
    void rememberViewSetting(const char *name);

    QString m_path;
    KTextEditor::Document *m_document = nullptr;
    KTextEditor::View *m_view = nullptr;
    quint64 m_loadGeneration = 0;

    PaneroToolHeader *m_header = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_startPage = nullptr;
    QListWidget *m_recent = nullptr;
    QLabel *m_recentHint = nullptr;
    QWidget *m_clearRecent = nullptr;
    QWidget *m_editorPage = nullptr;
    PaneroPanelNotice *m_bar = nullptr; ///< read only, large file
    QSplitter *m_split = nullptr;
    PaneroMarkdownView *m_preview = nullptr;
    QWidget *m_messagePage = nullptr;
    QLabel *m_message = nullptr;
    QToolButton *m_messageButton = nullptr;
    std::function<void()> m_messageAction;
    PaneroStatusLine *m_status = nullptr;
    QToolButton *m_encodingButton = nullptr;
    QToolButton *m_endingsButton = nullptr;
    QToolButton *m_typeButton = nullptr;
    PaneroNotice *m_notice = nullptr;

    QAction *m_open = nullptr;
    QAction *m_undo = nullptr;
    QAction *m_redo = nullptr;
    QAction *m_find = nullptr;
    QAction *m_previewAction = nullptr;
    QAction *m_save = nullptr;
    QAction *m_print = nullptr;
    QAction *m_info = nullptr;
    QList<QAction *> m_documentActions; ///< enabled once a file is open
    QWidget *m_viewButton = nullptr;    ///< the View menu button, enabled with them

    QTimer m_previewTimer;
    bool m_saving = false;
    bool m_closing = false;
};

#endif // PANEROTEXTDOCUMENT_H
