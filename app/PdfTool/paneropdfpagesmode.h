/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPAGESMODE_H
#define PANEROPDFPAGESMODE_H

#include "paneropdfdocument.h"
#include "paneropdfpageedit.h"
#include "paneropdfsigned.h"

#include "../ToolKit/panerosafewriter.h"
#include "../ToolKit/panerounsaved.h"

#include <QAbstractListModel>
#include <QHash>
#include <QJsonObject>
#include <QListView>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QUrl>

#include <memory>

class PaneroModeBar;
class PaneroToolHost;
class QAction;
class QMainWindow;
class QProcess;
class QTemporaryDir;
class QTemporaryFile;

/// The pages being changed as pictures (rotated as they will be), for the grid.
class PaneroPdfPagesModel : public QAbstractListModel
{
    Q_OBJECT
public:
    PaneroPdfPagesModel(const PaneroPdfPageEdit *edit, int side, QObject *parent);
    /// The document of the edit's source @p source (0: the open file).
    void setDocument(int source, const std::shared_ptr<PaneroPdfDocument> &document);
    std::shared_ptr<PaneroPdfDocument> document(int source) const { return m_documents.value(source); }
    void clear();
    /// The edit changed: the grid is laid out again.
    void reload();
    int side() const { return m_side; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    Qt::DropActions supportedDropActions() const override;
    Qt::DropActions supportedDragActions() const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    bool canDropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent) const override;
    bool dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent) override;

Q_SIGNALS:
    /// Pages dragged within the grid, to stand before the page at @p before.
    void moveRequested(const QList<int> &rows, int before);
    /// PDF files and photos dropped from the file manager.
    void filesDropped(const QStringList &paths, int before);

private:
    static quint64 key(int source, int page) { return (quint64(source) << 32) | quint32(page); }
    void request(quint64 key) const;
    void startNext() const;

    const PaneroPdfPageEdit *m_edit;
    QVector<std::shared_ptr<PaneroPdfDocument>> m_documents;
    int m_side;
    quint64 m_generation = 0;
    mutable QHash<quint64, QImage> m_pictures; ///< not turned
    mutable QList<quint64> m_queue;
    mutable QSet<quint64> m_running;
};

/**
 * The Pages mode of Panero PDF (Phase 26, TOOLS-SPEC §2.1 DOC-3, mockup
 * "pages" of round 2): the mode bar (Undo, Redo · Rotate Left, Rotate
 * Right, Delete · Cancel, Save) replaces the header and the pages are a
 * grid. Pages are moved by dragging (or Alt+arrows), PDF files dropped on
 * the grid are inserted. Nothing is written until Save: qpdf writes the new
 * file next to the original in a separate process (the Activity list shows
 * it and can stop it), Panero checks it, copies the original to the Trash
 * and puts the new file in its place in one step (PaneroSafeWriter). One
 * Undo of Panero (Ctrl+Z) puts the original back.
 */
class PaneroPdfPagesMode : public QObject
{
    Q_OBJECT
public:
    PaneroPdfPagesMode(QMainWindow *window, PaneroToolHost *host);
    ~PaneroPdfPagesMode() override;

    QWidget *page() const { return m_grid; }
    PaneroModeBar *bar() const { return m_bar; }

    void begin(const QString &path, const PaneroSafeWriter::Original &original, const std::shared_ptr<PaneroPdfDocument> &document, int currentPage);
    void end();
    bool isActive() const { return m_active; }
    bool isBusy() const { return m_busy; }
    /// Cancel or Esc: asks first when pages were changed; true when the mode may be left.
    bool confirmLeave();
    void save();

    /// Puts @p trashed (the original in the Trash) back in place of @p path (Panero's Undo).
    static void restore(const QUrl &trashed, const QString &path, QWidget *parent);

Q_SIGNALS:
    void leaveRequested();
    /// Something to tell the user in passing.
    void message(const QString &text);
    /// The new file is in place: the window opens it again at @p page.
    void saved(const QString &path, int page, const QString &message);
    /// The pages are in a new file, @p path; the PDF itself stayed as it is.
    void savedCopy(const QString &path, int page, const QString &message);
    void factsChanged(const QString &facts);
    /// New PDFs were written (Extract, Split); @p message says so.
    void created(const QStringList &files, const QString &message);

private:
    void buildBar(QMainWindow *window);
    void refresh(const QList<int> &select = QList<int>());
    QList<int> selectedRows() const;
    void rotate(int quarterTurns);
    void removeSelected();
    void moveSelected(int step);
    void moveTo(const QList<int> &rows, int before);
    /// The folder for photos written as pages; empty when there is none.
    QString photoFolder();
    /// What is kept while the pages are not saved, and the way back from it (review 3-8).
    QJsonObject state() const;
    void restore(const QJsonObject &state);
    void insertFiles(const QStringList &paths, int before);
    /// Insert…: PDFs chosen in Panero's file chooser go after the selected pages.
    void chooseInsert();
    /// Extract…: the selected pages, as they are shown, into a new PDF (Save popup).
    void extractSelected();
    /// Split…: parts before each selected page, or every N pages, as new PDFs.
    void splitPages();
    /// Writes new PDFs from the pages as they are shown (Extract, Split).
    void writeNew(const QList<QList<int>> &parts, const QString &title, const QString &action, const QString &name, const QString &what);
    void askAndWriteNew(const QList<QList<int>> &parts, const QString &title, const QString &action, const QString &name, const QString &what);
    void written(int exitCode, const QString &errors);
    void verified(bool ok, const QString &detail);
    void trashed(const QUrl &copy);
    void committed(const PaneroSafeWriter::Commit &commit);
    void notSaved(const QString &text, const QString &detail); ///< ends a save; the Activity names the reason
    void fail(const QString &text, const QString &detail = QString());
    void setBusy(bool busy);
    /// Into the PDF itself, or into @p to's copy.
    void write(const PaneroSafeWriter::State &state);
    void writeCopy(const PaneroPdfSigned::Answer &to, const PaneroSafeWriter::State &state);
    void trace(const QString &text) const;

    QPointer<QMainWindow> m_window;
    PaneroToolHost *m_host;
    PaneroModeBar *m_bar = nullptr;
    QListView *m_grid = nullptr;
    PaneroPdfPagesModel *m_model = nullptr;
    PaneroPdfPageEdit m_edit;

    QAction *m_undo = nullptr;
    QAction *m_redo = nullptr;
    QAction *m_rotateLeft = nullptr;
    QAction *m_rotateRight = nullptr;
    QAction *m_delete = nullptr;
    QAction *m_insert = nullptr;
    QAction *m_extract = nullptr;
    QAction *m_split = nullptr;
    QAction *m_cancel = nullptr;
    QAction *m_save = nullptr;
    QList<QAction *> m_keys; ///< the mode's own keys, on only while it is open
    QList<int> m_tracedSelection; ///< the window tests' last "selected" line
    /// Photos inserted as pages, each written as a one-page PDF here (private,
    /// removed when Pages starts again or the window closes).
    std::unique_ptr<QTemporaryDir> m_photoPages;

    QString m_path;
    int m_currentPage = 0;
    bool m_active = false;
    bool m_busy = false;
    quint64 m_session = 0; ///< begin() and end(): a late answer of a worker is for another one
    int m_inserting = 0; ///< files whose pages are still being read
    bool m_saveWhenInserted = false; ///< Save was pressed meanwhile
    PaneroSafeWriter::Original m_original;
    PaneroUnsaved *m_unsaved;
    struct PhotoPage {
        QString photo;
        QSizeF size;
    };
    QHash<QString, PhotoPage> m_photoOf; ///< a photo's page (a PDF in m_photoPages) → the photo and the page's size
    QSharedPointer<QTemporaryFile> m_staged;
    QProcess *m_process = nullptr;
    bool m_stopped = false;
    QString m_activityKey;
};

#endif // PANEROPDFPAGESMODE_H
