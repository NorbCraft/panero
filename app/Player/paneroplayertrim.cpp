/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroplayertrim.h"

#include "paneromediaprobe.h"
#include "panerompv.h"
#include "panerotrimcut.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/panerosafewriter.h"
#include "../ToolKit/panerosavepopup.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolicons.h"
#include "../Tools/panerotoolhost.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QTemporaryFile>
#include <QThreadPool>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#ifndef PANERO_LIBEXEC_DIR
#define PANERO_LIBEXEC_DIR "/usr/lib/panero"
#endif
#ifndef PANERO_LIBEXEC_FROM_BIN
#define PANERO_LIBEXEC_FROM_BIN "../lib/panero"
#endif

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// "0:12.4", "1:02:03.4" (the locale's decimal sign): Trim shows tenths, as
/// the cut is that precise. @p point: a file name's ".".
QString clipTime(qint64 ms, QChar point = QLocale().decimalPoint())
{
    ms = qMax<qint64>(0, ms);
    const qint64 tenths = (ms + 50) / 100;
    const qint64 seconds = tenths / 10;
    const QString rest = QStringLiteral("%1%2%3").arg(seconds % 60, 2, 10, QLatin1Char('0')).arg(point).arg(tenths % 10);
    if (seconds >= 3600)
        return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg((seconds / 60) % 60, 2, 10, QLatin1Char('0')).arg(rest);
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(rest);
}

/// The length kept: "34.6 s" under a minute, else as a time.
QString lengthText(qint64 ms)
{
    if (ms < 60000)
        return i18nc("@info length in seconds", "%1 s", QLocale().toString(double(ms) / 1000.0, 'f', 1));
    return clipTime(ms);
}

QThreadPool *framePool()
{
    static QThreadPool *pool = []() {
        auto *created = new QThreadPool;
        created->setMaxThreadCount(2);
        return created;
    }();
    return pool;
}

QString globalPoint(const QPoint &point)
{
    return QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
}

QString centreOf(const QWidget *widget)
{
    return widget ? globalPoint(widget->mapToGlobal(widget->rect().center())) : QStringLiteral("-");
}

const char ActivityKey[] = "player-trim";
}

// ---- the timeline ---------------------------------------------------------------------

PaneroTrimTimeline::PaneroTrimTimeline(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("playerTrimTimeline"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    setAutoFillBackground(true);
    m_relayout.setSingleShot(true);
    m_relayout.setInterval(150);
    connect(&m_relayout, &QTimer::timeout, this, &PaneroTrimTimeline::requestFrames);
}

QSize PaneroTrimTimeline::sizeHint() const
{
    return QSize(640, 112);
}

QSize PaneroTrimTimeline::minimumSizeHint() const
{
    return QSize(240, 112);
}

void PaneroTrimTimeline::setVideo(const QString &path, qint64 duration)
{
    m_path = path;
    m_duration = qMax<qint64>(1, duration);
    m_start = 0;
    m_end = m_duration;
    m_position = 0;
    ++m_generation;
    m_frames.clear();
    m_relayout.start(); // when the timeline has its width
    update();
}

void PaneroTrimTimeline::setRange(qint64 start, qint64 end)
{
    m_end = qBound(shortest(), end, m_duration);
    m_start = qBound<qint64>(0, start, m_end - shortest());
    update();
}

void PaneroTrimTimeline::setPosition(qint64 ms)
{
    if (ms == m_position)
        return;
    m_position = ms;
    update();
}

QRectF PaneroTrimTimeline::strip() const
{
    return QRectF(24, 16, qMax(40, width() - 48), 60);
}

double PaneroTrimTimeline::xOf(qint64 ms) const
{
    const QRectF area = strip();
    return area.left() + area.width() * double(qBound<qint64>(0, ms, m_duration)) / double(m_duration);
}

qint64 PaneroTrimTimeline::msAt(double x) const
{
    const QRectF area = strip();
    return qBound<qint64>(0, qRound64((x - area.left()) / area.width() * double(m_duration)), m_duration);
}

QPoint PaneroTrimTimeline::handleCentre(bool start) const
{
    return mapToGlobal(QPointF(xOf(start ? m_start : m_end), strip().center().y()).toPoint());
}

QRect PaneroTrimTimeline::stripOnScreen() const
{
    const QRect area = strip().toRect();
    return QRect(mapToGlobal(area.topLeft()), area.size());
}

PaneroTrimTimeline::Drag PaneroTrimTimeline::handleAt(const QPointF &point) const
{
    const QRectF area = strip();
    if (point.y() < area.top() - 10 || point.y() > area.bottom() + 10)
        return Drag::None;
    const double toStart = qAbs(point.x() - xOf(m_start));
    const double toEnd = qAbs(point.x() - xOf(m_end));
    if (qMin(toStart, toEnd) > 11)
        return Drag::Head;
    // the handles side by side: the one on the side of the press
    if (qFuzzyCompare(toStart + 1, toEnd + 1))
        return point.x() < xOf(m_start) ? Drag::Start : Drag::End;
    return toStart < toEnd ? Drag::Start : Drag::End;
}

void PaneroTrimTimeline::requestFrames()
{
    // as many frames as fit at 16:9, each the key frame in the middle of its part
    const QRectF area = strip();
    const int count = qMax(1, qRound(area.width() / (area.height() * 16.0 / 9.0)));
    ++m_generation;
    m_frames = QVector<QImage>(count);
    m_waiting = count;
    if (m_path.isEmpty())
        return;
    const int side = qRound(area.height() * 2 * devicePixelRatioF());
    const int generation = m_generation;
    for (int i = 0; i < count; ++i) {
        const qint64 at = qint64((i + 0.5) * double(m_duration) / count);
        const QString path = m_path;
        auto *watcher = new QFutureWatcher<QImage>(this);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, generation, i]() {
            const QImage frame = watcher->result();
            watcher->deleteLater();
            if (generation != m_generation || i >= m_frames.size())
                return;
            m_frames[i] = frame;
            update();
            if (--m_waiting == 0)
                Q_EMIT framesShown(m_frames.size());
        });
        watcher->setFuture(QtConcurrent::run(framePool(), [path, at, side]() {
            return PaneroMediaProbe::frameAt(path, at, side);
        }));
    }
}

void PaneroTrimTimeline::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!isEnabled())
        painter.setOpacity(0.55);
    const QRectF area = strip();
    QPainterPath rounded;
    rounded.addRoundedRect(area, 8, 8);

    // the frames, each filling its part
    painter.save();
    painter.setClipPath(rounded);
    painter.fillRect(area, QColor(24, 24, 24));
    const double cell = area.width() / qMax(1, m_frames.size());
    for (int i = 0; i < m_frames.size(); ++i) {
        const QImage &frame = m_frames.at(i);
        if (frame.isNull())
            continue;
        const QRectF target(area.left() + i * cell, area.top(), cell + 1, area.height());
        QSizeF source = target.size();
        source.scale(frame.size(), Qt::KeepAspectRatio);
        const QRectF from((frame.width() - source.width()) / 2, (frame.height() - source.height()) / 2, source.width(), source.height());
        painter.drawImage(target, frame, from);
    }
    // what is cut off is dimmed
    const double left = xOf(m_start);
    const double right = xOf(m_end);
    painter.fillRect(QRectF(area.left(), area.top(), left - area.left(), area.height()), QColor(0, 0, 0, 160));
    painter.fillRect(QRectF(right, area.top(), area.right() - right, area.height()), QColor(0, 0, 0, 160));
    painter.restore();

    // the part kept: an accent frame with a handle at each end
    const QColor accent = palette().color(QPalette::Highlight);
    const QRectF kept(left, area.top(), right - left, area.height());
    painter.setPen(QPen(accent, 3));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(kept.adjusted(1.5, 1.5, -1.5, -1.5), 6, 6);
    for (const double x : {left, right}) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(x - 7, area.top() - 5, 14, area.height() + 10), 5, 5);
        painter.setBrush(palette().color(QPalette::HighlightedText));
        painter.drawRoundedRect(QRectF(x - 1.5, area.center().y() - 11, 3, 22), 1.5, 1.5);
    }

    // the play head: white with a shadow, so it shows on light and dark frames
    const double head = xOf(m_position);
    painter.setPen(QPen(QColor(0, 0, 0, 110), 4, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(head, area.top() - 7), QPointF(head, area.bottom() + 7));
    painter.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(head, area.top() - 7), QPointF(head, area.bottom() + 7));

    // the times under the handles, apart when they meet
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.9);
    painter.setFont(small);
    painter.setPen(palette().color(QPalette::WindowText));
    const QFontMetricsF metrics(small);
    const QString startText = clipTime(m_start);
    const QString endText = clipTime(m_end);
    const double startWidth = metrics.horizontalAdvance(startText) + 8;
    const double endWidth = metrics.horizontalAdvance(endText) + 8;
    double startX = qBound(0.0, left - startWidth / 2, width() - startWidth);
    double endX = qBound(0.0, right - endWidth / 2, width() - endWidth);
    if (startX + startWidth > endX) {
        const double middle = (left + right) / 2;
        startX = qMax(0.0, middle - startWidth);
        endX = qMin(width() - endWidth, middle);
    }
    const double y = area.bottom() + 9;
    painter.drawText(QRectF(startX, y, startWidth, metrics.height() + 2), Qt::AlignCenter, startText);
    painter.drawText(QRectF(endX, y, endWidth, metrics.height() + 2), Qt::AlignCenter, endText);
}

void PaneroTrimTimeline::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !isEnabled()) {
        QWidget::mousePressEvent(event);
        return;
    }
    m_drag = handleAt(event->localPos());
    if (m_drag == Drag::Head) {
        m_position = msAt(event->localPos().x());
        update();
        Q_EMIT seekRequested(m_position, false);
    }
    event->accept();
}

void PaneroTrimTimeline::mouseMoveEvent(QMouseEvent *event)
{
    const double x = event->localPos().x();
    switch (m_drag) {
    case Drag::None: {
        const Drag over = handleAt(event->localPos());
        setCursor(over == Drag::Start || over == Drag::End ? Qt::SizeHorCursor : Qt::ArrowCursor);
        break;
    }
    case Drag::Start:
        m_start = qBound<qint64>(0, msAt(x), m_end - shortest());
        update();
        Q_EMIT handleMoved(true, m_start, false);
        break;
    case Drag::End:
        m_end = qBound(m_start + shortest(), msAt(x), m_duration);
        update();
        Q_EMIT handleMoved(false, m_end, false);
        break;
    case Drag::Head:
        m_position = msAt(x);
        update();
        Q_EMIT seekRequested(m_position, false);
        break;
    }
}

void PaneroTrimTimeline::mouseReleaseEvent(QMouseEvent *event)
{
    const Drag drag = m_drag;
    m_drag = Drag::None;
    if (event->button() != Qt::LeftButton)
        return;
    if (drag == Drag::Start)
        Q_EMIT handleMoved(true, m_start, true);
    else if (drag == Drag::End)
        Q_EMIT handleMoved(false, m_end, true);
    else if (drag == Drag::Head)
        Q_EMIT seekRequested(m_position, true);
}

void PaneroTrimTimeline::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (!m_path.isEmpty())
        m_relayout.start();
}

void PaneroTrimTimeline::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::EnabledChange)
        update();
    QWidget::changeEvent(event);
}

// ---- the mode -------------------------------------------------------------------------

PaneroTrimMode::PaneroTrimMode(QMainWindow *window, PaneroMpv *player, PaneroToolHost *host)
    : QObject(window)
    , m_window(window)
    , m_player(player)
    , m_host(host)
{
    build();
    connect(m_player, &PaneroMpv::changed, this, &PaneroTrimMode::playerChanged);
}

PaneroTrimMode::~PaneroTrimMode()
{
    // the window closes while a clip is written: the helper stops, its file goes
    if (m_cut) {
        m_cut->disconnect(this);
        m_cut->kill();
        m_cut->waitForFinished(2000);
        if (!m_staged.isEmpty())
            QFile::remove(m_staged);
        if (m_host)
            m_host->endActivity(QLatin1String(ActivityKey), false, QFileInfo(m_target).fileName(), QString(), i18n("Stopped"));
    }
}

void PaneroTrimMode::trace(const QString &text) const
{
    if (tracing())
        qInfo("ui: player trim %s", qPrintable(text));
}

QString PaneroTrimMode::helperProgram()
{
    // the build tree; an installation where it was put (a staged one too); where it was built for
    const QString programs = QCoreApplication::applicationDirPath();
    for (const QString &folder : {programs, QDir(programs).filePath(QStringLiteral(PANERO_LIBEXEC_FROM_BIN)), QStringLiteral(PANERO_LIBEXEC_DIR)}) {
        const QFileInfo program(QDir(folder).filePath(QStringLiteral("panero-trim")));
        if (program.isFile() && program.isExecutable())
            return program.absoluteFilePath();
    }
    return QString();
}

void PaneroTrimMode::build()
{
    m_bar = new PaneroModeBar(i18n("Trim"), QStringLiteral("playerTrimBar"), m_window);
    // the round 2 mockup "trim": Play Selection; what is kept; Cancel and Save Clip…
    m_play = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-play")), i18n("Play Selection"), this);
    m_play->setToolTip(i18n("Play the part that is kept (Space)"));
    m_playButton = m_bar->addButton(m_play, Qt::ToolButtonTextBesideIcon);
    m_playButton->setObjectName(QStringLiteral("playerTrimPlay"));
    m_bar->addStretch();
    m_keep = new PaneroBarLabel(m_bar);
    m_keep->setObjectName(QStringLiteral("playerTrimKeep"));
    m_bar->addWidget(m_keep);
    m_bar->addStretch();
    m_cancel = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    m_cancel->setToolTip(i18n("Leave Trim; nothing is written (Esc)"));
    m_cancelButton = m_bar->addFixed(m_cancel);
    m_save = new QAction(PaneroToolIcons::icon(QStringLiteral("document-save")), i18n("Save Clip…"), this);
    m_save->setShortcut(QKeySequence::Save);
    m_save->setEnabled(false);
    m_window->addAction(m_save);
    m_saveButton = m_bar->addPrimary(m_save);
    m_saveButton->setObjectName(QStringLiteral("playerTrimSave"));

    m_timeline = new PaneroTrimTimeline(m_window);
    m_timeline->hide();
    connect(m_timeline, &PaneroTrimTimeline::handleMoved, this, &PaneroTrimMode::handleMoved);
    connect(m_timeline, &PaneroTrimTimeline::seekRequested, this, [this](qint64 ms, bool exact) {
        m_playing = false;
        m_player->setPaused(true);
        m_player->seek(ms, exact);
    });
    connect(m_timeline, &PaneroTrimTimeline::framesShown, this, [this](int count) {
        trace(QStringLiteral("frames %1").arg(count));
    });

    // I and O set the handles where the play head is; Home and End go to them
    const auto key = [this](const QKeySequence &sequence, const std::function<void()> &run) {
        auto *action = new QAction(this);
        action->setShortcut(sequence);
        action->setEnabled(false);
        m_window->addAction(action);
        m_keys.append(action);
        connect(action, &QAction::triggered, this, run);
    };
    key(QKeySequence(Qt::Key_I), [this]() {
        setHandleHere(true);
    });
    key(QKeySequence(Qt::Key_O), [this]() {
        setHandleHere(false);
    });
    key(QKeySequence(Qt::Key_Home), [this]() {
        goToHandle(true);
    });
    key(QKeySequence(Qt::Key_End), [this]() {
        goToHandle(false);
    });

    connect(m_play, &QAction::triggered, this, &PaneroTrimMode::playSelection);
    connect(m_cancel, &QAction::triggered, this, &PaneroTrimMode::escape);
    connect(m_save, &QAction::triggered, this, &PaneroTrimMode::save);
}

void PaneroTrimMode::begin(const QString &path, qint64 duration)
{
    m_active = true;
    m_path = path;
    m_duration = duration;
    m_wanted = -1;
    m_snapped = false;
    m_playing = false;
    m_player->setPaused(true);
    m_timeline->setVideo(path, duration);
    m_timeline->setPosition(m_player->state().position);
    m_timeline->setEnabled(true);
    m_play->setEnabled(true);
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(true);
    m_bar->show();
    m_timeline->show();
    updateLabel();
    trace(QStringLiteral("on duration=%1").arg(duration));
    if (tracing()) {
        QTimer::singleShot(600, this, [this]() {
            if (!m_active)
                return;
            const QRect area = m_timeline->stripOnScreen();
            trace(QStringLiteral("bar play=%1 cancel=%2 save=%3")
                      .arg(centreOf(m_playButton), centreOf(m_cancelButton), centreOf(m_saveButton)));
            trace(QStringLiteral("strip=%1,%2,%3,%4 start=%5 end=%6")
                      .arg(area.x())
                      .arg(area.y())
                      .arg(area.width())
                      .arg(area.height())
                      .arg(globalPoint(m_timeline->handleCentre(true)), globalPoint(m_timeline->handleCentre(false))));
        });
    }
}

void PaneroTrimMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    ++m_lookup;
    if (m_keyLookup)
        m_keyLookup->kill();
    m_playing = false;
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(false);
    m_save->setEnabled(false);
    m_bar->hide();
    m_timeline->hide();
    trace(QStringLiteral("off"));
}

void PaneroTrimMode::playerChanged()
{
    if (!m_active)
        return;
    const PaneroMediaView::State state = m_player->state();
    m_timeline->setPosition(state.position);
    if (m_playing) {
        // the selection plays to the end handle, then pauses there
        if (state.ended || (!state.paused && state.position >= m_timeline->end() - 20)) {
            m_playing = false;
            m_player->setPaused(true);
            trace(QStringLiteral("selection played to %1").arg(state.position));
        }
    }
    const bool running = !state.paused && !state.ended;
    const QString text = running ? i18n("Pause") : i18n("Play Selection");
    if (m_play->text() != text) {
        m_play->setText(text);
        m_play->setIcon(PaneroToolIcons::icon(running ? QStringLiteral("panero-pause") : QStringLiteral("panero-play")));
    }
}

void PaneroTrimMode::playSelection()
{
    if (!m_active || m_cut)
        return;
    const PaneroMediaView::State state = m_player->state();
    if (!state.paused && !state.ended) {
        m_playing = false;
        m_player->setPaused(true);
        trace(QStringLiteral("pause at %1").arg(state.position));
        return;
    }
    // TOOLS-SPEC §3.2: play from the start handle
    m_player->seek(m_timeline->start(), true);
    m_playing = true;
    m_player->setPaused(false);
    trace(QStringLiteral("play selection from %1").arg(m_timeline->start()));
}

void PaneroTrimMode::togglePlay()
{
    if (!m_active || m_cut)
        return;
    const PaneroMediaView::State state = m_player->state();
    const qint64 position = state.position;
    if (!state.paused && !state.ended) {
        m_playing = false;
        m_player->setPaused(true);
        trace(QStringLiteral("pause at %1").arg(position));
    } else if (!state.ended && position >= m_timeline->start() && position < m_timeline->end() - 100) {
        // within the selection: on from here to the end handle
        m_playing = true;
        m_player->setPaused(false);
        trace(QStringLiteral("play on from %1").arg(position));
    } else {
        playSelection();
    }
}

void PaneroTrimMode::handleMoved(bool start, qint64 ms, bool released)
{
    if (m_playing || !m_player->state().paused) {
        m_playing = false;
        m_player->setPaused(true);
    }
    if (start) {
        // a copied video starts at a key frame: shown while dragging, chosen when let go
        m_snapped = false;
        m_wanted = -1;
        if (released)
            snapStart(ms);
        else
            m_player->seek(ms, false);
    } else {
        m_player->seek(ms, released);
        if (released)
            trace(QStringLiteral("range %1-%2").arg(m_timeline->start()).arg(m_timeline->end()));
    }
    updateLabel();
}

void PaneroTrimMode::snapStart(qint64 wanted)
{
    m_wanted = wanted;
    const int lookup = ++m_lookup;
    if (m_keyLookup)
        m_keyLookup->kill();
    const QString program = helperProgram();
    if (program.isEmpty()) {
        trace(QStringLiteral("no helper"));
        m_player->seek(wanted, true);
        updateLabel();
        return;
    }
    auto *process = new QProcess(this);
    m_keyLookup = process;
    process->setProcessChannelMode(QProcess::SeparateChannels);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, process, lookup, wanted](int exitCode) {
        process->deleteLater();
        if (lookup != m_lookup || !m_active)
            return;
        const QStringList parts = QString::fromUtf8(process->readAllStandardOutput()).trimmed().split(QLatin1Char(' '));
        qint64 start = -1;
        PaneroTrimCut::KeyFrames frames;
        if (exitCode == 0 && parts.size() == 4 && parts.first() == QLatin1String("key-frames")) {
            frames.before = parts.at(1).toLongLong();
            frames.after = parts.at(2).toLongLong();
            start = PaneroTrimCut::snappedStart(frames, wanted, m_timeline->end());
        }
        if (start >= 0) {
            m_timeline->setRange(start, m_timeline->end());
            m_snapped = qAbs(m_timeline->start() - wanted) > 40;
        } else {
            m_snapped = false; // the cut takes the key frame before by itself
        }
        trace(QStringLiteral("start wanted=%1 key-frames=%2,%3 start=%4").arg(wanted).arg(frames.before).arg(frames.after).arg(m_timeline->start()));
        m_player->seek(m_timeline->start(), true);
        updateLabel();
        if (tracing())
            trace(QStringLiteral("handles start=%1 end=%2").arg(globalPoint(m_timeline->handleCentre(true)), globalPoint(m_timeline->handleCentre(false))));
    });
    QTimer::singleShot(10000, process, [process]() {
        process->kill();
    });
    process->start(program, {QStringLiteral("key-frames"), m_path, QString::number(wanted)});
    updateLabel();
}

void PaneroTrimMode::updateLabel()
{
    const qint64 start = m_timeline->start();
    const qint64 end = m_timeline->end();
    if (m_cut)
        return; // the label shows the save's progress
    QString text = i18nc("@info Trim: the part kept, from – to · length", "Keep %1 – %2 · %3", clipTime(start), clipTime(end), lengthText(end - start));
    QString tip;
    if (m_snapped) {
        // TOOLS-SPEC §3.2: the cut snaps to the nearest key frame and shows it before saving
        text += QStringLiteral(" · ") + i18n("starts at the nearest key frame");
        tip = i18n("You chose %1. A clip that is not re-encoded can only start at a key frame; the nearest is at %2.", clipTime(m_wanted),
                   clipTime(start));
    }
    m_keep->setText(text);
    m_keep->setToolTip(tip);
    const bool looking = m_keyLookup && m_keyLookup->state() != QProcess::NotRunning;
    const bool changed = start > 0 || end < m_duration - 50;
    m_save->setEnabled(m_active && !looking && changed && end - start >= PaneroTrimTimeline::shortest());
    m_save->setToolTip(changed ? i18n("Save the part that is kept as a new file, without re-encoding (Ctrl+S)")
                               : i18n("Move the handles to choose the part to keep"));
    if (tracing() && m_active)
        trace(QStringLiteral("keep %1").arg(text));
}

void PaneroTrimMode::setHandleHere(bool start)
{
    if (!m_active || m_cut)
        return;
    const qint64 position = m_player->state().position;
    if (start) {
        if (position > m_timeline->end() - PaneroTrimTimeline::shortest())
            return;
        m_timeline->setRange(position, m_timeline->end());
        handleMoved(true, position, true);
    } else {
        if (position < m_timeline->start() + PaneroTrimTimeline::shortest())
            return;
        m_timeline->setRange(m_timeline->start(), position);
        updateLabel();
        trace(QStringLiteral("range %1-%2").arg(m_timeline->start()).arg(m_timeline->end()));
    }
}

void PaneroTrimMode::goToHandle(bool start)
{
    if (!m_active)
        return;
    m_playing = false;
    m_player->setPaused(true);
    m_player->seek(start ? m_timeline->start() : m_timeline->end(), true);
}

void PaneroTrimMode::escape()
{
    if (m_cut) {
        stopSaving();
        return;
    }
    if (m_placing)
        return; // (it is there in a moment)
    Q_EMIT leaveRequested();
}

// ---- saving ---------------------------------------------------------------------------

void PaneroTrimMode::save()
{
    if (!m_active || isSaving() || !m_save->isEnabled())
        return;
    m_playing = false;
    m_player->setPaused(true);
    const qint64 start = m_timeline->start();
    const qint64 end = m_timeline->end();
    const QFileInfo video(m_path);
    auto fileTime = [](qint64 ms) {
        return clipTime(ms, QLatin1Char('.')).replace(QLatin1Char(':'), QLatin1Char('.'));
    };
    PaneroSavePopup::Request request;
    request.title = i18n("Save Clip");
    request.name = QStringLiteral("%1 %2-%3").arg(video.completeBaseName(), fileTime(start), fileTime(end));
    request.suffix = video.suffix();
    request.what = i18n("%1 – %2 of the video (%3), copied without re-encoding", clipTime(start), clipTime(end), lengthText(end - start));
    request.fileFolder = QFileInfo(video.absolutePath()).isWritable() ? video.absolutePath() : QString();
    request.settingsGroup = QStringLiteral("Player");
    trace(QStringLiteral("save asked %1").arg(request.name));
    QPointer<PaneroTrimMode> self(this);
    PaneroSavePopup::ask(m_window, request, [self](const PaneroSavePopup::Result &result) {
        if (!self || !self->m_active || result.files.isEmpty())
            return;
        self->m_replaced = result.replaced;
        self->writeClip(result.files.first(), result.keepExisting);
    });
}

void PaneroTrimMode::writeClip(const QString &target, bool keepExisting)
{
    const QString program = helperProgram();
    const QFileInfo wanted(target);
    auto fail = [this](const QString &detail) {
        trace(QStringLiteral("error %1").arg(detail));
        PaneroPopup popup(m_window, PaneroPopup::Error, i18n("The clip was not saved"), detail);
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
    };
    if (program.isEmpty()) {
        fail(i18n("The program that cuts videos (panero-trim) is missing from this installation of Panero."));
        return;
    }
    // written next to the target under a hidden name, checked, then put in place
    QTemporaryFile staged(wanted.absolutePath() + QStringLiteral("/.panero-clip-XXXXXX.") + QFileInfo(m_path).suffix());
    staged.setAutoRemove(false);
    if (!staged.open()) {
        fail(i18n("Panero cannot write in %1.", wanted.absolutePath()));
        return;
    }
    staged.close();
    m_staged = staged.fileName();
    m_target = target;
    m_keepExisting = keepExisting;
    m_stopped = false;
    m_cutDone.clear();
    m_cutError.clear();
    m_pending.clear();

    auto *process = new QProcess(this);
    m_cut = process;
    process->setProcessChannelMode(QProcess::SeparateChannels);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process]() {
        m_pending += process->readAllStandardOutput();
        int newline;
        while ((newline = m_pending.indexOf('\n')) >= 0) {
            const QString line = QString::fromUtf8(m_pending.left(newline)).trimmed();
            m_pending.remove(0, newline + 1);
            if (line.startsWith(QLatin1String("progress "))) {
                const int percent = line.mid(9).toInt();
                m_keep->setText(i18n("Saving the clip… %1%", percent));
                if (m_host)
                    m_host->showActivity(QLatin1String(ActivityKey), i18n("Save clip “%1”", QFileInfo(m_target).fileName()), percent, [this]() {
                        stopSaving();
                    });
                if (percent % 25 == 0)
                    trace(QStringLiteral("progress %1").arg(percent));
            } else if (line.startsWith(QLatin1String("done "))) {
                m_cutDone = line;
            } else if (line.startsWith(QLatin1String("error "))) {
                m_cutError = line.mid(6);
            }
        }
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &PaneroTrimMode::cutFinished);
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) { // finished() does not come then
            process->deleteLater();
            finishSaving(i18n("The program that cuts videos could not be started."));
        }
    });
    setBusy(true);
    m_keep->setText(i18n("Saving the clip…"));
    if (m_host)
        m_host->showActivity(QLatin1String(ActivityKey), i18n("Save clip “%1”", wanted.fileName()), 0, [this]() {
            stopSaving();
        });
    trace(QStringLiteral("save %1-%2 to %3 keep=%4").arg(m_timeline->start()).arg(m_timeline->end()).arg(target).arg(keepExisting));
    process->start(program, {QStringLiteral("cut"), m_path, QString::number(m_timeline->start()), QString::number(m_timeline->end()), m_staged});
}

void PaneroTrimMode::stopSaving()
{
    if (!m_cut)
        return;
    m_stopped = true;
    trace(QStringLiteral("stop"));
    m_cut->kill();
}

void PaneroTrimMode::cutFinished(int exitCode)
{
    QProcess *process = m_cut;
    if (process)
        process->deleteLater();
    if (m_stopped) {
        finishSaving(QStringLiteral("stopped"));
        return;
    }
    if (exitCode != 0 || m_cutDone.isEmpty()) {
        const QString code = m_cutError.section(QLatin1Char(' '), 0, 0);
        QString text;
        if (code == QLatin1String("open") || code == QLatin1String("read"))
            text = i18n("Panero could not read the video to the end of the clip; it may be damaged. A clip that ends earlier may work.");
        else if (code == QLatin1String("format"))
            text = i18n("This kind of video cannot be cut without re-encoding.");
        else if (code == QLatin1String("write"))
            text = i18n("The clip could not be written. Is the disk full?");
        else
            text = i18n("The program that cuts videos ended unexpectedly.");
        trace(QStringLiteral("cut failed %1 (exit %2)").arg(m_cutError).arg(exitCode));
        finishSaving(text);
        return;
    }
    // "done START DURATION STREAMS [LEFT,OUT]": checked again by reading the written file (the helper flushed it to the disk)
    const qint64 start = m_cutDone.section(QLatin1Char(' '), 1, 1).toLongLong();
    const qint64 expected = m_timeline->end() - start;
    trace(QStringLiteral("cut %1").arg(m_cutDone));
    auto *check = new QProcess(this);
    m_cut = check;
    check->setStandardInputFile(QProcess::nullDevice());
    connect(check, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, check, expected](int code) {
        check->deleteLater();
        if (m_stopped) {
            finishSaving(QStringLiteral("stopped"));
            return;
        }
        const QString answer = QString::fromUtf8(check->readAllStandardOutput()).trimmed();
        const qint64 length = answer.section(QLatin1Char(' '), 2, 2).toLongLong();
        const int streams = answer.section(QLatin1Char(' '), 3, 3).toInt();
        if (code != 0 || !answer.startsWith(QLatin1String("done ")) || streams < 1 || qAbs(length - expected) > qMax<qint64>(600, expected / 20)) {
            trace(QStringLiteral("check failed %1 (expected %2)").arg(answer).arg(expected));
            finishSaving(i18n("The written clip could not be read back correctly, so it was not kept."));
            return;
        }
        trace(QStringLiteral("verified %1 ms").arg(length));
        const qint64 wanted = m_timeline->end() - m_timeline->start();
        m_length = qAbs(length - expected) > 600 ? length : wanted; // (a film that ends before its index says)
        PaneroSafeWriter::copyAttributes(m_path, m_staged); // tags and ratings stay with the video
        placeClip();
    });
    connect(check, &QProcess::errorOccurred, this, [this, check](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            check->deleteLater();
            finishSaving(i18n("The program that cuts videos could not be started."));
        }
    });
    QTimer::singleShot(20000, check, [check]() {
        check->kill();
    });
    check->start(helperProgram(), {QStringLiteral("inspect"), m_staged});
}

void PaneroTrimMode::placeClip()
{
    // a file of the same name (the original too, when that was chosen) goes to the Trash
    const QString staged = m_staged;
    m_staged.clear();
    m_placing = true; // nothing closes Trim or the window until it has answered (review 7-9)
    PaneroNewFiles::place({{staged, m_target}}, m_keepExisting, m_replaced, this, [this](const PaneroNewFiles::Placed &placed) {
        if (!placed.error.isEmpty()) {
            finishSaving(placed.error);
            return;
        }
        if (!placed.replaced.isEmpty())
            trace(QStringLiteral("replaced file in the trash"));
        const QString path = placed.paths().first();
        const QString name = QFileInfo(path).fileName();
        if (m_host)
            m_host->recordUndo(i18n("Und&o: Create %1", name), PaneroSavePopup::undoOf(placed));
        trace(QStringLiteral("saved %1").arg(path));
        const QString length = lengthText(m_length);
        m_target = path;
        finishSaving(QString());
        QString text = i18n("Saved “%1”, %2.", name, length);
        // what a video beside it may have, and this clip does not
        const QStringList left = m_cutDone.section(QLatin1Char(' '), 4, 4).split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (left.contains(QLatin1String("cover")))
            text += QLatin1Char(' ') + i18n("Its cover picture is not in it.");
        if (left.contains(QLatin1String("data")))
            text += QLatin1Char(' ') + i18n("The camera's sensor data is not in it.");
        if (left.contains(QLatin1String("attachments")))
            text += QLatin1Char(' ') + i18n("Its attached files are not in it.");
        Q_EMIT saved(path, text);
    });
}

void PaneroTrimMode::finishSaving(const QString &error)
{
    const bool stopped = error == QLatin1String("stopped");
    if (!m_staged.isEmpty()) {
        QFile::remove(m_staged);
        m_staged.clear();
    }
    m_cut = nullptr;
    m_placing = false;
    setBusy(false);
    if (m_host)
        m_host->endActivity(QLatin1String(ActivityKey), false, QFileInfo(m_target).fileName(), error.isEmpty() ? m_target : QString(),
                            stopped ? i18n("Stopped") : error);
    updateLabel();
    if (stopped) {
        trace(QStringLiteral("stopped"));
    } else if (!error.isEmpty()) {
        trace(QStringLiteral("error %1").arg(QString(error).replace(QLatin1Char('\n'), QLatin1Char(' '))));
        PaneroPopup popup(m_window, PaneroPopup::Error, i18n("The clip was not saved"), error);
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
    }
    QMetaObject::invokeMethod(this, &PaneroTrimMode::savingEnded, Qt::QueuedConnection);
}

void PaneroTrimMode::setBusy(bool busy)
{
    m_timeline->setEnabled(!busy);
    m_play->setEnabled(!busy);
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(!busy && m_active);
    m_cancel->setToolTip(busy ? i18n("Stop saving the clip (Esc)") : i18n("Leave Trim; nothing is written (Esc)"));
    if (busy)
        m_save->setEnabled(false);
}
