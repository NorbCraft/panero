/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfpagesmode.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolicons.h"
#include "../Tools/panerotoolhost.h"

#include <KIO/CopyJob>
#include <KIO/FileCopyJob>
#include <KIO/ListJob>
#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QDataStream>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMainWindow>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTemporaryFile>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <memory>

namespace
{
constexpr int NumberHeight = 20;
constexpr int Padding = 10;
const char PagesMime[] = "application/x-panero-pdf-pages";

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// A page picture with its number below; selected pages have an accent ring.
class GridDelegate : public QStyledItemDelegate
{
public:
    GridDelegate(int side, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_side(side)
    {
    }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(m_side + 2 * Padding, m_side + NumberHeight + 2 * Padding);
    }
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect cell = option.rect;
        const QPixmap picture = index.data(Qt::DecorationRole).value<QPixmap>();
        QSize size = picture.isNull() ? index.data(Qt::UserRole).toSize() : picture.size() / picture.devicePixelRatio();
        if (size.isEmpty())
            size = QSize(m_side * 3 / 4, m_side);
        const QRect page(QPoint(cell.left() + (cell.width() - size.width()) / 2, cell.top() + Padding + (m_side - size.height()) / 2), size);
        const bool selected = option.state & QStyle::State_Selected;
        if (selected) {
            QColor tint = option.palette.color(QPalette::Highlight);
            tint.setAlpha(36);
            painter->setPen(Qt::NoPen);
            painter->setBrush(tint);
            painter->drawRoundedRect(QRectF(cell).adjusted(2, 2, -2, -2), 8, 8);
            painter->setPen(QPen(option.palette.color(QPalette::Highlight), 3));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(page).adjusted(-3.5, -3.5, 3.5, 3.5), 4, 4);
        }
        painter->fillRect(page.adjusted(1, 1, 1, 1), QColor(0, 0, 0, 40));
        if (picture.isNull())
            painter->fillRect(page, Qt::white);
        else
            painter->drawPixmap(page, picture);
        painter->setPen(QColor(0, 0, 0, 60));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(QRectF(page).adjusted(-0.5, -0.5, 0.5, 0.5));
        QFont font = option.font;
        font.setBold(selected);
        painter->setFont(font);
        painter->setPen(option.palette.color(selected ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
        painter->drawText(QRect(cell.left(), cell.top() + Padding + m_side + 3, cell.width(), NumberHeight), Qt::AlignCenter,
                          index.data(Qt::DisplayRole).toString());
        painter->restore();
    }

private:
    int m_side;
};

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

/// The Trash's newest item that came from @p path (its original place and
/// deletion time are the trash worker's extra fields, as the Trash view shows).
void findInTrash(const QString &path, const std::function<void(const QUrl &)> &done)
{
    auto *list = KIO::listDir(QUrl(QStringLiteral("trash:/")), KIO::HideProgressInfo, false);
    auto best = std::make_shared<QPair<QString, QUrl>>(); // deletion time, item
    QObject::connect(list, &KIO::ListJob::entries, list, [path, best](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            if (entry.stringValue(KIO::UDSEntry::UDS_EXTRA) != path)
                continue;
            const QString deleted = entry.stringValue(KIO::UDSEntry::UDS_EXTRA + 1);
            if (!best->second.isValid() || deleted >= best->first) {
                QUrl url(QStringLiteral("trash:/"));
                url.setPath(QLatin1Char('/') + entry.stringValue(KIO::UDSEntry::UDS_NAME));
                *best = qMakePair(deleted, url);
            }
        }
    });
    QObject::connect(list, &KJob::result, qApp, [best, done](KJob *) {
        done(best->second);
    });
}
}

// ---- the model ------------------------------------------------------------------

PaneroPdfPagesModel::PaneroPdfPagesModel(const PaneroPdfPageEdit *edit, int side, QObject *parent)
    : QAbstractListModel(parent)
    , m_edit(edit)
    , m_side(side)
{
}

void PaneroPdfPagesModel::setDocument(int source, const std::shared_ptr<PaneroPdfDocument> &document)
{
    if (source >= m_documents.size())
        m_documents.resize(source + 1);
    m_documents[source] = document;
}

void PaneroPdfPagesModel::clear()
{
    beginResetModel();
    m_documents.clear();
    m_pictures.clear();
    m_queue.clear();
    m_running.clear();
    ++m_generation;
    endResetModel();
}

void PaneroPdfPagesModel::reload()
{
    beginResetModel();
    endResetModel();
}

int PaneroPdfPagesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_edit->count();
}

QVariant PaneroPdfPagesModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_edit->count())
        return QVariant();
    const PaneroPdfPageEdit::Page page = m_edit->pages().at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return QString::number(index.row() + 1);
    case Qt::ToolTipRole:
        return page.source == 0 ? i18n("Page %1 of this PDF", page.page + 1)
                                : i18n("Page %1 of “%2”, inserted", page.page + 1, fileName(m_edit->source(page.source)));
    case Qt::DecorationRole: {
        const auto picture = m_pictures.constFind(key(page.source, page.page));
        if (picture == m_pictures.constEnd()) {
            request(key(page.source, page.page));
            return QVariant();
        }
        QImage turned = page.turns ? picture->transformed(QTransform().rotate(90 * page.turns)) : *picture;
        QPixmap pixmap = QPixmap::fromImage(turned);
        pixmap.setDevicePixelRatio(picture->devicePixelRatio());
        return pixmap;
    }
    case Qt::UserRole: {
        // the page's shape before its picture exists
        const std::shared_ptr<PaneroPdfDocument> document = m_documents.value(page.source);
        QSizeF size = document ? document->pageSize(page.page) : QSizeF();
        if (size.isEmpty())
            return QVariant();
        if (page.turns % 2)
            size.transpose();
        const qreal scale = m_side / qMax(size.width(), size.height());
        return QSize(qRound(size.width() * scale), qRound(size.height() * scale));
    }
    default:
        return QVariant();
    }
}

void PaneroPdfPagesModel::request(quint64 wanted) const
{
    if (m_running.contains(wanted))
        return;
    m_queue.removeAll(wanted);
    m_queue.append(wanted); // the most recent request goes first
    startNext();
}

void PaneroPdfPagesModel::startNext() const
{
    while (m_running.size() < 2 && !m_queue.isEmpty()) {
        const quint64 wanted = m_queue.takeLast();
        if (m_pictures.contains(wanted))
            continue;
        const int source = int(wanted >> 32);
        const int page = int(wanted & 0xffffffffu);
        const std::shared_ptr<PaneroPdfDocument> document = m_documents.value(source);
        if (!document)
            continue;
        m_running.insert(wanted);
        const qreal ratio = qApp->devicePixelRatio();
        const int side = qRound(m_side * ratio);
        const quint64 generation = m_generation;
        auto *self = const_cast<PaneroPdfPagesModel *>(this);
        auto *watcher = new QFutureWatcher<QImage>(self);
        connect(watcher, &QFutureWatcher<QImage>::finished, self, [self, watcher, wanted, ratio, generation]() {
            watcher->deleteLater();
            if (generation != self->m_generation)
                return;
            self->m_running.remove(wanted);
            QImage picture = watcher->result();
            picture.setDevicePixelRatio(ratio);
            self->m_pictures.insert(wanted, picture);
            // every place this page stands (it can stand twice)
            const auto &pages = self->m_edit->pages();
            for (int row = 0; row < pages.size(); ++row) {
                if (key(pages[row].source, pages[row].page) == wanted) {
                    const QModelIndex index = self->index(row, 0);
                    Q_EMIT self->dataChanged(index, index, {Qt::DecorationRole});
                }
            }
            self->startNext();
        });
        watcher->setFuture(QtConcurrent::run([document, page, side]() {
            return document->thumbnail(page, side);
        }));
    }
    while (m_queue.size() > 48)
        m_queue.removeFirst();
}

Qt::ItemFlags PaneroPdfPagesModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::ItemIsDropEnabled;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

Qt::DropActions PaneroPdfPagesModel::supportedDropActions() const
{
    return Qt::MoveAction | Qt::CopyAction;
}

Qt::DropActions PaneroPdfPagesModel::supportedDragActions() const
{
    return Qt::MoveAction;
}

QStringList PaneroPdfPagesModel::mimeTypes() const
{
    return {QString::fromLatin1(PagesMime), QStringLiteral("text/uri-list")};
}

QMimeData *PaneroPdfPagesModel::mimeData(const QModelIndexList &indexes) const
{
    QByteArray encoded;
    QDataStream stream(&encoded, QIODevice::WriteOnly);
    QList<int> rows;
    for (const QModelIndex &index : indexes)
        rows.append(index.row());
    stream << rows;
    auto *data = new QMimeData;
    data->setData(QString::fromLatin1(PagesMime), encoded);
    return data;
}

bool PaneroPdfPagesModel::canDropMimeData(const QMimeData *data, Qt::DropAction, int, int, const QModelIndex &) const
{
    if (data->hasFormat(QString::fromLatin1(PagesMime)))
        return true;
    for (const QUrl &url : data->urls()) {
        if (url.isLocalFile() && url.toLocalFile().endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

bool PaneroPdfPagesModel::dropMimeData(const QMimeData *data, Qt::DropAction, int row, int, const QModelIndex &parent)
{
    // A drop on a page puts the pages before it; below the last, at the end.
    int before = row;
    if (before < 0)
        before = parent.isValid() ? parent.row() : m_edit->count();
    if (data->hasFormat(QString::fromLatin1(PagesMime))) {
        QList<int> rows;
        QDataStream stream(data->data(QString::fromLatin1(PagesMime)));
        stream >> rows;
        // after the view has finished the drop; false: the view removes nothing itself
        QTimer::singleShot(0, this, [this, rows, before]() {
            Q_EMIT moveRequested(rows, before);
        });
        return false;
    }
    QStringList paths;
    for (const QUrl &url : data->urls()) {
        if (url.isLocalFile() && url.toLocalFile().endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive))
            paths.append(url.toLocalFile());
    }
    if (paths.isEmpty())
        return false;
    QTimer::singleShot(0, this, [this, paths, before]() {
        Q_EMIT filesDropped(paths, before);
    });
    return true;
}

// ---- the mode ---------------------------------------------------------------------

PaneroPdfPagesMode::PaneroPdfPagesMode(QMainWindow *window, PaneroToolHost *host)
    : QObject(window)
    , m_window(window)
    , m_host(host)
{
    m_grid = new QListView;
    m_grid->setObjectName(QStringLiteral("pdfPagesGrid"));
    m_model = new PaneroPdfPagesModel(&m_edit, 190, this);
    m_grid->setModel(m_model);
    m_grid->setItemDelegate(new GridDelegate(m_model->side(), m_grid));
    // A grid that is a list (rows that wrap): dragging moves pages through
    // the model, with the drop place drawn between pages.
    m_grid->setViewMode(QListView::ListMode);
    m_grid->setFlow(QListView::LeftToRight);
    m_grid->setWrapping(true);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setUniformItemSizes(true);
    m_grid->setSpacing(6);
    m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_grid->setDragDropMode(QAbstractItemView::DragDrop);
    m_grid->setDefaultDropAction(Qt::MoveAction);
    m_grid->setDragDropOverwriteMode(false);
    m_grid->setDropIndicatorShown(true);
    m_grid->setFrameShape(QFrame::NoFrame);
    m_grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_grid->setAccessibleName(i18n("Pages"));
    paneroThinScrollBars(m_grid);
    connect(m_model, &PaneroPdfPagesModel::moveRequested, this, &PaneroPdfPagesMode::moveTo);
    connect(m_model, &PaneroPdfPagesModel::filesDropped, this, &PaneroPdfPagesMode::insertFiles);
    buildBar(window);
}

PaneroPdfPagesMode::~PaneroPdfPagesMode()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(2000);
    }
}

void PaneroPdfPagesMode::trace(const QString &text) const
{
    if (tracing())
        qInfo("ui: pdf pages %s", qPrintable(text));
}

void PaneroPdfPagesMode::buildBar(QMainWindow *window)
{
    // As the mockup "pages" of round 2: Undo, Redo · the page commands · Cancel, Save.
    m_bar = new PaneroModeBar(i18n("Pages"), QStringLiteral("pdfPagesBar"), window);
    const auto make = [this, window](const char *icon, const QString &text, const QKeySequence &key) {
        auto *action = new QAction(PaneroToolIcons::icon(QString::fromLatin1(icon)), text, this);
        if (!key.isEmpty()) {
            action->setShortcut(key);
            action->setToolTip(QStringLiteral("%1 (%2)").arg(text, key.toString(QKeySequence::NativeText)));
            action->setEnabled(false);
            window->addAction(action);
            m_keys.append(action);
        }
        return action;
    };
    m_undo = make("edit-undo", i18n("Undo"), QKeySequence::Undo);
    m_redo = make("edit-redo", i18n("Redo"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
    m_bar->addButton(m_undo);
    m_bar->addButton(m_redo);
    m_bar->addStretch();
    m_rotateLeft = make("object-rotate-left", i18n("Rotate Left"), QKeySequence(Qt::CTRL | Qt::Key_L));
    m_rotateRight = make("object-rotate-right", i18n("Rotate Right"), QKeySequence(Qt::CTRL | Qt::Key_R));
    m_delete = make("user-trash", i18n("Delete"), QKeySequence(Qt::Key_Delete));
    m_delete->setToolTip(i18n("Take the selected pages out (Delete); nothing is written before Save"));
    m_insert = make("document-import", i18n("Insert…"), QKeySequence(Qt::CTRL | Qt::Key_I));
    m_insert->setToolTip(i18n("Put the pages of other PDFs after the selected pages (Ctrl+I); you can also drop PDFs on the pages"));
    for (QAction *action : {m_rotateLeft, m_rotateRight, m_delete, m_insert})
        m_bar->addButton(action, Qt::ToolButtonTextBesideIcon);
    m_bar->addStretch();
    m_cancel = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    m_cancel->setToolTip(i18n("Leave Pages without saving (Esc)"));
    m_bar->addButton(m_cancel, Qt::ToolButtonTextBesideIcon);
    m_save = make("document-save", i18n("Save"), QKeySequence::Save);
    m_save->setToolTip(i18n("Write the pages into the file; the original goes to the Trash (Ctrl+S)"));
    m_bar->addPrimary(m_save);

    // moving with the keyboard: Alt+← and Alt+→ one place, Alt+Home and Alt+End to the ends
    const auto moveKey = [this, window](const QKeySequence &key, int step) {
        auto *action = new QAction(this);
        action->setShortcut(key);
        action->setEnabled(false);
        window->addAction(action);
        m_keys.append(action);
        connect(action, &QAction::triggered, this, [this, step]() {
            moveSelected(step);
        });
    };
    moveKey(QKeySequence(Qt::ALT | Qt::Key_Left), -1);
    moveKey(QKeySequence(Qt::ALT | Qt::Key_Right), 1);
    moveKey(QKeySequence(Qt::ALT | Qt::Key_Home), -100000);
    moveKey(QKeySequence(Qt::ALT | Qt::Key_End), 100000);
    auto *redo2 = new QAction(this);
    redo2->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Y));
    redo2->setEnabled(false);
    window->addAction(redo2);
    m_keys.append(redo2);
    connect(redo2, &QAction::triggered, m_redo, &QAction::trigger);

    connect(m_undo, &QAction::triggered, this, [this]() {
        m_edit.undo();
        trace(QStringLiteral("undo"));
        refresh();
    });
    connect(m_redo, &QAction::triggered, this, [this]() {
        m_edit.redo();
        trace(QStringLiteral("redo"));
        refresh();
    });
    connect(m_rotateLeft, &QAction::triggered, this, [this]() {
        rotate(-1);
    });
    connect(m_rotateRight, &QAction::triggered, this, [this]() {
        rotate(1);
    });
    connect(m_delete, &QAction::triggered, this, &PaneroPdfPagesMode::removeSelected);
    connect(m_insert, &QAction::triggered, this, &PaneroPdfPagesMode::chooseInsert);
    connect(m_cancel, &QAction::triggered, this, [this]() {
        if (confirmLeave())
            Q_EMIT leaveRequested();
    });
    connect(m_save, &QAction::triggered, this, &PaneroPdfPagesMode::save);
}

void PaneroPdfPagesMode::begin(const QString &path, const std::shared_ptr<PaneroPdfDocument> &document, int currentPage)
{
    m_path = path;
    m_currentPage = currentPage;
    m_original = PaneroSafeWriter::snapshot(path);
    m_edit.reset(path, document->pageCount());
    m_model->clear();
    m_model->setDocument(0, document);
    m_model->reload();
    m_active = true;
    m_bar->show();
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(true);
    refresh({currentPage});
    m_grid->scrollTo(m_model->index(currentPage, 0), QAbstractItemView::PositionAtCenter);
    m_grid->setFocus();
    connect(m_grid->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        refresh(QList<int>() << -1);
    }, Qt::UniqueConnection);
    trace(QStringLiteral("on pages=%1 current=%2").arg(m_edit.count()).arg(currentPage + 1));
    if (tracing()) {
        QTimer::singleShot(500, this, [this]() {
            if (!m_active || m_edit.count() == 0)
                return;
            const QRect first = m_grid->visualRect(m_model->index(0, 0));
            const QPoint centre = m_grid->viewport()->mapToGlobal(first.center());
            trace(QStringLiteral("geometry first=%1,%2 cell=%3,%4 columns=%5")
                      .arg(centre.x())
                      .arg(centre.y())
                      .arg(first.width() + 2 * m_grid->spacing())
                      .arg(first.height() + 2 * m_grid->spacing())
                      .arg(qMax(1, m_grid->viewport()->width() / (first.width() + 2 * m_grid->spacing()))));
        });
    }
}

void PaneroPdfPagesMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    m_bar->hide();
    for (QAction *action : qAsConst(m_keys))
        action->setEnabled(false);
    m_model->clear();
    trace(QStringLiteral("off"));
}

bool PaneroPdfPagesMode::confirmLeave()
{
    if (m_busy)
        return false;
    if (!m_edit.isChanged())
        return true;
    PaneroPopup popup(m_window, PaneroPopup::Warning, i18n("Leave Pages without saving?"),
                      i18n("The changes to the pages of “%1” are not saved.", fileName(m_path)));
    popup.addButton(i18n("Keep Changing"), QIcon(), 2, PaneroPopup::Cancel); // never 0: PaneroPopup takes 0 for no answer
    popup.addButton(i18n("Leave Without Saving"), QIcon(), 1, PaneroPopup::Primary);
    popup.setDefaultResult(2);
    return popup.run() == 1;
}

QList<int> PaneroPdfPagesMode::selectedRows() const
{
    QList<int> rows;
    for (const QModelIndex &index : m_grid->selectionModel()->selectedIndexes())
        rows.append(index.row());
    std::sort(rows.begin(), rows.end());
    return rows;
}

void PaneroPdfPagesMode::refresh(const QList<int> &select)
{
    // select: rows to select after the model was laid out again; {-1}: only the state changed
    const bool onlyState = select.size() == 1 && select.first() == -1;
    if (!onlyState) {
        const QList<int> keep = select.isEmpty() ? selectedRows() : select;
        const int current = m_grid->currentIndex().row();
        m_model->reload();
        QItemSelection selection;
        for (int row : keep) {
            const QModelIndex index = m_model->index(row, 0);
            if (index.isValid())
                selection.select(index, index);
        }
        m_grid->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        const int focus = keep.isEmpty() ? qMin(current, m_edit.count() - 1) : keep.last();
        if (focus >= 0)
            m_grid->selectionModel()->setCurrentIndex(m_model->index(focus, 0), QItemSelectionModel::NoUpdate);
    }
    const QList<int> rows = selectedRows();
    const bool idle = m_active && !m_busy;
    m_undo->setEnabled(idle && m_edit.canUndo());
    m_redo->setEnabled(idle && m_edit.canRedo());
    m_rotateLeft->setEnabled(idle && !rows.isEmpty());
    m_rotateRight->setEnabled(idle && !rows.isEmpty());
    m_delete->setEnabled(idle && !rows.isEmpty() && rows.size() < m_edit.count());
    m_insert->setEnabled(idle);
    m_cancel->setEnabled(!m_busy);
    m_save->setEnabled(idle && m_edit.isChanged());
    m_grid->setEnabled(!m_busy);
    QString facts = i18np("1 page", "%1 pages", m_edit.count());
    if (!rows.isEmpty())
        facts += QStringLiteral(" · ") + i18np("1 selected", "%1 selected", rows.size());
    facts += QStringLiteral(" · ") + (m_busy ? i18n("saving…") : i18n("drag to move them"));
    Q_EMIT factsChanged(facts);
    if (!onlyState)
        trace(QStringLiteral("state %1 selected=%2 changed=%3 undo=%4 redo=%5")
                  .arg(m_edit.qpdfArguments(QStringLiteral("out")).mid(1).join(QLatin1Char(' ')))
                  .arg(rows.size())
                  .arg(m_edit.isChanged() ? 1 : 0)
                  .arg(m_edit.canUndo() ? 1 : 0)
                  .arg(m_edit.canRedo() ? 1 : 0));
}

void PaneroPdfPagesMode::rotate(int quarterTurns)
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    m_edit.rotate(rows, quarterTurns);
    refresh(rows);
}

void PaneroPdfPagesMode::removeSelected()
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty() || !m_edit.remove(rows))
        return;
    // the page after the removed ones is selected next
    const int next = qMin(rows.first(), m_edit.count() - 1);
    refresh({next});
}

void PaneroPdfPagesMode::moveSelected(int step)
{
    const QList<int> rows = selectedRows();
    if (rows.isEmpty())
        return;
    int before = 0;
    if (step < -1)
        before = 0;
    else if (step > 1)
        before = m_edit.count();
    else if (step < 0)
        before = qMax(0, rows.first() - 1);
    else
        before = qMin(m_edit.count(), rows.last() + 2);
    moveTo(rows, before);
}

void PaneroPdfPagesMode::moveTo(const QList<int> &rows, int before)
{
    if (!m_active || m_busy)
        return;
    const QList<int> moved = m_edit.move(rows, before);
    refresh(moved);
    if (!moved.isEmpty())
        m_grid->scrollTo(m_model->index(moved.last(), 0));
}

void PaneroPdfPagesMode::insertFiles(const QStringList &paths, int before)
{
    if (!m_active || m_busy || paths.isEmpty())
        return;
    // Opened on a worker; the pages go in once all are read.
    struct Opened {
        QString path;
        std::shared_ptr<PaneroPdfDocument> document;
        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
    };
    auto *watcher = new QFutureWatcher<QVector<Opened>>(this);
    connect(watcher, &QFutureWatcher<QVector<Opened>>::finished, this, [this, watcher, before]() {
        const QVector<Opened> opened = watcher->result();
        watcher->deleteLater();
        if (!m_active)
            return;
        QStringList refused;
        int at = before;
        QList<int> inserted;
        for (const Opened &file : opened) {
            if (!file.document || file.status != PaneroPdfDocument::Status::Ok) {
                refused << fileName(file.path);
                continue;
            }
            const QList<int> rows = m_edit.insert(at, file.path, file.document->pageCount());
            m_model->setDocument(m_edit.sources().indexOf(file.path), file.document);
            inserted += rows;
            at += rows.size();
        }
        trace(QStringLiteral("inserted %1 pages").arg(inserted.size()));
        refresh(inserted);
        if (!inserted.isEmpty())
            m_grid->scrollTo(m_model->index(inserted.first(), 0));
        if (!refused.isEmpty()) {
            PaneroPopup popup(m_window, PaneroPopup::Warning, i18np("A file was not inserted", "%1 files were not inserted", refused.size()),
                              i18n("These files are protected with a password or are not readable PDFs: %1", refused.join(QStringLiteral(", "))));
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
        }
    });
    watcher->setFuture(QtConcurrent::run([paths]() {
        QVector<Opened> result;
        for (const QString &path : paths) {
            Opened file;
            file.path = QFileInfo(path).absoluteFilePath();
            file.document = PaneroPdfDocument::open(file.path, QByteArray(), &file.status);
            result.append(file);
        }
        return result;
    }));
}

void PaneroPdfPagesMode::chooseInsert()
{
    if (!m_active || m_busy || !m_window || PaneroFileChooser::isOpen(m_window))
        return;
    // after the last selected page; with none selected, at the end
    const QList<int> rows = selectedRows();
    const int before = rows.isEmpty() ? m_edit.count() : rows.last() + 1;
    PaneroFileChooser::Request request;
    request.title = i18n("Insert Pages From");
    request.action = i18n("Insert");
    request.nameFilters = QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")};
    request.multiple = true;
    request.startFolder = QFileInfo(m_path).absolutePath();
    request.settingsGroup = QStringLiteral("PDF");
    QPointer<PaneroPdfPagesMode> self(this);
    PaneroFileChooser::choose(m_window, request, [self, before](const QStringList &paths) {
        if (!self || !self->m_active)
            return;
        self->m_grid->setFocus();
        self->insertFiles(paths, before);
    });
}

// ---- saving -------------------------------------------------------------------------

void PaneroPdfPagesMode::setBusy(bool busy)
{
    m_busy = busy;
    refresh(QList<int>() << -1);
}

void PaneroPdfPagesMode::fail(const QString &text, const QString &detail)
{
    trace(QStringLiteral("error %1 %2").arg(text, detail));
    if (m_host && !m_activityKey.isEmpty())
        m_host->endActivity(m_activityKey, true, fileName(m_path), m_path, detail.isEmpty() ? text : detail);
    m_activityKey.clear();
    m_staged.clear();
    setBusy(false);
    PaneroPopup popup(m_window, PaneroPopup::Error, text, detail);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.run();
}

void PaneroPdfPagesMode::save()
{
    if (!m_active || m_busy || !m_edit.isChanged())
        return;
    const QString name = fileName(m_path);
    if (PaneroSafeWriter::changed(m_original)) {
        fail(i18n("“%1” was changed by another program", name), i18n("Nothing was saved. Leave Pages and open the file again to see the changes."));
        return;
    }
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty()) {
        fail(i18n("Saving pages needs the qpdf program"), i18n("It was not found. Install the package qpdf."));
        return;
    }
    // Written next to the original, so it can take the original's place in one step.
    const QString folder = QFileInfo(m_original.path).absolutePath();
    m_staged = PaneroSafeWriter::stage(folder, QStringLiteral(".panero-pdf-"));
    if (!m_staged->open()) {
        m_staged.clear();
        fail(i18n("“%1” cannot be changed", name), i18n("Panero cannot write in %1.", folder));
        return;
    }
    m_staged->close();
    const QStringList args = m_edit.qpdfArguments(m_staged->fileName());
    m_process = new QProcess(this);
    m_process->setProgram(qpdf);
    m_process->setArguments(args);
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_stopped = false;
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus status) {
        const QString errors = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        written(status == QProcess::NormalExit ? code : -1, errors);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_process)
            return;
        m_process->deleteLater();
        m_process = nullptr;
        written(-1, i18n("qpdf could not be started."));
    });
    m_activityKey = QStringLiteral("pdf-pages:") + m_path;
    if (m_host) {
        QPointer<PaneroPdfPagesMode> self(this);
        m_host->showActivity(m_activityKey, i18n("Saving the pages of %1", name), -1, [self]() {
            if (self && self->m_process) {
                self->m_stopped = true;
                self->m_process->kill();
            }
        });
    }
    setBusy(true);
    trace(QStringLiteral("save qpdf %1").arg(args.join(QLatin1Char(' '))));
    m_process->start();
}

void PaneroPdfPagesMode::written(int exitCode, const QString &errors)
{
    if (m_stopped) {
        fail(i18n("Saving was stopped"), i18n("“%1” is as it was.", fileName(m_path)));
        return;
    }
    // 3: qpdf wrote the file with warnings (a slightly damaged input it repaired)
    if (exitCode != 0 && exitCode != 3) {
        fail(i18n("The pages could not be written"), i18n("“%1” is as it was.", fileName(m_path)) + (errors.isEmpty() ? QString() : QStringLiteral("\n") + errors));
        return;
    }
    // Checked before it replaces anything: it opens and has the pages it should.
    const QString staged = m_staged->fileName();
    const int expected = m_edit.count();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher]() {
        const QString problem = watcher->result();
        watcher->deleteLater();
        verified(problem.isEmpty(), problem);
    });
    watcher->setFuture(QtConcurrent::run([staged, expected]() {
        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
        const auto document = PaneroPdfDocument::open(staged, QByteArray(), &status);
        if (!document || status != PaneroPdfDocument::Status::Ok)
            return i18n("The new file cannot be read.");
        if (document->pageCount() != expected)
            return i18n("The new file has %1 pages instead of %2.", document->pageCount(), expected);
        return QString();
    }));
}

void PaneroPdfPagesMode::verified(bool ok, const QString &detail)
{
    if (!ok) {
        fail(i18n("The pages did not come out right"), i18n("“%1” is as it was.", fileName(m_path)) + QStringLiteral("\n") + detail);
        return;
    }
    trace(QStringLiteral("verified"));
    // A copy of the original goes to the Trash first; the original's path never disappears.
    auto *job = KIO::copy(QUrl::fromLocalFile(m_original.path), QUrl(QStringLiteral("trash:/")), KIO::HideProgressInfo);
    connect(job, &KJob::result, this, [this](KJob *job) {
        if (job->error()) {
            fail(i18n("The original could not be copied to the Trash"), i18n("So it was not replaced.") + QStringLiteral("\n") + job->errorString());
            return;
        }
        // KIO does not say where a copy into the Trash went: the Trash's newest
        // item from this path is it (Undo takes it from there).
        QPointer<PaneroPdfPagesMode> self(this);
        findInTrash(m_original.path, [self](const QUrl &copy) {
            if (self)
                self->trashed(copy);
        });
    });
}

void PaneroPdfPagesMode::trashed(const QUrl &copy)
{
    trace(QStringLiteral("original in the trash %1").arg(copy.toString()));
    QSharedPointer<QTemporaryFile> staged = m_staged;
    const PaneroSafeWriter::Original original = m_original;
    auto *watcher = new QFutureWatcher<PaneroSafeWriter::Commit>(this);
    connect(watcher, &QFutureWatcher<PaneroSafeWriter::Commit>::finished, this, [this, watcher, copy]() {
        const PaneroSafeWriter::Commit result = watcher->result();
        watcher->deleteLater();
        if (result.outcome == PaneroSafeWriter::Outcome::Done && copy.isValid() && m_host) {
            const QString path = m_path;
            m_host->recordUndo(i18nc("@action undo", "Und&o: Pages of %1", fileName(path)), [copy, path]() {
                PaneroPdfPagesMode::restore(copy, path, QApplication::activeWindow());
            });
        }
        committed(result);
    });
    // fsync can take a moment on a slow drive: on a worker
    watcher->setFuture(QtConcurrent::run([staged, original]() {
        return PaneroSafeWriter::commit(*staged, original);
    }));
}

void PaneroPdfPagesMode::committed(const PaneroSafeWriter::Commit &commit)
{
    m_staged.clear();
    switch (commit.outcome) {
    case PaneroSafeWriter::Outcome::Done:
        break;
    case PaneroSafeWriter::Outcome::Changed:
        fail(i18n("“%1” was changed by another program", fileName(m_path)), i18n("Nothing was saved; a copy of the original is in the Trash."));
        return;
    case PaneroSafeWriter::Outcome::NotWritten:
    case PaneroSafeWriter::Outcome::NotReplaced:
        fail(i18n("The pages could not be saved"), i18n("“%1” is as it was; a copy of it is in the Trash.", fileName(m_path)) + QStringLiteral("\n") + commit.detail);
        return;
    }
    trace(QStringLiteral("saved %1 pages").arg(m_edit.count()));
    if (m_host)
        m_host->endActivity(m_activityKey, true, fileName(m_path), m_path, QString());
    m_activityKey.clear();
    m_busy = false;
    const int page = qMin(m_currentPage, m_edit.count() - 1);
    Q_EMIT saved(m_path, page, i18n("The pages are saved. The original is in the Trash; Undo (Ctrl+Z) brings it back."));
}

void PaneroPdfPagesMode::restore(const QUrl &trashed, const QString &path, QWidget *parent)
{
    // Panero's Undo: the original comes back from the Trash into the file's
    // place. The version it replaces goes to the Trash first, so nothing is lost.
    QPointer<QWidget> window(parent);
    const auto failed = [window](const QString &detail) {
        if (tracing())
            qInfo("ui: pdf pages undo failed %s", qPrintable(detail));
        PaneroPopup popup(window, PaneroPopup::Error, i18n("The original could not be brought back"), detail);
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
    };
    auto *keep = KIO::copy(QUrl::fromLocalFile(path), QUrl(QStringLiteral("trash:/")), KIO::HideProgressInfo);
    QObject::connect(keep, &KJob::result, qApp, [trashed, path, failed](KJob *job) {
        if (job->error()) {
            failed(i18n("The present file could not be copied to the Trash first.") + QStringLiteral("\n") + job->errorString());
            return;
        }
        const QString folder = QFileInfo(path).absolutePath();
        QSharedPointer<QTemporaryFile> staged = PaneroSafeWriter::stage(folder, QStringLiteral(".panero-pdf-"));
        if (!staged->open()) {
            failed(i18n("Panero cannot write in %1.", folder));
            return;
        }
        staged->close();
        auto *get = KIO::file_copy(trashed, QUrl::fromLocalFile(staged->fileName()), -1, KIO::Overwrite | KIO::HideProgressInfo);
        QObject::connect(get, &KJob::result, qApp, [staged, path, failed](KJob *job) {
            if (job->error()) {
                failed(job->errorString());
                return;
            }
            const PaneroSafeWriter::Commit result = PaneroSafeWriter::commit(*staged, PaneroSafeWriter::snapshot(path));
            if (result.outcome != PaneroSafeWriter::Outcome::Done) {
                failed(result.detail.isEmpty() ? i18n("The file could not be replaced.") : result.detail);
                return;
            }
            if (tracing())
                qInfo("ui: pdf pages undo restored %s", qPrintable(QFileInfo(path).fileName()));
            // the windows that show it read it again
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                if (widget->metaObject()->indexOfMethod("reloadIfShowing(QString)") >= 0)
                    QMetaObject::invokeMethod(widget, "reloadIfShowing", Q_ARG(QString, path));
            }
        });
    });
}
