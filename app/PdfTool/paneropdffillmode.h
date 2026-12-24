/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFFILLMODE_H
#define PANEROPDFFILLMODE_H

#include "paneropdfdocument.h"
#include "paneropdffill.h"
#include "paneropdfsigned.h"
#include "paneropdfview.h"
#include "../ToolKit/panerosafewriter.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSharedPointer>
#include <QUrl>

#include <memory>

class PaneroModeBar;
class PaneroSegmented;
class PaneroSwatch;
class PaneroToolHost;
class PaneroToolTile;
class PaneroUnsaved;
class QAction;
class QButtonGroup;
class QLabel;
class QLineEdit;
class QListWidget;
class QMainWindow;
class QPushButton;
class QStackedWidget;
class QTemporaryFile;

/**
 * Fill & Sign (TOOLS-SPEC §2.2, DOC-5/6/7): a mode of the reader. The pages
 * stay in view; the mode bar has Cancel, Undo and Redo, the tools as a
 * segmented control (Fill, Sign, Notes) and Save; a panel on the right
 * holds what the tool needs.
 *
 * - Fill: the form's fields get editors over the page (line, text box,
 *   check box, radio button, list), in the page's order for Tab.
 * - Sign: the saved signatures (drawn, or from a photo of one on paper);
 *   a click puts one on the page, it is dragged into place and resized by
 *   its corner with its proportions kept. The panel says that it is a
 *   picture, not a digital signature.
 * - Notes: Markup's tools on the page (highlight text, a note, arrow,
 *   rectangle, ellipse, text) with its colours and sizes.
 *
 * Nothing is written before Save. Save writes a copy (PaneroPdfFill::write,
 * on a worker), checks it, keeps the original in the Trash and puts the
 * copy in its place (PaneroSafeWriter); Panero's Undo brings the original
 * back. Signatures, notes and shapes have the mode's own Undo and Redo;
 * typing has the editors' own.
 */
class PaneroPdfFillMode : public QObject, public PaneroPdfViewLayer
{
    Q_OBJECT
public:
    PaneroPdfFillMode(QMainWindow *window, PaneroPdfView *view, PaneroToolHost *host);
    ~PaneroPdfFillMode() override;

    /// The panel for the right side of the reader.
    QWidget *panel() const { return m_panel; }
    void begin(const QString &path, const PaneroSafeWriter::Original &original, const std::shared_ptr<PaneroPdfDocument> &document);
    void end();
    bool isActive() const { return m_active; }
    bool isBusy() const { return m_busy; }
    /// Something was typed, chosen, signed or drawn.
    bool isChanged() const;
    /// Esc: closes the text being typed, then the selection; then asks to
    /// leave. True: the mode may be left.
    bool escape();
    /// Asks first when something is not saved; true when the mode may be left.
    bool confirmLeave();
    void save();

    // the layer over the pages
    void paintPage(QPainter &painter, int page, const QRect &pageRect) override;
    bool mousePress(QMouseEvent *event) override;
    bool mouseMove(QMouseEvent *event) override;
    bool mouseRelease(QMouseEvent *event) override;
    bool keyPress(QKeyEvent *event) override;

Q_SIGNALS:
    void leaveRequested();
    /// The new file is in place: the window opens it again at @p page.
    void saved(const QString &path, int page, const QString &message);
    /// The changes are in a new file, @p path; the PDF itself stayed as it is.
    void savedCopy(const QString &path, int page, const QString &message);
    /// Something to tell the user in passing.
    void message(const QString &text);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Tool { Fill, Sign, Notes };
    /// Notes' tools: Select, then a kind of note.
    enum NoteTool { Select = -1 };
    struct Item {
        bool isSignature = false;
        PaneroPdfDocument::Note note;
        PaneroPdfFill::Signature signature;
        int page() const { return isSignature ? signature.page : note.page; }
    };
    struct Field {
        PaneroPdfDocument::FormField field;
        QWidget *editor = nullptr;
    };
    enum class Drag { None, Move, Resize, Draw };

    void buildBar(QMainWindow *window);
    void buildPanel();
    QWidget *buildFillPage();
    QWidget *buildSignPage();
    QWidget *buildNotesPage();
    void setTool(Tool tool);
    void setNoteTool(int tool);
    void trace(const QString &text) const;
    void traceGeometry();
    /// What is kept while it is not saved, and the way back from it (review 3-8).
    QJsonObject state() const;
    void restore(const QJsonObject &state);

    // fields
    void loadFields();
    void createEditors(const QList<PaneroPdfDocument::FormField> &fields);
    QWidget *createEditor(const PaneroPdfDocument::FormField &field, int index);
    void placeEditors();
    /// The user changed the field at @p index: the other places of the same field follow.
    void fieldEdited(int index);
    void remember(const Field &field, const PaneroPdfDocument::FieldValue &value);
    void setEditor(const Field &field, const PaneroPdfDocument::FieldValue &value);
    PaneroPdfDocument::FieldValue valueOf(const Field &field) const;
    bool isOriginal(const Field &field, const PaneroPdfDocument::FieldValue &value) const;
    void ensureVisible(const Field &field);

    // signatures
    void fillSignatures();
    void drawSignature();
    void signatureFromPhoto();
    void askPhotoThreshold(const QImage &photo, const QString &name);
    void keepSignature(const QImage &image);
    void placeSignature(const QString &file);
    void removeSignature();

    // items: signatures and notes on the pages
    QSizeF pageSize(int page) const;
    QRectF itemBounds(const Item &item) const; ///< normalized
    int itemAt(int page, const QPointF &point) const;
    QRect handleRect(const Item &item) const; ///< a signature's corner, viewport
    QPointF pointOn(int page, const QPoint &position) const; ///< normalized, also beside the page
    void paintItem(QPainter &painter, const Item &item, bool selected) const;
    void select(int index);
    void changeItems(const QList<Item> &items, const QList<Item> &before);
    void undo();
    void redo();
    void updateActions();
    void removeSelected();
    void highlightSelection();
    void addNote(int page, const QPointF &at);
    bool editNoteText(Item *item, bool adding);
    void openTextEditor(int page, const QPointF &at, const QPoint &position);
    void commitText();
    void cancelText();
    void applyStyle();
    QColor currentColour() const;

    // saving
    void fail(const QString &text, const QString &detail = QString());
    void setBusy(bool busy);
    /// Into the PDF itself, or into @p to's copy.
    void write(const PaneroPdfSigned::Answer &to, const PaneroSafeWriter::State &state);
    void written(const QString &problem);
    void placeCopy();
    void trashed(const QUrl &copy);
    void committed(const PaneroSafeWriter::Commit &commit);

    QPointer<QMainWindow> m_window;
    PaneroPdfView *m_view;
    PaneroToolHost *m_host;
    PaneroModeBar *m_bar = nullptr;
    PaneroSegmented *m_tools = nullptr;
    QAction *m_undo = nullptr;
    QAction *m_redo = nullptr;
    QAction *m_save = nullptr;
    QAction *m_cancel = nullptr;
    QList<QAction *> m_keys; ///< the mode's shortcuts, on only while it is open

    QWidget *m_panel = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_fieldCount = nullptr;
    QListWidget *m_signatures = nullptr;
    QLabel *m_noSignatures = nullptr;
    QPushButton *m_removeSignature = nullptr;
    QButtonGroup *m_noteTools = nullptr;
    QList<PaneroSwatch *> m_swatches;
    PaneroSegmented *m_size = nullptr;

    QString m_path;
    std::shared_ptr<PaneroPdfDocument> m_document;
    quint64 m_generation = 0;
    bool m_active = false;
    bool m_busy = false;
    bool m_updating = false;
    Tool m_tool = Tool::Fill;
    int m_noteTool = Select;
    QColor m_colour = QColor(230, 40, 40);
    QColor m_highlightColour = QColor(255, 204, 0);
    int m_width = 2;

    QList<Field> m_fields;
    QHash<int, PaneroPdfDocument::FieldValue> m_changedFields; ///< by FormField::id

    QList<Item> m_items;
    QList<QList<Item>> m_undoStack;
    QList<QList<Item>> m_redoStack;
    int m_selected = -1;
    Drag m_drag = Drag::None;
    int m_dragPage = -1;
    QPointF m_dragFrom; ///< normalized
    QList<Item> m_dragBefore;
    Item m_draft; ///< the shape being drawn
    QLineEdit *m_textEditor = nullptr;
    int m_textPage = -1;
    QPointF m_textAt;

    PaneroSafeWriter::Original m_original;
    PaneroUnsaved *m_unsaved;
    QJsonObject m_kept; ///< from last time, until the fields are there
    QSharedPointer<QTemporaryFile> m_staged;
    PaneroPdfSigned::Answer m_to; ///< where the changes go, while they are written
    QString m_stagedCopy;
    QString m_activityKey;
    bool m_savingSignatures = false;
};

#endif // PANEROPDFFILLMODE_H
