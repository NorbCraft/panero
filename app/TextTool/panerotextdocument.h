/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTEXTDOCUMENT_H
#define PANEROTEXTDOCUMENT_H

#include "panerobytesview.h"
#include "panerotextwriter.h"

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
class KDirWatch;
class PaneroToolHost;
class PaneroUnsaved;
class QLabel;
class QLineEdit;
class QListWidget;
class QSplitter;
class QStackedWidget;
class QToolButton;

/**
 * A Panero Text document (Phase 31, TOOLS-SPEC §8.1), a tab of a PaneroTabbedWindow:
 * the tool header, Kate's editor component (KTextEditor) with the Markdown preview
 * beside it, and Panero's status line. Panero writes the file itself (panerotextwriter.h:
 * a new file next to the old one, flushed, then renamed over it; permissions kept), as
 * KTextEditor would write into it; only "Edit as Administrator" is KTextEditor's. The
 * first save of a file in a session first puts the version from before into the Trash,
 * which Panero's Undo brings back. What another program does to the file meanwhile is
 * said, and never overwritten without asking. Kate's recovery files stay in Panero's
 * data folder. Without a file the tab shows its start page with the recent files.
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
    bool event(QEvent *event) override;

private:
    struct Probe; ///< what looking at a file found
    static Probe probe(const QString &path, qint64 whole);
    void buildHeader();
    void buildStartPage();
    void buildStatus();
    void fillRecent();
    void showRecent();
    void chooseFile();
    void showMessage(const QString &text, const QString &button = QString(), const std::function<void()> &action = {});
    /// The file is read: checks, then into the editor.
    void load(const QString &location, int line, As as, bool anySize = false);
    /// The file is on this computer (or a drive of it): what it is, then shown.
    void inspect(int line, As as, bool anySize);
    /// A large file that is not on this computer is fetched only when the user says so.
    void askToLoad(qint64 size, int line, As as);
    void loaded(int line);
    /// Whether the text can be changed here, and the bar that says why not.
    void showLimits();
    /// The file as it is on the disk now; the bar and what can be changed follow.
    void takeOver(const Probe &found);
    /// Not in the editor: the file's bytes, or the lines of a very large text. The
    /// editor keeps its text when it has one (@p keepText: Show as Bytes).
    void showRaw(PaneroBytesView::Mode mode, bool keepText);
    void hideRaw();
    void showAsBytes(bool on);
    void buildRawFind();
    void openRawFind();
    void save();
    /// The text goes into a new file of the user's choice; this one stays open as it is.
    void saveCopy();
    /// The text as the file's bytes; empty with @p ok false when the user said no (its
    /// encoding does not have every character).
    QByteArray bytesToWrite(bool *ok);
    /// Writes the file; @p copy is the version from before in the Trash (or invalid).
    void write(const QUrl &copy);
    /// What the editor does itself when it saves: the text counts as saved, and its
    /// recovery file belongs to the file as it is now.
    void markSaved(qint64 revision);
    void showNotSaved(const QString &error, bool damaged);
    /// Another program changed the file, or it is gone: looks (on a worker for a slow
    /// drive) and says so.
    void checkOutside();
    void outsideFound(const Probe &found);
    void look(const std::function<void(const Probe &)> &then);
    /// The file on the disk is the one this text came from (its content, not only its date).
    bool isAsBefore(const Probe &found) const;
    /// The user chose the text here over @p other, which Save puts into the Trash.
    void keepMine(const Probe &other);
    void readAgain(const Probe &found);
    void watchFile();
    void copySaved(const QString &path, const PaneroTextWriter::Written &written);
    int lineEnd() const; ///< of the editor: 0 LF, 1 CRLF, 2 CR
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
    PaneroUnsaved *m_unsaved = nullptr; ///< the question at the end of a session; the text itself is in KTextEditor's recovery file
    PaneroSafeWriter::Original m_onDisk; ///< the file as it was read or written last
    QByteArray m_onDiskHash; ///< of its content; empty for a large one
    PaneroTextWriter::LineEnds m_lineEnds;
    bool m_notText = false; ///< a file that is not text, in the editor all the same: to read only
    bool m_editorProtects = false; ///< the editor had to change the text to show it (very long lines)
    bool m_asAdministrator = false; ///< saving goes through the system's password prompt
    bool m_edited = false; ///< changed here since it was opened
    enum class Outside { Same, Changed, Missing } m_outside = Outside::Same;
    bool m_missing = false; ///< not in its place at the last look; the second one counts
    bool m_saidReadAgain = false;
    bool m_readingAgain = false;
    QString m_compressed; ///< the type of a compressed text file
    KDirWatch *m_watch = nullptr;
    QTimer m_outsideTimer;
    bool m_checking = false;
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
    QAction *m_saveCopy = nullptr;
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
