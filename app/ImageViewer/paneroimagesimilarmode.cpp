/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagesimilarmode.h"
#include "../panerowording.h"
#include "../FileSystem/paneroslowpaths.h"
#include "paneromodebar.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include <KAcceleratorManager>
#include <KLocalizedString>

#include <QAction>
#include <QDockWidget>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QMainWindow>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrentMap>

#include <cmath>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

const int thumbSize = 80;
const int columns = 3;

QLabel *note(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setForegroundRole(QPalette::PlaceholderText);
    label->setTextFormat(Qt::PlainText);
    return label;
}

/// The thumbnail in a square: the sharpest with a star in its corner, a
/// marked one (going to the Trash) faded.
QIcon thumbnailIcon(const QImage &image, bool best, bool marked, const QColor &accent, qreal ratio)
{
    QPixmap pixmap(QSize(thumbSize, thumbSize) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (marked)
        painter.setOpacity(0.35);
    QSizeF size = image.size();
    size.scale(thumbSize, thumbSize, Qt::KeepAspectRatio);
    const QRectF target(QPointF((thumbSize - size.width()) / 2, (thumbSize - size.height()) / 2), size);
    painter.drawImage(target, image);
    painter.setOpacity(1);
    if (best) {
        // a star on an accent disc, bottom right
        const QRectF disc(target.right() - 22, target.bottom() - 22, 20, 20);
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawEllipse(disc);
        QPainterPath star;
        const QPointF centre = disc.center();
        for (int i = 0; i < 10; ++i) {
            const double radius = i % 2 ? 3.2 : 7.0;
            const double angle = -M_PI / 2 + i * M_PI / 5;
            const QPointF point(centre.x() + radius * std::cos(angle), centre.y() + radius * std::sin(angle));
            if (i == 0)
                star.moveTo(point);
            else
                star.lineTo(point);
        }
        star.closeSubpath();
        painter.setBrush(Qt::white);
        painter.drawPath(star);
    }
    painter.end();
    return QIcon(pixmap);
}
}

PaneroSimilarMode::PaneroSimilarMode(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
    // As Convert's header: Close, the title in the middle, the main button on the right
    m_bar = new PaneroModeBar(i18n("Similar Photos"), QStringLiteral("imageSimilarBar"), window);
    auto *close = new QAction(PaneroToolIcons::icon(QStringLiteral("window-close")), i18n("Close"), this);
    close->setToolTip(i18n("Leave Similar Photos (Esc)"));
    m_bar->addFixed(close);
    m_bar->addStretch();
    m_title = m_bar->addTitle();
    m_bar->addStretch();
    m_trash = new QAction(PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")), this);
    m_trash->setToolTip(PANERO_TEXT(i18n("Move the marked photos of these groups to the Trash; Undo brings them back"), i18n("Move the marked photos of these groups to the Recycle Bin; Undo brings them back")));
    m_trashButton = m_bar->addPrimary(m_trash);
    m_trashButton->setObjectName(QStringLiteral("similarTrash"));
    connect(close, &QAction::triggered, this, &PaneroSimilarMode::leaveRequested);
    connect(m_trash, &QAction::triggered, this, [this]() {
        Q_EMIT trashRequested(markedHere());
    });

    m_dock = new QDockWidget(i18n("Similar Photos"), window);
    m_dock->setObjectName(QStringLiteral("similarDock"));
    m_dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_dock->setTitleBarWidget(new QWidget(m_dock));
    auto *panel = new QWidget(m_dock);
    panel->setMinimumWidth(columns * (thumbSize + 12) + 40);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(0, 10, 0, 10);

    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 4, 14, 14);
    layout->setSpacing(6);
    layout->addWidget(paneroSectionTitle(i18n("Similar Photos"), page));
    m_status = note(page);
    m_status->setObjectName(QStringLiteral("similarStatus"));
    layout->addWidget(m_status);
    m_groupsBox = new QWidget(page);
    m_groupsLayout = new QVBoxLayout(m_groupsBox);
    m_groupsLayout->setContentsMargins(0, 4, 0, 0);
    m_groupsLayout->setSpacing(14);
    layout->addWidget(m_groupsBox);
    layout->addStretch();
    auto *area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(page);
    paneroThinScrollBars(area);
    panelLayout->addWidget(area, 1);

    auto *bottom = new QVBoxLayout;
    bottom->setContentsMargins(14, 6, 14, 0);
    m_keepAll = new QPushButton(i18n("Keep the Best of Every Group"), panel);
    m_keepAll->setObjectName(QStringLiteral("similarKeepAll"));
    m_keepAll->setToolTip(i18n("Mark every photo but the sharpest of each group"));
    connect(m_keepAll, &QPushButton::clicked, this, [this]() {
        keepBest(m_groups);
    });
    bottom->addWidget(m_keepAll);
    auto *how = note(panel);
    how->setText(PANERO_TEXT(i18n("Keep the Best marks the other photos of a group. Move to Trash puts the marked ones in the Trash; Undo brings them back."), i18n("Keep the Best marks the other photos of a group. Move to Recycle Bin puts the marked ones in the Recycle Bin; Undo brings them back.")));
    bottom->addWidget(how);
    panelLayout->addLayout(bottom);
    m_dock->setWidget(panel);
    KAcceleratorManager::setNoAccel(panel);
    window->addDockWidget(Qt::RightDockWidgetArea, m_dock);
    m_dock->hide();

    connect(&m_watcher, &QFutureWatcher<Analysed>::progressValueChanged, this, [this](int done) {
        m_status->setText(i18n("Looking at %1 of %2 photos…", done, m_total));
    });
    connect(&m_watcher, &QFutureWatcher<Analysed>::finished, this, &PaneroSimilarMode::analysed);
}

PaneroSimilarMode::~PaneroSimilarMode()
{
    m_watcher.cancel();
    m_watcher.waitForFinished();
}

PaneroSimilarMode::Analysed PaneroSimilarMode::analyse(const QString &path)
{
    Analysed result;
    result.photo = PaneroImageSimilar::analyse(path, &result.thumbnail, 2 * thumbSize);
    return result;
}

void PaneroSimilarMode::begin(const QStringList &photos)
{
    m_active = true;
    m_watcher.cancel();
    m_photos.clear();
    m_thumbnails.clear();
    m_groups.clear();
    fill();
    QStringList local;
    for (const QString &path : photos) {
        if (!PaneroSlowPaths::isSlowPath(path))
            local.append(path);
    }
    m_skipped = int(photos.size() - local.size());
    m_total = int(local.size());
    m_title->setText(i18np("Similar Photos among %1 Photo", "Similar Photos among %1 Photos", m_total));
    m_status->setText(i18n("Looking at %1 of %2 photos…", 0, m_total));
    m_keepAll->setEnabled(false);
    m_bar->show();
    m_dock->show();
    updateMarks();
    if (tracing())
        qInfo("ui: similar mode on photos=%d skipped=%d", m_total, m_skipped);
    // every core reads photos; the mode can be left meanwhile
    m_watcher.setFuture(QtConcurrent::mapped(local, &PaneroSimilarMode::analyse));
}

void PaneroSimilarMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    m_watcher.cancel(); // the photos being read finish on their own
    m_bar->hide();
    m_dock->hide();
    if (tracing())
        qInfo("ui: similar mode off");
}

void PaneroSimilarMode::analysed()
{
    if (!m_active || m_watcher.isCanceled())
        return;
    const QList<Analysed> results = m_watcher.future().results();
    m_photos.clear();
    for (const Analysed &result : results) {
        if (!result.photo.valid)
            continue;
        m_photos.append(result.photo);
        m_thumbnails.insert(result.photo.path, result.thumbnail);
    }
    m_groups = PaneroImageSimilar::groups(m_photos);
    fill();
    if (tracing()) {
        QStringList best;
        for (const QVector<int> &group : qAsConst(m_groups))
            best << QFileInfo(m_photos.at(PaneroImageSimilar::best(m_photos, group)).path).fileName() + QLatin1Char('/') + QString::number(group.size());
        qInfo("ui: similar groups=%d read=%d best=%s", int(m_groups.size()), int(m_photos.size()), qPrintable(best.join(QLatin1Char(','))));
    }
}

void PaneroSimilarMode::fill()
{
    m_buttons.clear();
    while (QLayoutItem *item = m_groupsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        delete item;
    }
    if (!m_active)
        return;
    int similar = 0;
    for (const QVector<int> &group : qAsConst(m_groups))
        similar += group.size();
    QString text = m_groups.isEmpty()
        ? i18n("No similar photos: none were taken within seconds of another with the same view.")
        : i18np("%2 photos in 1 group were taken within seconds of each other with the same view. The star marks the sharpest.",
                "%2 photos in %1 groups were taken within seconds of each other with the same view. The star marks the sharpest of each.",
                m_groups.size(), similar);
    if (m_skipped > 0)
        text += QLatin1Char(' ') + i18np("1 photo in a network or cloud folder was left out.", "%1 photos in network or cloud folders were left out.", m_skipped);
    if (m_photos.isEmpty() && m_total == 0)
        text = i18n("Similar Photos works on photos in local folders.");
    m_status->setText(text);
    m_keepAll->setEnabled(!m_groups.isEmpty());

    const QLocale locale;
    for (int g = 0; g < m_groups.size(); ++g) {
        const QVector<int> group = m_groups.at(g);
        const int best = PaneroImageSimilar::best(m_photos, group);
        auto *box = new QWidget(m_groupsBox);
        auto *column = new QVBoxLayout(box);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(4);
        auto *header = new QHBoxLayout;
        auto *title = new QLabel(i18ncp("@info 3 photos · the time", "%1 photo · %2", "%1 photos · %2", group.size(),
                                        locale.toString(m_photos.at(group.first()).taken, QLocale::ShortFormat)),
                                 box);
        header->addWidget(title, 1);
        auto *keep = new QPushButton(i18n("Keep the Best"), box);
        keep->setObjectName(QStringLiteral("similarKeep%1").arg(g));
        keep->setToolTip(i18n("Mark the other photos of this group"));
        paneroFlatTextButton(keep);
        connect(keep, &QPushButton::clicked, this, [this, group]() {
            keepBest({group});
        });
        header->addWidget(keep);
        column->addLayout(header);
        auto *grid = new QGridLayout;
        grid->setSpacing(6);
        for (int i = 0; i < group.size(); ++i) {
            const QString path = m_photos.at(group.at(i)).path;
            auto *button = new QToolButton(box);
            button->setAutoRaise(true);
            button->setIconSize(QSize(thumbSize, thumbSize));
            button->setProperty("best", group.at(i) == best);
            const QSize size = m_photos.at(group.at(i)).size;
            button->setText(size.isValid() ? i18nc("width × height of a photo", "%1 × %2", size.width(), size.height()) : QString());
            button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            QFont small = button->font();
            small.setPointSizeF(small.pointSizeF() * 0.8);
            button->setFont(small);
            button->setToolTip(QFileInfo(path).fileName() + (group.at(i) == best ? QLatin1Char('\n') + i18n("The sharpest") : QString()));
            connect(button, &QToolButton::clicked, this, [this, path]() {
                Q_EMIT showRequested(path);
            });
            grid->addWidget(button, i / columns, i % columns);
            m_buttons.insert(path, button);
        }
        grid->setColumnStretch(columns, 1);
        column->addLayout(grid);
        m_groupsLayout->addWidget(box);
    }
    updateMarks();
    if (tracing() && !m_groups.isEmpty()) {
        QTimer::singleShot(300, this, [this]() {
            if (!m_active)
                return;
            QStringList keeps;
            for (int g = 0; g < m_groups.size(); ++g) {
                if (auto *keep = m_groupsBox->findChild<QPushButton *>(QStringLiteral("similarKeep%1").arg(g))) {
                    const QPoint at = keep->mapToGlobal(keep->rect().center());
                    keeps << QStringLiteral("%1,%2").arg(at.x()).arg(at.y());
                }
            }
            const QPoint all = m_keepAll->mapToGlobal(m_keepAll->rect().center());
            const QPoint trash = m_trashButton->mapToGlobal(m_trashButton->rect().center());
            qInfo("ui: similar geometry keep=%s all=%d,%d trash=%d,%d", qPrintable(keeps.join(QLatin1Char(' '))), all.x(), all.y(), trash.x(), trash.y());
        });
    }
}

void PaneroSimilarMode::keepBest(const QVector<QVector<int>> &groups)
{
    QStringList mark;
    QStringList unmark; // the best, and what belongs to it: its RAW file, its edited copy
    QStringList best;
    for (const QVector<int> &group : groups) {
        const QStringList others = PaneroImageSimilar::others(m_photos, group);
        mark += others;
        for (int index : group) {
            const QString path = m_photos.at(index).path;
            if (!others.contains(path))
                unmark.append(path);
        }
        best.append(QFileInfo(m_photos.at(PaneroImageSimilar::best(m_photos, group)).path).fileName());
    }
    if (tracing())
        qInfo("ui: similar keep best %s marks=%d", qPrintable(best.join(QLatin1Char(','))), int(mark.size()));
    Q_EMIT markRequested(mark, unmark);
}

QStringList PaneroSimilarMode::markedHere() const
{
    QStringList result;
    for (const QVector<int> &group : m_groups) {
        for (int index : group) {
            if (m_marks.contains(m_photos.at(index).path))
                result.append(m_photos.at(index).path);
        }
    }
    return result;
}

void PaneroSimilarMode::setMarks(const QSet<QString> &marks)
{
    m_marks = marks;
    updateMarks();
}

void PaneroSimilarMode::updateMarks()
{
    const QColor accent = m_window->palette().color(QPalette::Highlight);
    const qreal ratio = m_window->devicePixelRatioF();
    for (auto it = m_buttons.cbegin(); it != m_buttons.cend(); ++it) {
        const bool marked = m_marks.contains(it.key());
        it.value()->setIcon(thumbnailIcon(m_thumbnails.value(it.key()), it.value()->property("best").toBool(), marked, accent, ratio));
        it.value()->setAccessibleName(QFileInfo(it.key()).fileName() + (marked ? QLatin1Char(' ') + i18n("(marked)") : QString()));
    }
    const int count = int(markedHere().size());
    m_trash->setText(count > 0 ? PANERO_TEXT(i18np("Move %1 to Trash", "Move %1 to Trash", count), i18np("Move %1 to Recycle Bin", "Move %1 to Recycle Bin", count)) : PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")));
    m_trash->setEnabled(count > 0);
}

void PaneroSimilarMode::removePhotos(const QStringList &paths)
{
    if (paths.isEmpty() || m_photos.isEmpty())
        return;
    const QSet<QString> gone(paths.cbegin(), paths.cend());
    QVector<PaneroImageSimilar::Photo> kept;
    for (const PaneroImageSimilar::Photo &photo : qAsConst(m_photos)) {
        if (!gone.contains(photo.path))
            kept.append(photo);
    }
    m_photos = kept;
    m_groups = PaneroImageSimilar::groups(m_photos);
    fill();
    if (tracing())
        qInfo("ui: similar regrouped groups=%d read=%d", int(m_groups.size()), int(m_photos.size()));
}
