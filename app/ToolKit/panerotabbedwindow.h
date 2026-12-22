/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTABBEDWINDOW_H
#define PANEROTABBEDWINDOW_H

#include <QList>
#include <QTimer>
#include <QWidget>

#include <functional>

class PaneroDocumentTabBar;
class QStackedWidget;

/**
 * A tool window with its documents as tabs (the owner's wish on 0.10.0~dev.1,
 * D-066): Panero PDF, and Panero Text later. A document is the tool's own widget
 * for one file, with its header, modes and status line; its windowTitle() is the
 * tab's text, its windowFilePath() the tab's tooltip. The tabs are above the
 * documents' headers, as in a browser, since each header belongs to its document.
 *
 * - The tab bar shows when the tool has two documents or more, in this window or
 *   another, so that a window of one tab can still be dragged onto another.
 * - A tab dragged off the bar becomes a window of its own; dropped on another
 *   window of the same tool, it becomes a tab there, where it is let go. The tab's
 *   menu has Move to New Window, Close Tab and Close Other Tabs.
 * - Closing a window with several tabs asks first; each document then closes in
 *   turn, and one that refuses (unsaved changes in a mode) keeps the window open.
 * - Ctrl+Tab and Ctrl+Shift+Tab move between the tabs; Ctrl+W, Ctrl+F4, the tab's
 *   × and a middle click close one. The window closes with its last tab.
 */
class PaneroTabbedWindow : public QWidget
{
    Q_OBJECT
public:
    /// What a tool tells about its windows, before its first window.
    struct Kind {
        QString id; ///< "pdf"
        std::function<QString(int)> closeHeading; ///< "Close 3 PDFs?"
        std::function<QString(int)> closeText; ///< what closing them means
        std::function<PaneroTabbedWindow *()> make; ///< a new window, kept by the tool, not shown yet
        std::function<void(PaneroTabbedWindow *)> show; ///< shows it as the tool's window (its taskbar icon)
    };
    static void registerKind(const Kind &kind);

    explicit PaneroTabbedWindow(const QString &kind, QWidget *parent = nullptr);
    ~PaneroTabbedWindow() override;

    QString kind() const
    {
        return m_kind;
    }
    /// Adds @p document as a tab at @p index (-1: after the others).
    void addDocument(QWidget *document, int index = -1, bool makeCurrent = true);
    QList<QWidget *> documents() const
    {
        return m_documents;
    }
    int count() const
    {
        return m_documents.size();
    }
    QWidget *currentDocument() const;
    void setCurrentDocument(QWidget *document);
    /// Closes one document (it may refuse); the window closes with its last one.
    bool closeDocument(QWidget *document);
    /// Moves @p document into a new window of its own (a tab dragged off the bar, or
    /// the tab's menu). Nothing when it is this window's only tab.
    PaneroTabbedWindow *moveToNewWindow(QWidget *document, bool atPointer);

    /// The windows of @p kind, the one active last first.
    static QList<PaneroTabbedWindow *> windows(const QString &kind);
    /// The window that holds @p document, if any.
    static PaneroTabbedWindow *windowOf(const QWidget *document);
    /// "The file is back" from Panero's Undo, passed on to the documents that have it.
    Q_INVOKABLE void reloadIfShowing(const QString &path);

protected:
    bool event(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    friend class PaneroDocumentTabBar;

    void dragTab(int index);
    void takeDocument(QWidget *document);
    void documentGone(QObject *document);
    void updateTab(QWidget *document);
    void showCurrent(int index);
    void moved(int from, int to);
    void showTabMenu(int index, const QPoint &globalPos);
    bool acceptsDrag(const QDropEvent *event) const;
    int dropIndex(const QPoint &pos) const;
    static void updateBars(const QString &kind);
    void traceLater();
    void trace() const;

    QString m_kind;
    int m_serial = 0; ///< tells the windows apart in the trace
    PaneroDocumentTabBar *m_bar = nullptr;
    QStackedWidget *m_stack = nullptr;
    QList<QWidget *> m_documents; ///< in the tabs' order
    QTimer m_traceTimer;
};

#endif // PANEROTABBEDWINDOW_H
