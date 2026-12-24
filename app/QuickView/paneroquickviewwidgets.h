/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROQUICKVIEWWIDGETS_H
#define PANEROQUICKVIEWWIDGETS_H

#include <QAbstractScrollArea>
#include <QLabel>
#include <QTextBrowser>
#include <QCache>
#include <QImage>
#include <QPlainTextEdit>
#include <QPoint>
#include <QSet>
#include <QVector>

/// The name and the details in Quick View's header. The name comes first: the details take
/// what it leaves, but some of the room also beside a very long name. Both are shortened
/// with "…", and they never make the panel wider.
class QuickHeaderText : public QWidget
{
    Q_OBJECT
public:
    explicit QuickHeaderText(QWidget *parent = nullptr);
    void setName(const QString &name, const QString &tip);
    void setDetails(const QString &details);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void arrange();
    QLabel *m_name;
    QLabel *m_details;
};

/// A continuous PDF viewport. Only visible pages are requested and painted.
class QuickPdfView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit QuickPdfView(QWidget *parent = nullptr);
    void setDocument(const QVector<QSizeF> &sizes, const QImage &firstPage);
    void setPageImage(int index, const QImage &image);
    void goToPage(int index);
    int currentPage() const;

signals:
    void pageChanged(int index);
    void pageNeeded(int index, int width);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    int pageAt(qint64 offset) const;
    qint64 scrollOffset() const;
    void updateLayout();

    QVector<QSizeF> m_sizes;
    QVector<qint64> m_offsets;
    QCache<int, QImage> m_images{64 * 1024}; // KiB
    QSet<int> m_failedPages;
    int m_loading = -1;
    qint64 m_scrollUnit = 1;
};

/// Quick View text page: read-only, line numbers, optional theme colours.
class QuickTextView : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit QuickTextView(QWidget *parent = nullptr);
    int lineNumberWidth() const;
    void paintLineNumbers(QPaintEvent *event);
    /// colours of the syntax theme; invalid colours = the normal palette
    void setThemeColors(const QColor &background, const QColor &text);
    /// The text with very long lines in pieces; @p breaks are the lines that go on the one
    /// before: they have no number, and copying puts them together again.
    void setText(const QString &text, const QVector<int> &breaks);
    /// The file's line (from 1) that line @p block of the view belongs to.
    int fileLine(int block) const;

protected:
    void resizeEvent(QResizeEvent *event) override;
    QMimeData *createMimeDataFromSelection() const override;

private:
    void updateMargins();
    QWidget *m_numbers = nullptr;
    QVector<int> m_breaks;
};

#endif // PANEROQUICKVIEWWIDGETS_H
