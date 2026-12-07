/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROQUICKVIEWWIDGETS_H
#define PANEROQUICKVIEWWIDGETS_H

#include <QAbstractScrollArea>
#include <QTextBrowser>
#include <QCache>
#include <QImage>
#include <QPlainTextEdit>
#include <QPoint>
#include <QSet>
#include <QVector>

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

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateMargins();
    QWidget *m_numbers = nullptr;
};

/// Quick View's formatted Markdown (TOOLS-SPEC §8): Qt's own Markdown support. Links
/// open only when clicked (web and mail links in their programs, #anchors in place,
/// local files with their default program); images load only from local files that
/// are not on a slow (cloud or network) path.
class QuickMarkdownView : public QTextBrowser
{
    Q_OBJECT
public:
    explicit QuickMarkdownView(QWidget *parent = nullptr);
    /// Shows @p markdown; relative links and images are resolved against @p baseDir.
    void showMarkdown(const QString &markdown, const QString &baseDir);

protected:
    QVariant loadResource(int type, const QUrl &name) override;

private:
    void openLink(const QUrl &url);
    /// a small labelled box in place of a picture that is not shown
    QImage placeholder(const QString &text) const;
    QString m_baseDir;
};

#endif // PANEROQUICKVIEWWIDGETS_H
