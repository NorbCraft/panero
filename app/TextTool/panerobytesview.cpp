/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerobytesview.h"

#include <KLocalizedString>

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextCodec>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <cmath>
#include <limits>

namespace
{
constexpr int PerRow = 16;
constexpr qint64 LineLimit = 16 * 1024; ///< a longer line goes on in the next row
constexpr qint64 CopyLimit = 4 * 1024 * 1024;
constexpr int ScrollSteps = 1000000;

QChar shown(uchar byte)
{
    return byte >= 0x20 && byte < 0x7f ? QChar(byte) : QChar(0x00b7);
}

uchar lower(uchar c)
{
    return c >= 'A' && c <= 'Z' ? uchar(c + 32) : c;
}

/// Looks for @p wanted in @p path; -1: not there (or stopped).
qint64 search(const QString &path, const QByteArray &wanted, bool caseMatters, qint64 from, bool forward, const std::shared_ptr<std::atomic_bool> &stop)
{
    QFile file(path);
    if (wanted.isEmpty() || !file.open(QIODevice::ReadOnly))
        return -1;
    const qint64 size = file.size();
    constexpr qint64 Block = 1024 * 1024;
    const qint64 overlap = wanted.size() - 1;
    QByteArray needle = wanted;
    if (!caseMatters) {
        for (char &c : needle)
            c = char(lower(uchar(c)));
    }
    const auto readBlock = [&](qint64 start, qint64 count) {
        file.seek(start);
        QByteArray block = file.read(count);
        if (!caseMatters) {
            for (char &c : block)
                c = char(lower(uchar(c)));
        }
        return block;
    };
    if (forward) {
        for (qint64 at = qMax<qint64>(0, from); at < size && !*stop; at += Block) {
            const int hit = readBlock(at, Block + overlap).indexOf(needle);
            if (hit >= 0)
                return at + hit;
        }
        return -1;
    }
    for (qint64 end = qMin(from, size); end > 0 && !*stop; end -= Block) {
        const qint64 start = qMax<qint64>(0, end - Block);
        // the hit starts before `end`; it may reach over it
        const int hit = readBlock(start, end - start + overlap).lastIndexOf(needle);
        if (hit >= 0 && start + hit < end)
            return start + hit;
    }
    return -1;
}
}

PaneroBytesView::PaneroBytesView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setObjectName(QStringLiteral("textBytes"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setCursor(Qt::IBeamCursor);
    viewport()->setBackgroundRole(QPalette::Base);
    viewport()->setAutoFillBackground(true);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    updateMetrics();
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (m_settingBar)
            return;
        // the bar's steps stand for parts of the file, however large it is
        const int maximum = verticalScrollBar()->maximum();
        const qint64 target = maximum > 0 ? qint64(std::llround(double(m_size) * value / maximum)) : 0;
        setTop(m_mode == Mode::Bytes ? target / PerRow * PerRow : lineStart(target));
    });
}

PaneroBytesView::~PaneroBytesView()
{
    stopSearch();
}

bool PaneroBytesView::openFile(const QString &path, Mode mode)
{
    closeFile();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly))
        return false;
    m_size = m_file.size();
    m_columns = 0;
    m_offsetDigits = m_size > 0xffffffffLL ? 12 : 8;
    // UTF-8, or one character per byte (a cut character at the end of the part read is fine)
    QTextCodec::ConverterState state;
    const QByteArray head = read(0, 64 * 1024);
    QTextCodec::codecForName("UTF-8")->toUnicode(head.constData(), head.size(), &state);
    m_utf8 = state.invalidChars == 0;
    setMode(mode);
    return true;
}

void PaneroBytesView::closeFile()
{
    stopSearch();
    m_file.close();
    m_size = 0;
    m_top = 0;
    m_anchor = -1;
    m_selectionStart = m_selectionEnd = 0;
    viewport()->update();
}

void PaneroBytesView::setMode(Mode mode)
{
    m_mode = mode;
    m_top = mode == Mode::Bytes ? m_top / PerRow * PerRow : lineStart(m_top);
    horizontalScrollBar()->setValue(0);
    updateScrollBars();
    viewport()->update();
    Q_EMIT positionChanged();
}

void PaneroBytesView::updateMetrics()
{
    const QFontMetricsF metrics(font());
    m_char = metrics.horizontalAdvance(QLatin1Char('0'));
    m_row = int(std::ceil(metrics.height())) + 2;
}

int PaneroBytesView::visibleRows() const
{
    return qMax(1, viewport()->height() / m_row);
}

QByteArray PaneroBytesView::read(qint64 from, qint64 count) const
{
    if (!m_file.isOpen() || from < 0 || from >= m_size || !m_file.seek(from))
        return QByteArray();
    return m_file.read(count);
}

qint64 PaneroBytesView::lineStart(qint64 offset) const
{
    offset = qBound<qint64>(0, offset, m_size);
    const qint64 from = qMax<qint64>(0, offset - LineLimit);
    const QByteArray before = read(from, offset - from);
    const int newline = before.lastIndexOf('\n');
    return newline >= 0 ? from + newline + 1 : from;
}

void PaneroBytesView::updateScrollBars()
{
    const int rows = visibleRows();
    const bool fits = m_mode == Mode::Bytes ? m_size <= qint64(rows) * PerRow
                                            : m_size < 256 * 1024 && read(0, m_size).count('\n') < rows;
    m_settingBar = true;
    verticalScrollBar()->setRange(0, fits ? 0 : ScrollSteps);
    verticalScrollBar()->setPageStep(fits ? 1 : int(qBound<double>(1, double(ScrollSteps) * rows * PerRow / double(m_size), ScrollSteps / 2)));
    verticalScrollBar()->setSingleStep(1);
    verticalScrollBar()->setValue(fits || m_size == 0 ? 0 : int(double(ScrollSteps) * double(m_top) / double(m_size)));
    m_settingBar = false;
    const int columns = m_mode == Mode::Bytes ? m_offsetDigits + 2 + PerRow * 3 + 2 + PerRow + 1 : m_columns;
    horizontalScrollBar()->setRange(0, qMax(0, int(columns * m_char) + 16 - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
    horizontalScrollBar()->setSingleStep(int(m_char * 4));
}

void PaneroBytesView::setTop(qint64 offset)
{
    // the last screen of the file is the end, not an empty page
    if (m_mode == Mode::Bytes) {
        const qint64 last = qMax<qint64>(0, (m_size + PerRow - 1) / PerRow - visibleRows() + 1) * PerRow;
        offset = qBound<qint64>(0, offset / PerRow * PerRow, last);
    } else {
        offset = qBound<qint64>(0, offset, qMax<qint64>(0, m_size - 1));
    }
    if (offset != m_top) {
        m_top = offset;
        viewport()->update();
        Q_EMIT positionChanged();
    }
    m_settingBar = true;
    if (verticalScrollBar()->maximum() > 0 && m_size > 0)
        verticalScrollBar()->setValue(int(double(ScrollSteps) * double(m_top) / double(m_size)));
    m_settingBar = false;
}

void PaneroBytesView::goTo(qint64 offset)
{
    if (m_mode == Mode::Bytes)
        setTop((offset / PerRow - visibleRows() / 3) * PerRow);
    else
        setTop(lineStart(offset));
}

void PaneroBytesView::scrollLines(int lines)
{
    if (m_mode == Mode::Bytes) {
        setTop(m_top + qint64(lines) * PerRow);
        return;
    }
    qint64 top = m_top;
    for (; lines > 0; --lines) {
        const QByteArray line = read(top, LineLimit);
        const int newline = line.indexOf('\n');
        const qint64 next = top + (newline >= 0 ? newline + 1 : line.size());
        if (next >= m_size)
            break;
        top = next;
    }
    for (; lines < 0 && top > 0; ++lines)
        top = lineStart(top - 1);
    setTop(top);
}

// ---- painting ---------------------------------------------------------------------

QString PaneroBytesView::decoded(const QByteArray &line) const
{
    QString text = m_utf8 ? QString::fromUtf8(line) : QString::fromLatin1(line);
    if (text.endsWith(QLatin1Char('\r')))
        text.chop(1);
    text.replace(QLatin1Char('\t'), QStringLiteral("    "));
    return text;
}

void PaneroBytesView::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    painter.setFont(font());
    if (m_mode == Mode::Bytes)
        paintBytes(painter);
    else
        paintLines(painter);
}

void PaneroBytesView::paintBytes(QPainter &painter)
{
    const int left = 8 - horizontalScrollBar()->value();
    const int ascent = QFontMetrics(font()).ascent() + 1;
    const qreal bytesAt = left + (m_offsetDigits + 2) * m_char;
    const qreal textAt = bytesAt + (PerRow * 3 + 2) * m_char;
    const QColor quiet = palette().color(QPalette::Disabled, QPalette::Text);
    const QColor normal = palette().color(QPalette::Text);
    const int rows = visibleRows() + 1;
    const QByteArray data = read(m_top, qint64(rows) * PerRow);
    for (int row = 0; row * PerRow < data.size(); ++row) {
        const int y = row * m_row;
        const qint64 offset = m_top + qint64(row) * PerRow;
        painter.setPen(quiet);
        painter.drawText(QPointF(left, y + ascent), QStringLiteral("%1").arg(offset, m_offsetDigits, 16, QLatin1Char('0')).toUpper());
        for (int i = 0; i < PerRow && row * PerRow + i < data.size(); ++i) {
            const uchar byte = uchar(data.at(row * PerRow + i));
            const qreal x = bytesAt + (i * 3 + (i >= 8 ? 1 : 0)) * m_char;
            const qreal tx = textAt + i * m_char;
            const bool marked = offset + i >= m_selectionStart && offset + i < m_selectionEnd;
            if (marked) {
                painter.fillRect(QRectF(x - m_char / 2, y, m_char * 3, m_row), palette().highlight());
                painter.fillRect(QRectF(tx, y, m_char, m_row), palette().highlight());
            }
            painter.setPen(marked ? palette().color(QPalette::HighlightedText) : byte == 0 ? quiet : normal);
            painter.drawText(QPointF(x, y + ascent), QStringLiteral("%1").arg(byte, 2, 16, QLatin1Char('0')).toUpper());
            const QChar c = shown(byte);
            painter.setPen(marked ? palette().color(QPalette::HighlightedText) : c == QChar(0x00b7) ? quiet : normal);
            painter.drawText(QPointF(tx, y + ascent), c);
        }
    }
}

void PaneroBytesView::paintLines(QPainter &painter)
{
    const int left = 8 - horizontalScrollBar()->value();
    const int ascent = QFontMetrics(font()).ascent() + 1;
    const int rows = visibleRows() + 1;
    const QFontMetricsF metrics(font());
    qreal widest = 0;
    qint64 offset = m_top;
    for (int row = 0; row < rows && offset < m_size; ++row) {
        QByteArray line = read(offset, LineLimit);
        const int newline = line.indexOf('\n');
        const qint64 next = offset + (newline >= 0 ? newline + 1 : line.size());
        if (newline >= 0)
            line.truncate(newline);
        const int y = row * m_row;
        if (hasSelection() && m_selectionStart < offset + line.size() && m_selectionEnd > offset) {
            const int from = int(qMax<qint64>(0, m_selectionStart - offset));
            const int to = int(qMin<qint64>(line.size(), m_selectionEnd - offset));
            const qreal x1 = metrics.horizontalAdvance(decoded(line.left(from)));
            const qreal x2 = metrics.horizontalAdvance(decoded(line.left(to)));
            painter.fillRect(QRectF(left + x1, y, qMax(m_char / 2, x2 - x1), m_row), palette().highlight());
        }
        painter.setPen(palette().color(QPalette::Text));
        const QString text = decoded(line);
        painter.drawText(QPointF(left, y + ascent), text);
        widest = qMax(widest, qreal(line.size()) * m_char > viewport()->width() ? metrics.horizontalAdvance(text) : 0);
        offset = next;
    }
    // the widest line seen so far decides how far it scrolls to the right
    const int columns = int(std::ceil(widest / m_char)) + 2;
    if (columns > m_columns) {
        m_columns = columns;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: text raw columns=%d", m_columns);
        QTimer::singleShot(0, this, &PaneroBytesView::updateScrollBars);
    }
}

// ---- keys and mouse ------------------------------------------------------------------

void PaneroBytesView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBars();
}

void PaneroBytesView::changeEvent(QEvent *event)
{
    QAbstractScrollArea::changeEvent(event);
    if (event->type() == QEvent::FontChange) {
        updateMetrics();
        updateScrollBars();
        viewport()->update();
    }
}

void PaneroBytesView::scrollContentsBy(int, int)
{
    viewport()->update(); // drawn from m_top, never moved
}

void PaneroBytesView::wheelEvent(QWheelEvent *event)
{
    if (event->angleDelta().y() == 0) {
        QAbstractScrollArea::wheelEvent(event);
        return;
    }
    const int lines = -event->angleDelta().y() * QApplication::wheelScrollLines() / 120;
    scrollLines(lines != 0 ? lines : event->angleDelta().y() > 0 ? -1 : 1);
    event->accept();
}

void PaneroBytesView::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Copy)) {
        copy(false);
        return;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        select(0, m_size);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Up:
        scrollLines(-1);
        return;
    case Qt::Key_Down:
        scrollLines(1);
        return;
    case Qt::Key_PageUp:
        scrollLines(-visibleRows());
        return;
    case Qt::Key_PageDown:
        scrollLines(visibleRows());
        return;
    case Qt::Key_Home:
        setTop(0);
        return;
    case Qt::Key_End:
        setTop(m_size);
        if (m_mode == Mode::Lines)
            scrollLines(-visibleRows() + 1);
        return;
    case Qt::Key_Left:
    case Qt::Key_Right:
        horizontalScrollBar()->triggerAction(event->key() == Qt::Key_Left ? QAbstractSlider::SliderSingleStepSub : QAbstractSlider::SliderSingleStepAdd);
        return;
    default:
        QAbstractScrollArea::keyPressEvent(event);
    }
}

qint64 PaneroBytesView::offsetAt(const QPoint &pos) const
{
    const int row = qBound(0, pos.y() / m_row, visibleRows());
    const qreal x = pos.x() - 8 + horizontalScrollBar()->value();
    if (m_mode == Mode::Bytes) {
        const qreal bytesAt = (m_offsetDigits + 2) * m_char;
        const qreal textAt = bytesAt + (PerRow * 3 + 2) * m_char;
        int column;
        if (x >= textAt - m_char) {
            column = int((x - textAt) / m_char);
        } else {
            qreal in = (x - bytesAt) / m_char;
            if (in >= 8 * 3 + 0.5)
                in -= 1;
            column = int(std::floor((in + 0.5) / 3));
        }
        return qBound<qint64>(0, m_top + qint64(row) * PerRow + qBound(0, column, PerRow - 1), m_size);
    }
    qint64 offset = m_top;
    QByteArray line;
    for (int i = 0; i <= row && offset < m_size; ++i) {
        line = read(offset, LineLimit);
        const int newline = line.indexOf('\n');
        if (i == row) {
            if (newline >= 0)
                line.truncate(newline);
            break;
        }
        offset += newline >= 0 ? newline + 1 : line.size();
    }
    const QFontMetricsF metrics(font());
    int low = 0;
    int high = line.size();
    while (low < high) { // the longest start of the line left of the pointer
        const int middle = (low + high + 1) / 2;
        if (metrics.horizontalAdvance(decoded(line.left(middle))) <= x)
            low = middle;
        else
            high = middle - 1;
    }
    return qMin(offset + low, m_size);
}

void PaneroBytesView::select(qint64 from, qint64 to)
{
    m_selectionStart = qMin(from, to);
    m_selectionEnd = qMax(from, to);
    viewport()->update();
    Q_EMIT positionChanged();
}

void PaneroBytesView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const qint64 at = offsetAt(event->pos());
    if (!(event->modifiers() & Qt::ShiftModifier) || m_anchor < 0)
        m_anchor = at;
    select(m_anchor, m_anchor == at ? at : at + (at > m_anchor ? 1 : 0));
}

void PaneroBytesView::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton) || m_anchor < 0)
        return;
    if (event->pos().y() < 0)
        scrollLines(-1);
    else if (event->pos().y() > viewport()->height())
        scrollLines(1);
    const qint64 at = offsetAt(event->pos());
    if (m_mode == Mode::Bytes && at >= m_anchor)
        select(m_anchor, qMin(at + 1, m_size)); // the byte under the pointer too
    else
        select(m_anchor, at);
}

void PaneroBytesView::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QAction *text = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy as Text"), this, [this]() {
        copy(false);
    });
    QAction *bytes = menu.addAction(i18n("Copy as Bytes"), this, [this]() {
        copy(true);
    });
    text->setEnabled(hasSelection());
    bytes->setEnabled(hasSelection());
    menu.exec(event->globalPos());
}

void PaneroBytesView::copy(bool asBytes)
{
    if (!hasSelection())
        return;
    const QByteArray data = read(m_selectionStart, qMin(m_selectionEnd - m_selectionStart, CopyLimit));
    if (m_selectionEnd - m_selectionStart > CopyLimit)
        Q_EMIT copyCut(CopyLimit);
    if (asBytes)
        QApplication::clipboard()->setText(QString::fromLatin1(data.toHex(' ')).toUpper());
    else
        QApplication::clipboard()->setText(m_utf8 ? QString::fromUtf8(data) : QString::fromLatin1(data));
}

// ---- searching --------------------------------------------------------------------------

QByteArray PaneroBytesView::pattern(const QString &typed, bool *caseMatters)
{
    static const QRegularExpression bytes(QStringLiteral("^\\s*0x((\\s*[0-9a-fA-F]{2})+)\\s*$"));
    const QRegularExpressionMatch match = bytes.match(typed);
    if (caseMatters)
        *caseMatters = match.hasMatch();
    return match.hasMatch() ? QByteArray::fromHex(match.captured(1).toLatin1()) : typed.toUtf8();
}

void PaneroBytesView::stopSearch()
{
    if (m_searching)
        *m_searching = true;
    m_searching.reset();
}

void PaneroBytesView::find(const QString &typed, bool forward)
{
    stopSearch();
    bool caseMatters = false;
    const QByteArray wanted = pattern(typed, &caseMatters);
    if (wanted.isEmpty())
        return;
    const auto stop = std::make_shared<std::atomic_bool>(false);
    m_searching = stop;
    const qint64 from = hasSelection() ? (forward ? m_selectionStart + 1 : m_selectionStart) : m_top;
    const QString path = m_file.fileName();
    auto *watcher = new QFutureWatcher<qint64>(this);
    connect(watcher, &QFutureWatcher<qint64>::finished, this, [this, watcher, stop, wanted]() {
        watcher->deleteLater();
        if (*stop)
            return;
        const qint64 at = watcher->result();
        if (at < 0) {
            Q_EMIT notFound();
            return;
        }
        goTo(at);
        m_anchor = at;
        select(at, at + wanted.size());
        Q_EMIT found(at);
    });
    watcher->setFuture(QtConcurrent::run([=]() {
        qint64 at = search(path, wanted, caseMatters, from, forward, stop);
        if (at < 0 && !*stop) // from the other end, as in the editor
            at = search(path, wanted, caseMatters, forward ? 0 : std::numeric_limits<qint64>::max(), forward, stop);
        return at;
    }));
}
