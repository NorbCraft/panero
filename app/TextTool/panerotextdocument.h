/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTEXTDOCUMENT_H
#define PANEROTEXTDOCUMENT_H

#include "panerobytesview.h"

#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QUrl>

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
class PaneroTextRemote;
class PaneroToolHeader;
class PaneroToolHost;
class QLabel;
class QLineEdit;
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

    enum class As {
        Suitable, ///< text in the editor, a very large text as lines, anything else as bytes
        Text, ///< in the editor, whatever it is
        Bytes
    };
    /// Opens @p location (a path, or the address of a file on a server or a phone) at
    /// @p line (from 1); 0: where it was left.
    void openFile(const QString &location, int line = 0, As as = As::Suitable);
    QString location() const
    {
        return m_location;
    }
    /// No file shown (the start page, or a file that could not be opened): a file
    /// opened from Panero comes into this tab.
    bool isBlank() const;
    void goToLine(int line);
    /// Reads the file again when this tab shows @p location (Panero's Undo put it back).
    Q_INVOKABLE void reloadIfShowing(const QString &location);

    /// Panero's Undo and Activity, from the plugin's host (panerotexttool.cpp).
    static void setHost(PaneroToolHost *host);
    /// How a document opens another file: in a tab of its window, or the tab that
    /// already shows it (set by the plugin, which keeps the windows).
    static void setOpener(const std::function<void(const QString &)> &opener);
    /// The recent files of Panero Text, most recent first.
    static QStringList recentFiles();
    /// The file Panero Text edits for @p path: absolute, a link's target (an address as it is).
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
    void load(const QString &location, int line, As as, bool anySize = false);
    /// The file is on this computer (or a drive of it): what it is, then shown.
    void inspect(int line, As as, bool anySize);
    /// A large file that is not on this computer is fetched only when the user says so.
    void askToLoad(qint64 size, int line, As as);
    void loaded(int line);
    /// Not in the editor: the file's bytes, or the lines of a very large text. The
    /// editor keeps its text when it has one (@p keepText: Show as Bytes).
    void showRaw(PaneroBytesView::Mode mode, bool keepText);
    void hideRaw();
    void showAsBytes(bool on);
    void buildRawFind();
    void openRawFind();
    void save();
    /// Writes the file; @p copy is the version from before in the Trash (or invalid).
    void write(const QUrl &copy);
    /// The first save of a file in a session: its version from before into the Trash first.
    void keepBefore();
    QString placeText() const; ///< the server's name, or "the phone"
    void sendToPlace(const QUrl &copy);
    void showSaved(const QUrl &copy);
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

    QString m_location; ///< the file: a path, or an address
    QString m_path; ///< the file that is read and written: m_location, or its working copy
    PaneroTextRemote *m_remote = nullptr; ///< for an address
    bool m_raw = false; ///< m_bytes shows the file, not the editor
    bool m_inEditor = false; ///< the editor holds this file's text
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
    PaneroBytesView *m_bytes = nullptr;
    QWidget *m_rawFind = nullptr;
    QLineEdit *m_rawFindText = nullptr;
    QLabel *m_rawFindResult = nullptr;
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
    QAction *m_asBytes = nullptr;

    QTimer m_previewTimer;
    bool m_saving = false;
    bool m_closing = false;
};

#endif // PANEROTEXTDOCUMENT_H
