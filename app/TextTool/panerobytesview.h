/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROBYTESVIEW_H
#define PANEROBYTESVIEW_H

#include <QAbstractScrollArea>
#include <QFile>

#include <atomic>
#include <memory>

/**
 * Any file to look at, in Panero Text (D-069; in place of Krusader's hex viewer and
 * Lister): its bytes (offset, 16 bytes, the characters they stand for), or, for a text
 * too large for the editor, its lines. Only the part on screen is read, so a file of
 * many gigabytes opens at once and takes no memory. Read only.
 */
class PaneroBytesView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    enum class Mode { Bytes, Lines };

    explicit PaneroBytesView(QWidget *parent = nullptr);
    ~PaneroBytesView() override;

    /// Shows @p path; false when it cannot be read.
    bool openFile(const QString &path, Mode mode);
    void closeFile();
    void setMode(Mode mode);
    Mode mode() const
    {
        return m_mode;
    }
    qint64 size() const
    {
        return m_size;
    }
    /// The first byte on screen.
    qint64 position() const
    {
        return m_top;
    }
    void goTo(qint64 offset);

    /// What to search for in @p typed: bytes ("0x4D 5A"), or text (capital and small
    /// letters alike). Empty: nothing to search for.
    static QByteArray pattern(const QString &typed, bool *caseMatters = nullptr);
    /// Searches from the marked place on (@p forward) or before it, on a worker;
    /// found() or notFound() follows. A new search ends the one that runs.
    void find(const QString &typed, bool forward);

    bool hasSelection() const
    {
        return m_selectionEnd > m_selectionStart;
    }
    /// The marked part as text, or as bytes ("4D 5A").
    void copy(bool asBytes);

Q_SIGNALS:
    void positionChanged();
    void found(qint64 offset);
    void notFound();
    /// Only the first @p bytes of the marked part were copied.
    void copyCut(qint64 bytes);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void changeEvent(QEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void updateMetrics();
    void updateScrollBars();
    void setTop(qint64 offset);
    void scrollLines(int lines);
    int visibleRows() const;
    QByteArray read(qint64 from, qint64 count) const;
    /// The start of the line @p offset is in (at most a screen's worth of text back).
    qint64 lineStart(qint64 offset) const;
    QString decoded(const QByteArray &line) const;
    void paintBytes(QPainter &painter);
    void paintLines(QPainter &painter);
    qint64 offsetAt(const QPoint &pos) const;
    void select(qint64 from, qint64 to);
    void stopSearch();

    mutable QFile m_file;
    qint64 m_size = 0;
    qint64 m_top = 0;
    Mode m_mode = Mode::Bytes;
    bool m_utf8 = true;
    qreal m_char = 8;
    int m_row = 16;
    int m_offsetDigits = 8;
    int m_columns = 0; ///< the widest line drawn so far (lines mode)
    qint64 m_anchor = -1;
    qint64 m_selectionStart = 0;
    qint64 m_selectionEnd = 0;
    bool m_settingBar = false;
    std::shared_ptr<std::atomic_bool> m_searching; ///< true: the running search ends
};

#endif // PANEROBYTESVIEW_H
