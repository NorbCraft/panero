/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFDOCUMENT_H
#define PANEROPDFDOCUMENT_H

#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QMutex>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWaitCondition>

#include <atomic>
#include <memory>

namespace Poppler
{
class Document;
}

/**
 * One open PDF for Panero PDF (Phase 26, TOOLS-SPEC §2.1), on Poppler-Qt5.
 *
 * Poppler's document is not safe to use from two threads at once, so every
 * call takes the document's lock: rendering, text and search run on worker
 * threads one after another (a search lets everything else go first, so pages
 * are drawn at once while it runs), and the GUI thread only asks for what open()
 * read in advance (page sizes, the outline). Rectangles are normalized to
 * the page as displayed (0..1, the page's own rotation applied), so the view
 * can place them at any zoom and view rotation.
 *
 * This is the only file of the tool that includes Poppler (its Qt 5 headers
 * use API the port-ready check removes; the Qt 6 phase moves it to
 * Poppler-Qt6).
 */
class PaneroPdfDocument
{
public:
    enum class Status {
        Ok,
        NeedsPassword, ///< encrypted: ask for the password, then open again
        WrongPassword,
        Damaged, ///< not a PDF Poppler can read (problem() says why)
    };

    struct OutlineItem {
        QString title;
        int page = -1; ///< 0-based; -1 when the entry goes nowhere in this file
        qreal top = 0; ///< 0..1 on the page
        QList<OutlineItem> children;
    };

    struct Link {
        QRectF area; ///< normalized
        int page = -1; ///< an internal link: 0-based page
        qreal top = 0;
        QString url; ///< an external link
    };

    struct Word {
        QString text;
        QRectF box; ///< normalized
        bool spaceAfter = false;
        bool lineEnd = false; ///< the next word starts a new line
    };

    /// A form field's widget on a page (Fill & Sign, DOC-5). A field with
    /// several widgets (radio buttons) has one entry per widget.
    struct FormField {
        enum class Kind { Text, CheckBox, Radio, ComboBox, ListBox };
        int id = -1; ///< Poppler's id, unique in the document
        int page = -1;
        Kind kind = Kind::Text;
        QRectF area; ///< normalized
        QString name; ///< the field's full name
        QString label; ///< what the field asks for (its tooltip), may be empty
        QString text; ///< Text: the value; ComboBox: the text typed when editable
        bool checked = false; ///< CheckBox, Radio
        QString value; ///< CheckBox: what it stands for when ticked ("Yes")
        QStringList choices; ///< ComboBox, ListBox
        QList<int> chosen; ///< ComboBox, ListBox: the chosen choices
        QList<int> group; ///< Radio: the ids of the other buttons of the group
        bool editable = false; ///< ComboBox: any text may be typed
        bool multiSelect = false; ///< ListBox
        bool multiline = false; ///< Text
        bool password = false; ///< Text
        bool readOnly = false;
        int maxLength = -1; ///< Text; -1: any length
        qreal fontSize = 0; ///< points; 0: fitted to the field

        /// Fields of one full name hold one value, wherever they stand: typing in one
        /// fills the others. Of check boxes, those with the same value are ticked together
        /// and the others go off ("married": Yes, No).
        bool belongsTo(const FormField &other) const
        {
            return id != other.id && kind == other.kind && !name.isEmpty() && name == other.name;
        }
        /// Choosing this button turns the other one off.
        bool excludes(const FormField &other) const
        {
            return kind == Kind::Radio && (group.contains(other.id) || belongsTo(other));
        }
    };
    /// A value typed or chosen in Fill & Sign.
    struct FieldValue {
        QString text;
        bool checked = false;
        QList<int> chosen;
    };
    /// A note Panero adds to a page (DOC-7), saved as a standard annotation.
    /// Points and boxes are normalized to the page as displayed.
    struct Note {
        enum class Kind { Highlight, Note, Arrow, Rectangle, Ellipse, Text };
        int page = -1;
        Kind kind = Kind::Highlight;
        QList<QRectF> boxes; ///< Highlight: the words' boxes
        QVector<QPointF> points; ///< Arrow: tail, head; Rectangle, Ellipse: two corners; Note, Text: the top left
        QColor colour = QColor(255, 214, 0);
        int width = 2; ///< 1 thin, 2 medium, 3 thick
        QString text; ///< Note, Text

        /// The line width in points for @p width (Arrow, Rectangle, Ellipse).
        static double lineWidthOf(int width)
        {
            return width <= 1 ? 1.5 : (width == 2 ? 3.0 : 5.0);
        }
        /// A Text note's letter size in points for @p width.
        static double textSizeOf(int width)
        {
            return width <= 1 ? 10.0 : (width == 2 ? 14.0 : 20.0);
        }
        /// The side of a Note's icon in points.
        static double iconSide()
        {
            return 20.0;
        }
        /// The room around a Text note's letters, in points.
        static constexpr int TextPadding = 3;
        /// The box a Text note's @p text needs at @p width, in points (Helvetica).
        static QSizeF textBox(const QString &text, int width);
    };
    /// What Fill & Sign writes into the file (signatures are added afterwards,
    /// paneropdffillsave.h).
    struct Changes {
        QHash<int, FieldValue> fields; ///< by FormField::id
        QList<Note> notes;
        bool isEmpty() const
        {
            return fields.isEmpty() && notes.isEmpty();
        }
    };

    /// Opens @p path; with @p password (UTF-8) for an encrypted file. Reads the page
    /// sizes and the outline. Run on a worker. The older kinds of protection take 8-bit
    /// passwords: @p used gets the bytes that opened the file ("Schlüssel").
    static std::shared_ptr<PaneroPdfDocument> open(const QString &path, const QByteArray &password, Status *status, QByteArray *used = nullptr);
    /// Why @p path did not open (Status::Damaged): it is gone, a folder, empty, not readable
    /// for the user, or not a PDF. Asks the drive: run on a worker.
    static QString problem(const QString &path);
    ~PaneroPdfDocument();

    QString path() const { return m_path; }
    QString title() const { return m_title; }
    int pageCount() const { return m_sizes.size(); }
    /// In points, as displayed (the page's own rotation applied).
    QSizeF pageSize(int page) const;
    QList<OutlineItem> outline() const { return m_outline; }
    /// Files are attached to it.
    bool hasAttachments() const { return m_attachments; }
    bool isEncrypted() const { return m_encrypted; }

    /// The page at @p dpi, turned by @p quarterTurns × 90° clockwise; may run on any thread.
    QImage render(int page, qreal dpi, int quarterTurns = 0) const;
    /// A small picture of the page whose longer side is @p side pixels.
    QImage thumbnail(int page, int side) const;
    QList<Link> links(int page) const;
    /// The words of the page in reading order.
    QList<Word> words(int page) const;
    /// Where @p text appears on the page (case-insensitive unless @p matchCase).
    QList<QRectF> search(int page, const QString &text, bool matchCase) const;
    /// The page's form fields that can be filled (no push buttons or signature fields).
    QList<FormField> formFields(int page) const;
    /// Somebody has signed it digitally: a change makes that signature invalid. Run on a worker.
    bool isDigitallySigned() const;
    /// Writes @p source with @p changes as a new file @p target (Poppler, a
    /// fresh copy of the document; run on a worker). Empty when done, else why not.
    static QString writeChanges(const QString &source, const Changes &changes, const QString &target);

private:
    PaneroPdfDocument() = default;
    QString m_path;
    QString m_title;
    bool m_encrypted = false;
    QVector<QSizeF> m_sizes;
    QList<OutlineItem> m_outline;
    bool m_attachments = false;
    std::unique_ptr<Poppler::Document> m_document;
    class Turn;
    mutable QMutex m_lock;
    mutable std::atomic<int> m_waiting{0}; ///< calls that want the document now, or have it
    mutable QWaitCondition m_free; ///< none of them is left: a search goes on
};

#endif // PANEROPDFDOCUMENT_H
