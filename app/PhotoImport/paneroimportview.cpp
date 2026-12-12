/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimportview.h"
#include "paneroimportrun.h"

#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/panerotoolchrome.h"

#include <KConfigGroup>
#include <KFileItem>
#include <KIO/PreviewJob>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListView>
#include <QLocale>
#include <QMainWindow>
#include <QMimeDatabase>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

const int IndexRole = Qt::UserRole + 1;
const int thumbSize = 112;

KConfigGroup settings()
{
    return KConfigGroup(KSharedConfig::openConfig(), "Photo Import");
}

QString homeShort(const QString &path)
{
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + QLatin1Char('/')))
        return QLatin1Char('~') + path.mid(home.size());
    return path;
}

/// @p pixmap in the middle of a square of the thumbnail size, so every
/// item has the same layout (the names stay under the pictures); dimmed for
/// what was imported before.
QIcon squareIcon(const QPixmap &pixmap, bool dim, qreal ratio)
{
    QPixmap result(QSize(thumbSize, thumbSize) * ratio);
    result.setDevicePixelRatio(ratio);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (dim)
        painter.setOpacity(0.4);
    QSizeF size = QSizeF(pixmap.size()) / pixmap.devicePixelRatio();
    if (size.width() > thumbSize || size.height() > thumbSize)
        size.scale(thumbSize, thumbSize, Qt::KeepAspectRatio);
    const QRectF target(QPointF((thumbSize - size.width()) / 2, (thumbSize - size.height()) / 2), size);
    painter.drawPixmap(target, pixmap, QRectF(pixmap.rect()));
    painter.end();
    return QIcon(result);
}
}

PaneroImportView::PaneroImportView(const QUrl &device, QWidget *parent)
    : QWidget(parent)
    , m_device(device)
    , m_deviceName(PaneroImportRules::deviceName(device))
{
    setObjectName(QStringLiteral("photoImportView"));
    m_destinationRoot = settings().readEntry("Destination", QString());

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(8, 6, 8, 8);
    column->setSpacing(6);

    // Close · Import from X · selection · Import N
    auto *bar = new QHBoxLayout;
    auto *close = new QToolButton(this);
    close->setObjectName(QStringLiteral("importClose"));
    close->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
    close->setAutoRaise(true);
    close->setToolTip(i18nc("@info:tooltip", "Close Import (Esc)"));
    connect(close, &QToolButton::clicked, this, &PaneroImportView::closeRequested);
    bar->addWidget(close);
    m_title = new QLabel(i18nc("@title Import from vivo V2515", "Import from %1", m_deviceName), this);
    QFont bold = m_title->font();
    bold.setBold(true);
    m_title->setFont(bold);
    bar->addWidget(m_title);
    bar->addStretch();
    auto *selectNew = new QPushButton(i18nc("@action:button tick the new items", "New"), this);
    selectNew->setObjectName(QStringLiteral("importSelectNew"));
    selectNew->setToolTip(i18nc("@info:tooltip", "Tick the photos and videos that were not imported before"));
    paneroFlatTextButton(selectNew);
    connect(selectNew, &QPushButton::clicked, this, &PaneroImportView::selectNew);
    auto *selectAll = new QPushButton(i18nc("@action:button tick all items", "All"), this);
    selectAll->setObjectName(QStringLiteral("importSelectAll"));
    paneroFlatTextButton(selectAll);
    connect(selectAll, &QPushButton::clicked, this, [this]() {
        this->selectAll(true);
    });
    auto *selectNone = new QPushButton(i18nc("@action:button tick no item", "None"), this);
    paneroFlatTextButton(selectNone);
    connect(selectNone, &QPushButton::clicked, this, [this]() {
        this->selectAll(false);
    });
    bar->addWidget(new QLabel(i18nc("@label tick: New, All, None", "Tick:"), this));
    bar->addWidget(selectNew);
    bar->addWidget(selectAll);
    bar->addWidget(selectNone);
    bar->addSpacing(12);
    m_selection = new QLabel(this);
    m_selection->setObjectName(QStringLiteral("importSelection"));
    bar->addWidget(m_selection);
    bar->addSpacing(8);
    m_import = new QAction(i18nc("@action:button", "Import"), this);
    connect(m_import, &QAction::triggered, this, &PaneroImportView::startImport);
    m_importButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, this);
    m_importButton->setObjectName(QStringLiteral("importStart"));
    m_importButton->setDefaultAction(m_import);
    m_importButton->applyStyle(Qt::ToolButtonTextOnly); // as a mode bar's main command
    bar->addWidget(m_importButton);
    column->addLayout(bar);

    m_notice = new PaneroPanelNotice(this);
    m_notice->setObjectName(QStringLiteral("importNotice"));
    column->addWidget(m_notice);

    // the photos, or why there are none
    m_pages = new QStackedWidget(this);
    m_status = new QLabel(m_pages);
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    m_status->setObjectName(QStringLiteral("importStatus"));
    m_pages->addWidget(m_status);
    m_list = new QListView(m_pages);
    m_list->setObjectName(QStringLiteral("importList"));
    m_list->setViewMode(QListView::IconMode);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setUniformItemSizes(true);
    m_list->setIconSize(QSize(thumbSize, thumbSize));
    m_list->setGridSize(QSize(thumbSize + 40, thumbSize + 52));
    m_list->setWordWrap(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_model = new QStandardItemModel(this);
    m_list->setModel(m_model);
    m_pages->addWidget(m_list);
    column->addWidget(m_pages, 1);
    // a click ticks or unticks (the items are not "user checkable": the box is drawn, the click is ours)
    connect(m_list, &QListView::clicked, this, [this](const QModelIndex &index) {
        if (m_running)
            return;
        QStandardItem *item = m_model->itemFromIndex(index);
        if (item)
            item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
    });
    connect(m_model, &QStandardItemModel::itemChanged, this, &PaneroImportView::updateSelection);
    m_list->installEventFilter(this);
    m_list->viewport()->installEventFilter(this);
    setFocusProxy(m_list);

    // where they go
    auto *bottom = new QHBoxLayout;
    m_destination = new QLabel(this);
    m_destination->setObjectName(QStringLiteral("importDestination"));
    m_destination->setTextFormat(Qt::PlainText);
    bottom->addWidget(m_destination);
    m_change = new QPushButton(i18nc("@action:button the folder", "Change…"), this);
    m_change->setObjectName(QStringLiteral("importChange"));
    paneroFlatTextButton(m_change);
    connect(m_change, &QPushButton::clicked, this, &PaneroImportView::changeDestination);
    bottom->addWidget(m_change);
    bottom->addStretch();
    m_deleteAfter = new QCheckBox(i18nc("@option:check", "Delete from the device after importing"), this);
    m_deleteAfter->setObjectName(QStringLiteral("importDeleteAfter"));
    m_deleteAfter->setToolTip(i18nc("@info:tooltip", "After the copies are verified, Panero asks once before deleting them from the device."));
    bottom->addWidget(m_deleteAfter);
    column->addLayout(bottom);

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(150);
    connect(m_previewTimer, &QTimer::timeout, this, &PaneroImportView::requestPreviews);
    connect(m_list->verticalScrollBar(), &QScrollBar::valueChanged, m_previewTimer, QOverload<>::of(&QTimer::start));

    auto *escape = new QAction(this);
    escape->setShortcut(Qt::Key_Escape);
    escape->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QAction::triggered, this, &PaneroImportView::closeRequested);
    addAction(escape);

    updateDestination();
}

PaneroImportView::~PaneroImportView()
{
    if (m_previews)
        m_previews->kill(KJob::Quietly);
}

QString PaneroImportView::destination() const
{
    return m_destinationRoot.isEmpty() ? PaneroImportScan::defaultDestination() : m_destinationRoot;
}

void PaneroImportView::rescan()
{
    delete m_scan;
    m_items.clear();
    m_model->clear();
    m_previewAsked.clear();
    m_previewOf.clear();
    if (m_previews)
        m_previews->kill(KJob::Quietly);
    m_status->setText(i18nc("@info", "Looking for photos and videos on %1…", m_deviceName));
    m_pages->setCurrentWidget(m_status);
    updateSelection();
    m_scan = new PaneroImportScan(m_device, destination(), this);
    connect(m_scan, &PaneroImportScan::finished, this, [this]() {
        scanned(m_scan);
    });
    m_scan->start();
}

void PaneroImportView::useScan(const PaneroImportScan *scan)
{
    if (!scan || !scan->isFinished() || scan->device() != m_device) {
        rescan();
        return;
    }
    scanned(scan);
}

void PaneroImportView::scanned(const PaneroImportScan *scan)
{
    m_items = scan->items();
    if (tracing())
        qInfo("ui: import view items=%d", int(m_items.size()));
    if (m_items.isEmpty()) {
        m_status->setText(scan->hasCameraFolder()
                              ? i18nc("@info", "There are no photos or videos in the camera folder (DCIM) of %1.", m_deviceName)
                              : i18nc("@info", "%1 has no camera folder (DCIM).", m_deviceName));
        m_status->setText(m_status->text() + QStringLiteral("\n\n")
                          + i18nc("@info", "Photos kept only in a cloud (Google Photos, iCloud) are not on the device; a phone may also "
                                           "need to be unlocked and set to transfer files."));
        m_pages->setCurrentWidget(m_status);
        updateSelection();
        return;
    }
    fill();
    m_pages->setCurrentWidget(m_list);
    m_list->setFocus();
    m_previewTimer->start();
    if (tracing()) {
        QTimer::singleShot(300, this, [this]() {
            const auto centre = [](const QWidget *widget) {
                return widget->mapToGlobal(widget->rect().center());
            };
            const QPoint start = centre(m_importButton);
            const QPoint remove = m_deleteAfter->mapToGlobal(QPoint(10, m_deleteAfter->height() / 2));
            const QPoint all = centre(findChild<QPushButton *>(QStringLiteral("importSelectAll")));
            qInfo("ui: import view geometry start=%d,%d delete=%d,%d all=%d,%d", start.x(), start.y(), remove.x(), remove.y(), all.x(), all.y());
        });
    }
}

void PaneroImportView::fill()
{
    m_model->clear();
    const QLocale locale;
    const qreal ratio = devicePixelRatioF();
    const QPixmap photoPixmap = QIcon::fromTheme(QStringLiteral("image-x-generic")).pixmap(64);
    const QPixmap videoPixmap = QIcon::fromTheme(QStringLiteral("video-x-generic")).pixmap(64);
    const QColor dim = palette().color(QPalette::Disabled, QPalette::Text);
    QList<QStandardItem *> rows;
    rows.reserve(m_items.size());
    for (int i = 0; i < m_items.size(); ++i) {
        const PaneroImportItem &entry = m_items.at(i);
        const QString when = entry.modified.isValid() ? locale.toString(entry.modified, QLocale::ShortFormat) : QString();
        auto *item = new QStandardItem(squareIcon(entry.kind == PaneroImportRules::Kind::Video ? videoPixmap : photoPixmap, entry.imported, ratio),
                                       entry.name + QLatin1Char('\n') + (entry.imported ? i18nc("@info already imported", "Imported") : when));
        item->setData(i, IndexRole);
        item->setToolTip(entry.name + QLatin1Char('\n') + when + QLatin1Char('\n') + locale.formattedDataSize(entry.size, 1, QLocale::DataSizeTraditionalFormat));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        item->setCheckState(entry.imported ? Qt::Unchecked : Qt::Checked);
        if (entry.imported)
            item->setForeground(dim);
        rows.append(item);
    }
    m_model->invisibleRootItem()->appendRows(rows);
    updateSelection();
}

void PaneroImportView::updateSelection()
{
    int ticked = 0;
    qint64 bytes = 0;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem *item = m_model->item(row);
        if (item->checkState() == Qt::Checked) {
            ++ticked;
            bytes += m_items.value(item->data(IndexRole).toInt()).size;
        }
    }
    m_selection->setText(m_items.isEmpty() ? QString()
                                           : i18nc("@info 12 of 30 ticked · 48 MB", "%1 of %2 ticked · %3", ticked, m_items.size(),
                                                   QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat)));
    m_import->setText(ticked > 0 ? i18ncp("@action:button", "Import %1", "Import %1", ticked) : i18nc("@action:button", "Import"));
    m_import->setEnabled(ticked > 0 && !m_running);
    m_importButton->updateGeometry();
}

void PaneroImportView::selectNew()
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        QStandardItem *item = m_model->item(row);
        const bool imported = m_items.value(item->data(IndexRole).toInt()).imported;
        item->setCheckState(imported ? Qt::Unchecked : Qt::Checked);
    }
}

void PaneroImportView::selectAll(bool on)
{
    m_model->blockSignals(true);
    for (int row = 0; row < m_model->rowCount(); ++row)
        m_model->item(row)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    m_model->blockSignals(false);
    m_list->viewport()->update();
    updateSelection();
}

void PaneroImportView::updateDestination()
{
    m_destination->setText(i18nc("@info ~/Pictures/YYYY-MM", "Into %1, a folder for each month (YYYY-MM) of the date taken",
                                 homeShort(destination()) + QStringLiteral("/YYYY-MM")));
    m_destination->setToolTip(destination());
}

void PaneroImportView::changeDestination()
{
    auto *window = qobject_cast<QMainWindow *>(this->window());
    if (!window)
        return;
    PaneroFileChooser::Request request;
    request.kind = PaneroFileChooser::Kind::Folder;
    request.title = i18nc("@title", "Import Into");
    request.action = i18nc("@action:button", "Choose");
    request.startFolder = destination();
    request.settingsGroup = QStringLiteral("Photo Import");
    QPointer<PaneroImportView> self(this);
    PaneroFileChooser::choose(window, request, [self](const QStringList &paths) {
        if (!self || paths.isEmpty())
            return;
        const QString chosen = QDir::cleanPath(paths.first());
        self->m_destinationRoot = chosen == QDir::cleanPath(PaneroImportScan::defaultDestination()) ? QString() : chosen;
        KConfigGroup group = settings();
        group.writeEntry("Destination", self->m_destinationRoot);
        group.sync();
        if (tracing())
            qInfo("ui: import destination %s", qPrintable(QDir(self->destination()).dirName()));
        self->updateDestination();
        self->rescan(); // what counts as imported depends on the folder
    });
}

void PaneroImportView::startImport()
{
    if (m_running)
        return;
    QVector<PaneroImportItem> chosen;
    QVector<int> indexes;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem *item = m_model->item(row);
        if (item->checkState() != Qt::Checked)
            continue;
        const int index = item->data(IndexRole).toInt();
        chosen.append(m_items.at(index));
        indexes.append(index);
    }
    if (chosen.isEmpty())
        return;
    const QString into = destination();
    if (!QFileInfo(into).isDir() && !QDir().mkpath(into)) {
        m_notice->setType(PaneroPanelNotice::Error);
        m_notice->setText(i18n("The folder %1 could not be made.", into));
        m_notice->clearActions();
        m_notice->show();
        return;
    }
    m_running = true;
    // the Import button is disabled while it runs: the keys stay in the view, not in the next widget of the panel
    m_list->setFocus();
    updateSelection();
    m_change->setEnabled(false);
    m_deleteAfter->setEnabled(false);
    m_notice->setType(PaneroPanelNotice::Information);
    m_notice->setText(i18nc("@info", "Importing… The progress is shown in Activity."));
    m_notice->clearActions();
    m_notice->show();
    QPointer<PaneroImportView> self(this);
    PaneroImportRun::start(this, chosen, into, m_deviceName, m_deleteAfter->isChecked(), [self, indexes](const PaneroImportRun::Result &result) {
        if (!self)
            return;
        QVector<int> copied;
        for (int position : result.copied)
            copied.append(indexes.value(position));
        self->imported(copied, result.deleted, int(result.written.size()), result.cancelled, result.written.value(0));
    });
}

void PaneroImportView::imported(const QVector<int> &copied, int deleted, int written, bool cancelled, const QString &firstFile)
{
    m_running = false;
    m_change->setEnabled(true);
    m_deleteAfter->setEnabled(true);
    m_deleteAfter->setChecked(false);
    QString text = written == 0 ? i18nc("@info", "Nothing was imported.")
                                : i18ncp("@info", "%1 file imported into %2.", "%1 files imported into %2.", written, QDir(destination()).dirName());
    if (cancelled)
        text = i18nc("@info", "Stopped.") + QLatin1Char(' ') + text;
    if (deleted > 0)
        text += QLatin1Char(' ') + i18ncp("@info", "%1 deleted from the device.", "%1 deleted from the device.", deleted);
    m_notice->setType(written == 0 ? PaneroPanelNotice::Warning : PaneroPanelNotice::Positive);
    m_notice->setText(text);
    m_notice->clearActions();
    if (written > 0) {
        const QUrl folder = QUrl::fromLocalFile(QFileInfo(firstFile).absolutePath());
        QPushButton *show = m_notice->addButton(i18nc("@action:button show the imported files", "Show"), [this, folder]() {
            Q_EMIT showFolder(folder);
        });
        show->setObjectName(QStringLiteral("importShow"));
        if (tracing()) {
            QTimer::singleShot(300, show, [show]() {
                const QPoint at = show->mapToGlobal(show->rect().center());
                qInfo("ui: import result show=%d,%d", at.x(), at.y());
            });
        }
    }
    m_notice->show();
    if (deleted > 0) {
        rescan(); // the device changed
        return;
    }
    const QColor dim = palette().color(QPalette::Disabled, QPalette::Text);
    m_model->blockSignals(true);
    for (int index : copied) {
        if (index < 0 || index >= m_items.size())
            continue;
        m_items[index].imported = true;
        for (int row = 0; row < m_model->rowCount(); ++row) {
            QStandardItem *item = m_model->item(row);
            if (item->data(IndexRole).toInt() != index)
                continue;
            item->setCheckState(Qt::Unchecked);
            item->setForeground(dim);
            const QPixmap picture = m_previewOf.contains(index)
                ? m_previewOf.value(index)
                : QIcon::fromTheme(QLatin1String(m_items.at(index).kind == PaneroImportRules::Kind::Video ? "video-x-generic" : "image-x-generic")).pixmap(64);
            item->setIcon(squareIcon(picture, true, devicePixelRatioF()));
            item->setText(m_items.at(index).name + QLatin1Char('\n') + i18nc("@info already imported", "Imported"));
            break;
        }
    }
    m_model->blockSignals(false);
    m_list->viewport()->update();
    updateSelection();
}

void PaneroImportView::requestPreviews()
{
    if (m_previews || !m_list->isVisible() || m_model->rowCount() == 0)
        return;
    const QRect visible = m_list->viewport()->rect();
    QMimeDatabase mimes;
    KFileItemList batch;
    for (int row = 0; row < m_model->rowCount() && batch.size() < 48; ++row) {
        const QModelIndex index = m_model->index(row, 0);
        if (!m_list->visualRect(index).intersects(visible))
            continue;
        const int item = index.data(IndexRole).toInt();
        if (m_previewAsked.contains(item))
            continue;
        m_previewAsked.insert(item);
        const PaneroImportItem &entry = m_items.at(item);
        batch.append(KFileItem(entry.url, mimes.mimeTypeForFile(entry.name, QMimeDatabase::MatchExtension).name()));
    }
    if (batch.isEmpty())
        return;
    const QStringList plugins = KIO::PreviewJob::defaultPlugins();
    auto *job = KIO::filePreview(batch, QSize(thumbSize, thumbSize), &plugins);
    job->setScaleType(KIO::PreviewJob::ScaledAndCached);
    m_previews = job;
    connect(job, &KIO::PreviewJob::gotPreview, this, &PaneroImportView::gotPreview);
    connect(job, &KJob::result, this, [this]() {
        // more may have scrolled into view meanwhile
        m_previewTimer->start();
    });
}

void PaneroImportView::gotPreview(const KFileItem &item, const QPixmap &preview)
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        QStandardItem *entry = m_model->item(row);
        const int index = entry->data(IndexRole).toInt();
        if (m_items.at(index).url != item.url())
            continue;
        m_model->blockSignals(true);
        m_previewOf.insert(index, preview);
        entry->setIcon(squareIcon(preview, m_items.at(index).imported, devicePixelRatioF()));
        m_model->blockSignals(false);
        m_list->update(entry->index());
        return;
    }
}

bool PaneroImportView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_list->viewport() && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        m_previewTimer->start();
    if (watched == m_list && event->type() == QEvent::KeyPress && !m_running) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Space) {
            // Space ticks or unticks the selected ones, as the first of them is
            const QModelIndexList selected = m_list->selectionModel()->selectedIndexes();
            if (selected.isEmpty())
                return false;
            const bool on = m_model->itemFromIndex(selected.first())->checkState() != Qt::Checked;
            for (const QModelIndex &index : selected)
                m_model->itemFromIndex(index)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
