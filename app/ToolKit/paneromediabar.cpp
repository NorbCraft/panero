/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromediabar.h"

#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include <KLocalizedString>

#include <QAction>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaMethod>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>

// ---- the seek bar -------------------------------------------------------------------

PaneroSeekBar::PaneroSeekBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("mediaSeekBar"));
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(i18n("Position"));
}

QSize PaneroSeekBar::sizeHint() const
{
    return QSize(300, 24);
}

QSize PaneroSeekBar::minimumSizeHint() const
{
    return QSize(60, 24);
}

void PaneroSeekBar::setDuration(qint64 ms)
{
    if (m_duration == ms)
        return;
    m_duration = qMax<qint64>(0, ms);
    update();
}

void PaneroSeekBar::setPosition(qint64 ms)
{
    if (m_dragging || m_position == ms)
        return;
    m_position = ms;
    update();
}

QRectF PaneroSeekBar::track() const
{
    // room for the handle at both ends
    return QRectF(7, height() / 2.0 - 2, qMax(1, width() - 14), 4);
}

qint64 PaneroSeekBar::timeAt(int x) const
{
    const QRectF line = track();
    const double share = qBound(0.0, (x - line.left()) / line.width(), 1.0);
    return qint64(share * double(m_duration));
}

void PaneroSeekBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor ink = palette().color(QPalette::WindowText);
    QColor rest = ink;
    rest.setAlpha(55);
    const QColor accent = palette().color(QPalette::Highlight);
    QRectF line = track();
    const bool active = underMouse() || m_dragging;
    if (active)
        line.adjust(0, -1, 0, 1);
    painter.setPen(Qt::NoPen);
    painter.setBrush(rest);
    painter.drawRoundedRect(line, line.height() / 2, line.height() / 2);
    if (m_duration <= 0)
        return;
    const double share = qBound(0.0, double(m_position) / double(m_duration), 1.0);
    QRectF played = line;
    played.setWidth(line.width() * share);
    painter.setBrush(accent);
    painter.drawRoundedRect(played, line.height() / 2, line.height() / 2);
    if (active && m_hover >= 0 && !m_dragging) {
        // where a click would go
        QColor mark = ink;
        mark.setAlpha(120);
        const double x = line.left() + line.width() * double(m_hover) / double(m_duration);
        painter.setBrush(mark);
        painter.drawRect(QRectF(x - 1, line.top(), 2, line.height()));
    }
    const double radius = active ? 7 : 5;
    const QPointF centre(played.right(), line.center().y());
    painter.setBrush(accent);
    painter.setPen(QPen(palette().color(QPalette::Window), 1.5));
    painter.drawEllipse(centre, radius, radius);
}

void PaneroSeekBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_duration <= 0) {
        QWidget::mousePressEvent(event);
        return;
    }
    m_dragging = true;
    m_position = timeAt(event->pos().x());
    m_lastDragSeek = QDateTime::currentMSecsSinceEpoch();
    Q_EMIT seekRequested(m_position, false);
    update();
}

void PaneroSeekBar::mouseMoveEvent(QMouseEvent *event)
{
    if (m_duration <= 0)
        return;
    m_hover = timeAt(event->pos().x());
    const QPoint anchor = mapToGlobal(QPoint(event->pos().x(), 0));
    if (m_dragging) {
        m_position = m_hover;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastDragSeek >= 80) {
            m_lastDragSeek = now;
            Q_EMIT seekRequested(m_position, false);
        }
    }
    if (m_timeTips)
        QToolTip::showText(anchor, PaneroMediaBar::timeText(m_hover, m_duration), this);
    Q_EMIT hovered(m_hover, anchor);
    update();
}

void PaneroSeekBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_dragging) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    m_dragging = false;
    m_position = timeAt(event->pos().x());
    Q_EMIT seekRequested(m_position, true);
    update();
}

void PaneroSeekBar::leaveEvent(QEvent *event)
{
    m_hover = -1;
    if (m_timeTips)
        QToolTip::hideText();
    Q_EMIT hoverEnded();
    update();
    QWidget::leaveEvent(event);
}

// ---- the bar -----------------------------------------------------------------------

PaneroMediaBar::PaneroMediaBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("mediaBar"));
    m_row = new QHBoxLayout(this);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(6);

    m_playAction = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-play")), i18n("Play"), this);
    m_playAction->setObjectName(QStringLiteral("mediaPlay"));
    connect(m_playAction, &QAction::triggered, this, [this]() {
        Q_EMIT pauseRequested(!m_paused);
    });
    m_play = new PaneroFlatButton(m_playAction, this, 22, 17);
    m_play->setObjectName(QStringLiteral("mediaPlayButton"));

    m_time = new QLabel(timeText(0), this);
    m_time->setObjectName(QStringLiteral("mediaTime"));
    m_time->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_seek = new PaneroSeekBar(this);
    m_length = new QLabel(timeText(0), this);
    m_length->setObjectName(QStringLiteral("mediaLength"));
    m_length->setForegroundRole(QPalette::PlaceholderText);
    connect(m_seek, &PaneroSeekBar::seekRequested, this, [this](qint64 ms, bool exact) {
        m_time->setText(timeText(ms, m_seek->duration()));
        Q_EMIT seekRequested(ms, exact);
    });

    m_muteAction = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-volume-high")), i18n("Mute"), this);
    m_muteAction->setObjectName(QStringLiteral("mediaMute"));
    connect(m_muteAction, &QAction::triggered, this, [this]() {
        Q_EMIT muteRequested(!m_muted);
    });
    m_mute = new PaneroFlatButton(m_muteAction, this);
    m_mute->setObjectName(QStringLiteral("mediaMuteButton"));
    m_mute->installEventFilter(this);

    m_openAction = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-open-in")), i18n("Open in Player"), this);
    m_openAction->setObjectName(QStringLiteral("mediaOpenInPlayer"));
    connect(m_openAction, &QAction::triggered, this, &PaneroMediaBar::openInPlayerRequested);
    m_open = new PaneroFlatButton(m_openAction, this);
    m_open->setObjectName(QStringLiteral("mediaOpenButton"));
    m_open->setToolTip(i18n("Open in Player (continues at the same time)"));
    m_open->hide();

    m_row->addWidget(m_play);
    m_row->addSpacing(2);
    m_row->addWidget(m_time);
    m_row->addWidget(m_seek, 1);
    m_row->addWidget(m_length);
    m_row->addSpacing(2);
    m_row->addWidget(m_mute);
    m_row->addWidget(m_open);
    updateTimes();
}

void PaneroMediaBar::setState(qint64 position, qint64 duration, bool paused, bool muted)
{
    const bool lengthChanged = duration != m_seek->duration();
    m_seek->setDuration(duration);
    m_seek->setPosition(position);
    if (m_paused != paused || !m_playAction->property("set").toBool()) {
        m_paused = paused;
        m_playAction->setProperty("set", true);
        m_playAction->setIcon(PaneroToolIcons::icon(paused ? QStringLiteral("panero-play") : QStringLiteral("panero-pause")));
        m_playAction->setText(paused ? i18n("Play") : i18n("Pause"));
        m_playAction->setToolTip(paused ? i18n("Play (Space)") : i18n("Pause (Space)"));
    }
    if (m_muted != muted) {
        m_muted = muted;
        setVolume(m_volume);
    }
    if (lengthChanged)
        updateTimes();
    if (!m_seek->isDragging())
        m_time->setText(timeText(position, duration));
}

void PaneroMediaBar::setVolume(int volume)
{
    m_volume = volume;
    QString icon = QStringLiteral("panero-volume-high");
    if (m_muted || volume <= 0)
        icon = QStringLiteral("panero-volume-muted");
    else if (volume < 34)
        icon = QStringLiteral("panero-volume-low");
    else if (volume < 67)
        icon = QStringLiteral("panero-volume-medium");
    m_muteAction->setIcon(PaneroToolIcons::icon(icon));
    m_muteAction->setText(m_muted ? i18n("Sound On") : i18n("Mute"));
    m_muteAction->setToolTip(m_muted ? i18n("Sound on (M)")
                               : volumeScrolls() ? i18n("Mute (M) · volume %1% (scroll to change)", volume) : i18n("Mute (M)"));
}

bool PaneroMediaBar::volumeScrolls() const
{
    return isSignalConnected(QMetaMethod::fromSignal(&PaneroMediaBar::volumeStepRequested));
}

void PaneroMediaBar::setOpenInPlayerVisible(bool visible)
{
    m_open->setVisible(visible);
}

void PaneroMediaBar::addLeading(QWidget *widget)
{
    m_row->insertWidget(m_leadingCount++, widget);
}

void PaneroMediaBar::addAfterPlay(QWidget *widget)
{
    m_row->insertWidget(m_row->indexOf(m_play) + 1, widget);
}

void PaneroMediaBar::addTrailing(QWidget *widget)
{
    m_row->insertWidget(m_row->indexOf(m_open), widget);
}

bool PaneroMediaBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_mute && event->type() == QEvent::Wheel && volumeScrolls()) {
        const int delta = static_cast<QWheelEvent *>(event)->angleDelta().y();
        if (delta != 0)
            Q_EMIT volumeStepRequested(delta > 0 ? 5 : -5);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void PaneroMediaBar::updateTimes()
{
    // the times keep their width while they count (no jumping seek bar)
    const qint64 length = m_seek->duration();
    QString widest = timeText(length, length);
    for (QChar &c : widest) {
        if (c.isDigit())
            c = QLatin1Char('8');
    }
    const int width = fontMetrics().horizontalAdvance(widest) + 2;
    m_time->setMinimumWidth(width);
    m_length->setMinimumWidth(width);
    m_length->setText(length > 0 ? timeText(length, length) : QStringLiteral("–:––"));
}

QString PaneroMediaBar::timeText(qint64 ms, qint64 reference)
{
    const qint64 seconds = qMax<qint64>(0, ms) / 1000;
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds / 60) % 60;
    const qint64 rest = seconds % 60;
    if (hours > 0 || reference >= 3600 * 1000)
        return QStringLiteral("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QLatin1Char('0')).arg(rest, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(minutes).arg(rest, 2, 10, QLatin1Char('0'));
}

QImage PaneroMediaBar::squareThumbnail(const QImage &frame, qint64 duration, int side, qreal ratio)
{
    if (frame.isNull())
        return QImage();
    const int crop = qMin(frame.width(), frame.height());
    QImage square = frame.copy((frame.width() - crop) / 2, (frame.height() - crop) / 2, crop, crop)
                        .scaled(QSize(side, side) * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    square.setDevicePixelRatio(ratio);
    if (duration > 0)
        paintDurationBadge(square, duration);
    return square;
}

void PaneroMediaBar::paintDurationBadge(QImage &thumbnail, qint64 ms)
{
    if (thumbnail.isNull() || ms < 0)
        return;
    if (thumbnail.format() != QImage::Format_ARGB32_Premultiplied && thumbnail.format() != QImage::Format_RGB32)
        thumbnail = thumbnail.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&thumbnail);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    const qreal side = qMin(thumbnail.width(), thumbnail.height()) / thumbnail.devicePixelRatio();
    QFont font = painter.font();
    font.setPixelSize(qBound(9, int(side / 9), 14));
    font.setBold(true);
    painter.setFont(font);
    const QString text = timeText(ms);
    const QFontMetrics metrics(font);
    const QSizeF size(metrics.horizontalAdvance(text) + 8, metrics.height() + 2);
    const QSizeF image = QSizeF(thumbnail.size()) / thumbnail.devicePixelRatio();
    const QRectF label(image.width() - size.width() - 4, image.height() - size.height() - 4, size.width(), size.height());
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 170));
    painter.drawRoundedRect(label, 4, 4);
    painter.setPen(Qt::white);
    painter.drawText(label, Qt::AlignCenter, text);
}
