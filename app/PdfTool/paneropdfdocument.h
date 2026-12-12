/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFDOCUMENT_H
#define PANEROPDFDOCUMENT_H

#include <QImage>
#include <QList>
#include <QMutex>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVector>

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
 * threads one after another, and the GUI thread only asks for what open()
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
        Damaged, ///< not a PDF Poppler can read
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

    /// Opens @p path; with @p password for an encrypted file. Reads the page
    /// sizes and the outline. Run on a worker.
    static std::shared_ptr<PaneroPdfDocument> open(const QString &path, const QByteArray &password, Status *status);
    ~PaneroPdfDocument();

    QString path() const { return m_path; }
    QString title() const { return m_title; }
    int pageCount() const { return m_sizes.size(); }
    /// In points, as displayed (the page's own rotation applied).
    QSizeF pageSize(int page) const;
    QList<OutlineItem> outline() const { return m_outline; }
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

private:
    PaneroPdfDocument() = default;
    QString m_path;
    QString m_title;
    bool m_encrypted = false;
    QVector<QSizeF> m_sizes;
    QList<OutlineItem> m_outline;
    std::unique_ptr<Poppler::Document> m_document;
    mutable QMutex m_lock;
};

#endif // PANEROPDFDOCUMENT_H
