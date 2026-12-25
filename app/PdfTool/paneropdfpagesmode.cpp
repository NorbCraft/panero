/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfpagesmode.h"
#include "../panerowording.h"

#include "paneropdfnewfiles.h"
#include "paneropdfphotopage.h"

#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/paneromodebar.h"
#include "../ToolKit/panerosavepopup.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolicons.h"
#include "../ToolKit/panerotrashcopy.h"
#include "../ToolKit/panerowork.h"
#include "../Tools/panerotoolhost.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolButton>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <memory>

namespace
{
constexpr int NumberHeight = 20;
constexpr int Padding = 10;
const char PagesMime[] = "application/x-panero-pdf-pages";

/// A file whose pages come in.
struct Opened {
    QString path; ///< the PDF; for a photo the page it was written as
    QString name; ///< the file chosen
    QString photo; ///< the photo, when it is one
    QSizeF pageSize; ///< what its page was made to fit
    std::shared_ptr<PaneroPdfDocument> document;
    PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
};

/// Opens @p path (on a worker). A photo is first written as a one-page PDF in @p photoFolder,
/// on a page like @p pageSize.
Opened openPages(const QString &path, const QSizeF &pageSize, const QString &photoFolder)
{
    Opened file;
    file.path = QFileInfo(path).absoluteFilePath();
    file.name = QFileInfo(path).fileName();
    if (PaneroPdfPhotoPage::isPhoto(path)) {
        QTemporaryFile page(photoFolder + QStringLiteral("/photo-XXXXXX.pdf"));
        page.setAutoRemove(false);
        if (photoFolder.isEmpty() || !page.open())
            return file;
        page.close();
        if (!PaneroPdfPhotoPage::write(file.path, pageSize, page.fileName()).isEmpty()) {
            QFile::remove(page.fileName());
            return file;
        }
        file.photo = file.path;
        file.pageSize = pageSize;
        file.path = page.fileName();
    }
    file.document = PaneroPdfDocument::open(file.path, QByteArray(), &file.status);
    return file;
}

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

/// The grid of pages. Shift+click and Shift+arrows select the pages from the
/// anchor (the page clicked or reached last without Shift) to the current one in
/// reading order, as a file manager does; a wrapping QListView would select the
/// rectangle between them on the screen.
class PagesGrid : public QListView
{
public:
    using QListView::QListView;

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        QListView::mousePressEvent(event);
        if (!(event->modifiers() & Qt::ShiftModifier))
            m_anchor = currentIndex().row();
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        QListView::keyPressEvent(event);
        if (!(event->modifiers() & Qt::ShiftModifier))
            m_anchor = currentIndex().row();
    }
    void setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags command) override
    {
        const Qt::KeyboardModifiers keys = QGuiApplication::keyboardModifiers();
        const int current = currentIndex().row();
        if (!(keys & Qt::ShiftModifier) || m_anchor < 0 || m_anchor >= model()->rowCount() || current < 0 || state() == DragSelectingState) {
            QListView::setSelection(rect, command);
            return;
        }
        const QItemSelection run(model()->index(qMin(m_anchor, current), 0), model()->index(qMax(m_anchor, current), 0));
        // Shift: this run only; Ctrl+Shift: the run added to what is selected
        selectionModel()->select(run, (keys & Qt::ControlModifier) ? QItemSelectionModel::Select : QItemSelectionModel::ClearAndSelect);
    }

private:
    int m_anchor = -1;
};

/// "1-3,5": positions in the grid (from 0) as the page numbers shown.
QString numbers(const QList<int> &rows)
{
    QStringList parts;
    int i = 0;
    while (i < rows.size()) {
        int j = i;
        while (j + 1 < rows.size() && rows[j + 1] == rows[j] + 1)
            ++j;
        parts << (i == j ? QString::number(rows[i] + 1) : QStringLiteral("%1-%2").arg(rows[i] + 1).arg(rows[j] + 1));
        i = j + 1;
    }
    return parts.join(QLatin1Char(','));
}

}

// ---- the model ------------------------------------------------------------------

namespace
{
/// Insert… and dropping take PDFs and photos (a photo becomes a page).
bool insertable(const QString &path)
{
    return path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive) || PaneroPdfPhotoPage::isPhoto(path);
}
}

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
        if (url.isLocalFile() && insertable(url.toLocalFile()))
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
        if (url.isLocalFile() && insertable(url.toLocalFile()))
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
    , m_unsaved(new PaneroUnsaved(QStringLiteral("pdf-pages"), this))
{
    m_grid = new PagesGrid;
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
    m_extract = make("document-export", i18n("Extract…"), QKeySequence(Qt::CTRL | Qt::Key_E));
    m_extract->setToolTip(i18n("Save the selected pages as a new PDF (Ctrl+E); this file stays as it is"));
    m_split = make("panero-split", i18n("Split…"), QKeySequence());
    m_split->setToolTip(i18n("Save the pages as several PDFs: a new one begins at each selected page, or every few pages"));
    for (QAction *action : {m_rotateLeft, m_rotateRight, m_delete, m_insert, m_extract, m_split})
        m_bar->addButton(action, Qt::ToolButtonTextBesideIcon);
    m_bar->addStretch();
    m_cancel = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    m_cancel->setToolTip(i18n("Leave Pages without saving (Esc)"));
    m_bar->addFixed(m_cancel);
    m_save = make("document-save", i18n("Save"), QKeySequence::Save);
    m_save->setToolTip(PANERO_TEXT(i18n("Write the pages into the file; the original goes to the Trash (Ctrl+S)"), i18n("Write the pages into the file; the original goes to the Recycle Bin (Ctrl+S)")));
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
    connect(m_extract, &QAction::triggered, this, &PaneroPdfPagesMode::extractSelected);
    connect(m_split, &QAction::triggered, this, &PaneroPdfPagesMode::splitPages);
    connect(m_cancel, &QAction::triggered, this, [this]() {
        if (confirmLeave())
            Q_EMIT leaveRequested();
    });
    connect(m_save, &QAction::triggered, this, &PaneroPdfPagesMode::save);
    connect(m_grid->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        if (m_active)
            refresh(QList<int>() << -1);
    });
}

void PaneroPdfPagesMode::begin(const QString &path, const PaneroSafeWriter::Original &original, const std::shared_ptr<PaneroPdfDocument> &document,
                               int currentPage)
{
    ++m_session;
    m_inserting = 0;
    m_saveWhenInserted = false;
    m_path = path;
    m_currentPage = currentPage;
    m_original = original;
    m_photoPages.reset();
    m_photoOf.clear();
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
    trace(QStringLiteral("on pages=%1 current=%2").arg(m_edit.count()).arg(currentPage + 1));
    const QJsonObject kept = PaneroUnsaved::find(QStringLiteral("pdf-pages"), m_original);
    if (!kept.isEmpty())
        restore(kept);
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
            QStringList buttons;
            for (QToolButton *button : m_bar->findChildren<QToolButton *>()) {
                const QAction *action = button->defaultAction();
                if (action != m_insert && action != m_extract && action != m_split)
                    continue;
                const QPoint centre = button->mapToGlobal(button->rect().center());
                const QString name = action == m_insert ? QStringLiteral("insert") : action == m_extract ? QStringLiteral("extract") : QStringLiteral("split");
                buttons << QStringLiteral("%1=%2,%3").arg(name).arg(centre.x()).arg(centre.y());
            }
            trace(QStringLiteral("bar %1").arg(buttons.join(QLatin1Char(' '))));
        });
    }
}

void PaneroPdfPagesMode::end()
{
    if (!m_active)
        return;
    m_active = false;
    ++m_session;
    m_unsaved->clear(); // saved, or given up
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
    if (m_active && !onlyState) {
        if (m_edit.isChanged())
            m_unsaved->keep(m_original, [this]() { return state(); });
        else
            m_unsaved->clear();
    }
    const QList<int> rows = selectedRows();
    const bool idle = m_active && !m_busy;
    m_undo->setEnabled(idle && m_edit.canUndo());
    m_redo->setEnabled(idle && m_edit.canRedo());
    m_rotateLeft->setEnabled(idle && !rows.isEmpty());
    m_rotateRight->setEnabled(idle && !rows.isEmpty());
    m_delete->setEnabled(idle && !rows.isEmpty() && rows.size() < m_edit.count());
    m_insert->setEnabled(idle);
    m_extract->setEnabled(idle && !rows.isEmpty());
    m_split->setEnabled(idle && m_edit.count() > 1);
    m_cancel->setEnabled(!m_busy);
    m_save->setEnabled(idle && m_edit.isChanged());
    m_grid->setEnabled(!m_busy);
    QString facts = i18np("1 page", "%1 pages", m_edit.count());
    if (!rows.isEmpty())
        facts += QStringLiteral(" · ") + i18np("1 selected", "%1 selected", rows.size());
    facts += QStringLiteral(" · ") + (m_busy ? i18n("saving…") : i18n("drag to move them"));
    Q_EMIT factsChanged(facts);
    if (onlyState && tracing() && rows != m_tracedSelection)
        trace(QStringLiteral("selected %1").arg(numbers(rows)));
    m_tracedSelection = rows;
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
    QSizeF pageSize;
    if (m_edit.count() > 0) {
        const PaneroPdfPageEdit::Page &page = m_edit.pages().at(qBound(0, before - 1, m_edit.count() - 1));
        if (const auto document = m_model->document(page.source)) {
            pageSize = document->pageSize(page.page);
            if (page.turns % 2)
                pageSize.transpose();
        }
    }
    const QString photos = std::any_of(paths.begin(), paths.end(), [](const QString &path) { return PaneroPdfPhotoPage::isPhoto(path); }) ? photoFolder()
                                                                                                                                       : QString();
    auto *watcher = new QFutureWatcher<QVector<Opened>>(this);
    const quint64 session = m_session;
    ++m_inserting;
    connect(watcher, &QFutureWatcher<QVector<Opened>>::finished, this, [this, watcher, before, session]() {
        const QVector<Opened> opened = watcher->result();
        watcher->deleteLater();
        if (session != m_session) { // Pages was left meanwhile (review 3-18)
            trace(QStringLiteral("inserted too late"));
            return;
        }
        --m_inserting;
        QStringList refused;
        int at = qBound(0, before, m_edit.count()); // (pages may have been deleted meanwhile)
        QList<int> inserted;
        for (const Opened &file : opened) {
            if (!file.document || file.status != PaneroPdfDocument::Status::Ok) {
                refused << file.name;
                continue;
            }
            if (!file.photo.isEmpty()) {
                m_photoOf.insert(file.path, {file.photo, file.pageSize});
                const QSizeF size = file.document->pageSize(0);
                trace(QStringLiteral("photo page %1 %2x%3").arg(file.name).arg(qRound(size.width())).arg(qRound(size.height())));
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
                              i18n("These files are protected with a password, or are not PDFs or photos Panero can read: %1",
                                   refused.join(QStringLiteral(", "))));
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
            m_saveWhenInserted = false; // (the user looks first)
        }
        if (m_saveWhenInserted && !m_inserting) {
            m_saveWhenInserted = false;
            save();
        }
    });
    watcher->setFuture(QtConcurrent::run([paths, pageSize, photos]() {
        QVector<Opened> result;
        for (const QString &path : paths)
            result.append(openPages(path, pageSize, photos));
        return result;
    }));
}

QString PaneroPdfPagesMode::photoFolder()
{
    if (!m_photoPages || !m_photoPages->isValid())
        m_photoPages.reset(new QTemporaryDir(QDir::tempPath() + QStringLiteral("/panero-pdf-photos-XXXXXX")));
    return m_photoPages->isValid() ? m_photoPages->path() : QString();
}

// ---- unsaved work (review 3-8) --------------------------------------------------------

QJsonObject PaneroPdfPagesMode::state() const
{
    QJsonArray sources, pages;
    for (const QString &source : m_edit.sources()) {
        const PhotoPage photo = m_photoOf.value(source);
        QJsonObject object{{QStringLiteral("path"), photo.photo.isEmpty() ? source : photo.photo}};
        if (!photo.photo.isEmpty()) {
            object.insert(QStringLiteral("width"), photo.size.width());
            object.insert(QStringLiteral("height"), photo.size.height());
        }
        sources.append(object);
    }
    for (const PaneroPdfPageEdit::Page &page : m_edit.pages())
        pages.append(QJsonArray{page.source, page.page, page.turns});
    return QJsonObject{{QStringLiteral("sources"), sources}, {QStringLiteral("pages"), pages}};
}

void PaneroPdfPagesMode::restore(const QJsonObject &state)
{
    const QJsonArray sources = state.value(QStringLiteral("sources")).toArray();
    QStringList paths;
    QVector<QSizeF> sizes;
    bool photo = false;
    for (int i = 1; i < sources.size(); ++i) {
        const QJsonObject source = sources.at(i).toObject();
        paths << source.value(QStringLiteral("path")).toString();
        sizes << QSizeF(source.value(QStringLiteral("width")).toDouble(), source.value(QStringLiteral("height")).toDouble());
        photo = photo || PaneroPdfPhotoPage::isPhoto(paths.last());
    }
    QVector<PaneroPdfPageEdit::Page> pages;
    for (const QJsonValue &value : state.value(QStringLiteral("pages")).toArray()) {
        const QJsonArray page = value.toArray();
        pages.append(PaneroPdfPageEdit::Page(page.at(0).toInt(-1), page.at(1).toInt(-1), page.at(2).toInt(-1)));
    }
    const QString photos = photo ? photoFolder() : QString();
    auto *watcher = new QFutureWatcher<QVector<Opened>>(this);
    const QString path = m_path;
    connect(watcher, &QFutureWatcher<QVector<Opened>>::finished, this, [this, watcher, pages, path]() {
        const QVector<Opened> opened = watcher->result();
        watcher->deleteLater();
        // the user has begun something else meanwhile: that stays
        if (!m_active || m_busy || m_path != path || m_edit.isChanged())
            return;
        QStringList sources{m_path}, missing;
        QVector<PaneroPdfPageEdit::Page> there;
        for (const Opened &file : opened) {
            if (!file.document)
                missing << file.name;
            sources << file.path;
        }
        for (const PaneroPdfPageEdit::Page &page : pages) {
            const auto document = page.source > 0 ? opened.value(page.source - 1).document : nullptr;
            if (page.source == 0 || (document && page.page < document->pageCount()))
                there << page;
        }
        if (!m_edit.restore(sources, there))
            return;
        for (int i = 0; i < opened.size(); ++i) {
            if (opened.at(i).document)
                m_model->setDocument(i + 1, opened.at(i).document);
            if (!opened.at(i).photo.isEmpty())
                m_photoOf.insert(opened.at(i).path, {opened.at(i).photo, opened.at(i).pageSize});
        }
        trace(QStringLiteral("restored pages=%1").arg(there.size()));
        refresh({0});
        Q_EMIT message(missing.isEmpty() ? i18n("Your changes from last time are back. Undo (Ctrl+Z) takes them off.")
                                         : i18n("Your changes from last time are back, without the pages from %1: that file cannot be read.",
                                                missing.join(QStringLiteral(", "))));
    });
    watcher->setFuture(QtConcurrent::run([paths, sizes, photos]() {
        QVector<Opened> result;
        for (int i = 0; i < paths.size(); ++i)
            result.append(openPages(paths.at(i), sizes.at(i), photos));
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
    // PDFs and photos (each photo becomes a page)
    request.nameFilters = QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")} + PaneroPdfPhotoPage::nameFilters();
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

void PaneroPdfPagesMode::extractSelected()
{
    const QList<int> rows = selectedRows();
    if (!m_active || m_busy || rows.isEmpty())
        return;
    const QString base = QFileInfo(m_path).completeBaseName();
    const QString name = rows.size() == 1 ? i18nc("@item file name: the PDF's name, the page", "%1 page %2", base, numbers(rows))
                                          : i18nc("@item file name: the PDF's name, the pages", "%1 pages %2", base, numbers(rows));
    writeNew({rows}, i18np("Extract 1 Page", "Extract %1 Pages", rows.size()), i18n("Extract"), name, i18np("1 page", "%1 pages", rows.size()));
}

void PaneroPdfPagesMode::splitPages()
{
    if (!m_active || m_busy || m_edit.count() < 2 || !m_window)
        return;
    // Where the parts begin: before each selected page (not the first), or every N pages.
    QList<int> starts = selectedRows();
    starts.removeAll(0);
    PaneroPopup popup(m_window, PaneroPopup::Question, i18n("Split “%1”", fileName(m_path)),
                      i18n("The pages, as they are shown here, go into several new PDFs; this file stays as it is."));
    popup.setObjectName(QStringLiteral("pdfSplitPopup"));
    popup.setBadgeIcon(PaneroToolIcons::icon(QStringLiteral("panero-split")));
    auto *content = new QWidget(&popup);
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 0, 0);
    auto *how = new PaneroSegments({i18n("At the Selected Pages"), i18n("Every Few Pages")}, starts.isEmpty() ? 1 : 0, content);
    how->setObjectName(QStringLiteral("pdfSplitHow"));
    column->addWidget(how);
    auto *every = new QSpinBox(content);
    every->setObjectName(QStringLiteral("pdfSplitEvery"));
    every->setRange(1, qMax(1, m_edit.count() - 1));
    every->setValue(1);
    every->setSuffix(i18nc("@label after the number in “Every [1] pages”", " pages"));
    every->setPrefix(i18nc("@label before the number in “Every [1] pages”", "Every "));
    PaneroPopupParts::styleField(every);
    column->addWidget(every, 0, Qt::AlignLeft);
    QLabel *result = PaneroPopupParts::note(QString(), content);
    result->setObjectName(QStringLiteral("pdfSplitResult"));
    column->addWidget(result);
    popup.addContent(content);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *next = popup.addButton(i18n("Split…"), QIcon(), 1, PaneroPopup::Primary);

    const int count = m_edit.count();
    const auto parts = [this, how, every, starts, count]() {
        QList<int> cuts;
        if (how->current() == 0) {
            cuts = starts;
        } else {
            for (int at = every->value(); at < count; at += every->value())
                cuts << at;
        }
        return m_edit.splitAt(cuts);
    };
    const auto update = [this, how, every, result, next, parts, starts, &popup]() {
        every->setVisible(how->current() == 1);
        const QList<QList<int>> chosen = parts();
        QStringList ranges;
        for (const QList<int> &part : chosen)
            ranges << numbers(part);
        QString list = ranges.join(QStringLiteral("; "));
        if (ranges.size() > 6)
            list = QStringLiteral("%1; %2; … %3").arg(ranges.at(0), ranges.at(1), ranges.last());
        if (how->current() == 0 && starts.isEmpty())
            result->setText(i18n("Select the pages where a new PDF begins, or choose Every Few Pages."));
        else
            result->setText(i18np("1 PDF: %2", "%1 PDFs: pages %2", chosen.size(), list));
        next->setEnabled(chosen.size() > 1);
        popup.updateSize();
        trace(QStringLiteral("split parts %1 %2").arg(chosen.size()).arg(ranges.join(QLatin1Char(';'))));
    };
    connect(how, &PaneroSegments::currentChanged, &popup, update);
    connect(every, QOverload<int>::of(&QSpinBox::valueChanged), &popup, update);
    update();
    if (tracing()) {
        // where the controls are, for the window tests: at first and after each change
        QPointer<PaneroPopup> shown(&popup);
        const auto geometry = [this, shown, how, every, next]() {
            if (!shown || !shown->isVisible())
                return;
            const auto centre = [](const QWidget *widget) {
                const QPoint point = widget->mapToGlobal(widget->rect().center());
                return QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
            };
            const QPoint left = how->mapToGlobal(QPoint(how->width() / 4, how->height() / 2));
            const QPoint right = how->mapToGlobal(QPoint(how->width() * 3 / 4, how->height() / 2));
            trace(QStringLiteral("split geometry selected=%1,%2 every=%3,%4 number=%5 next=%6")
                      .arg(left.x())
                      .arg(left.y())
                      .arg(right.x())
                      .arg(right.y())
                      .arg(every->isVisible() ? centre(every) : QStringLiteral("-"), centre(next)));
        };
        QTimer::singleShot(400, &popup, geometry);
        connect(how, &PaneroSegments::currentChanged, &popup, [&popup, geometry]() {
            QTimer::singleShot(150, &popup, geometry);
        });
    }
    if (popup.run() != 1)
        return;
    const QList<QList<int>> chosen = parts();
    if (chosen.size() < 2)
        return;
    writeNew(chosen, i18np("Split into 1 PDF", "Split into %1 PDFs", chosen.size()), i18n("Split"), QFileInfo(m_path).completeBaseName(),
             i18np("1 PDF", "%1 PDFs", chosen.size()));
}

void PaneroPdfPagesMode::writeNew(const QList<QList<int>> &parts, const QString &title, const QString &action, const QString &name, const QString &what)
{
    if (!m_active || m_busy || !m_window || parts.isEmpty())
        return;
    setBusy(true);
    const PaneroSafeWriter::Original original = m_original;
    PaneroWork::run(this, [original]() { return PaneroSafeWriter::changed(original); }, [this, parts, title, action, name, what](bool changed) {
        setBusy(false);
        if (!m_active)
            return;
        if (changed)
            fail(i18n("“%1” was changed by another program", fileName(m_path)),
                 i18n("Nothing was written. Leave Pages and open the file again to see the changes."));
        else
            askAndWriteNew(parts, title, action, name, what);
    });
}

void PaneroPdfPagesMode::askAndWriteNew(const QList<QList<int>> &parts, const QString &title, const QString &action, const QString &name, const QString &what)
{
    PaneroSavePopup::Request request;
    request.title = title;
    request.action = action;
    request.name = name;
    request.suffix = QStringLiteral("pdf");
    request.count = parts.size();
    const auto whole = m_model->document(0);
    if (whole && !whole->outline().isEmpty() && whole->hasAttachments())
        request.what = i18nc("@info pages", "%1, without the bookmarks and the attached files", what);
    else if (whole && !whole->outline().isEmpty())
        request.what = i18nc("@info pages", "%1, without the bookmarks", what);
    else if (whole && whole->hasAttachments())
        request.what = i18nc("@info pages", "%1, without the attached files", what);
    else
        request.what = what;
    trace(QStringLiteral("new files what=%1").arg(request.what));
    request.fileFolder = QFileInfo(m_path).absolutePath();
    request.settingsGroup = QStringLiteral("PDF");
    QPointer<PaneroPdfPagesMode> self(this);
    const QString source = m_path;
    PaneroSavePopup::ask(m_window, request, [self, parts, source](const PaneroSavePopup::Result &result) {
        if (!self || !self->m_active || self->m_busy || result.files.size() != parts.size() || self->m_path != source)
            return;
        QList<PaneroPdfNewFiles::Output> outputs;
        for (int i = 0; i < parts.size(); ++i) {
            PaneroPdfNewFiles::Output output;
            output.arguments = self->m_edit.qpdfArguments(QStringLiteral("out"), parts.at(i));
            output.pages = parts.at(i).size();
            output.target = result.files.at(i);
            outputs << output;
        }
        const QString running = parts.size() == 1 ? i18np("Extracting 1 page of %2", "Extracting %1 pages of %2", parts.first().size(), fileName(source))
                                                  : i18np("Splitting %2 into 1 PDF", "Splitting %2 into %1 PDFs", parts.size(), fileName(source));
        auto *job = new PaneroPdfNewFiles(outputs, result.keepExisting, self->m_host, running, self);
        self->setBusy(true);
        self->trace(QStringLiteral("new files %1").arg(result.files.join(QLatin1Char('|'))));
        connect(job, &PaneroPdfNewFiles::finished, self, [self, parts](const QStringList &written, const QString &error) {
            if (!self)
                return;
            self->setBusy(false);
            if (!error.isEmpty()) {
                PaneroPopup popup(self->m_window, PaneroPopup::Error, i18n("The new PDF was not written"), error);
                popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
                popup.run();
                return;
            }
            if (written.isEmpty())
                return; // stopped
            const QString message = written.size() == 1
                ? i18np("Saved 1 page as “%2”.", "Saved %1 pages as “%2”.", parts.first().size(), fileName(written.first()))
                : i18n("Saved %1 PDFs in “%2”: %3 … %4.", written.size(), QFileInfo(QFileInfo(written.first()).absolutePath()).fileName(),
                       fileName(written.first()), fileName(written.last()));
            self->trace(QStringLiteral("created %1").arg(written.join(QLatin1Char('|'))));
            Q_EMIT self->created(written, message);
        });
        job->start();
    });
}

// ---- saving -------------------------------------------------------------------------

void PaneroPdfPagesMode::setBusy(bool busy)
{
    m_busy = busy;
    refresh(QList<int>() << -1);
}

void PaneroPdfPagesMode::notSaved(const QString &text, const QString &detail)
{
    trace(QStringLiteral("error %1 %2").arg(text, detail));
    if (m_host && !m_activityKey.isEmpty())
        m_host->endActivity(m_activityKey, true, fileName(m_path), m_path, detail.isEmpty() ? text : detail);
    m_activityKey.clear();
    m_staged.clear();
    setBusy(false);
}

void PaneroPdfPagesMode::fail(const QString &text, const QString &detail)
{
    notSaved(text, detail);
    PaneroPopup popup(m_window, PaneroPopup::Error, text, detail);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.run();
}

void PaneroPdfPagesMode::save()
{
    if (!m_active || m_busy || !m_edit.isChanged())
        return;
    if (m_inserting) { // the pages that are on their way belong to it
        m_saveWhenInserted = true;
        return;
    }
    setBusy(true); // (it is looked at on a worker)
    PaneroPdfSigned::ask(m_window, m_path, m_model->document(0), this, [this](const PaneroPdfSigned::Answer &to) {
        if (!to.save || !m_active) {
            setBusy(false);
            return;
        }
        // written next to the original, so it can take the original's place in one step
        const PaneroSafeWriter::Original original = m_original;
        const QString prefix = to.copy.isEmpty() ? QStringLiteral(".panero-pdf-") : QString();
        PaneroWork::run(this, [original, prefix]() { return PaneroSafeWriter::look(original, prefix); }, [this, to](const PaneroSafeWriter::State &state) {
            setBusy(false);
            if (!m_active)
                return;
            if (to.copy.isEmpty())
                write(state);
            else
                writeCopy(to, state);
        });
    });
}

void PaneroPdfPagesMode::writeCopy(const PaneroPdfSigned::Answer &to, const PaneroSafeWriter::State &state)
{
    if (state.changed) {
        fail(i18n("“%1” was changed by another program", fileName(m_path)), i18n("Nothing was saved. Leave Pages and open the file again to see the changes."));
        return;
    }
    PaneroPdfNewFiles::Output output;
    output.arguments = m_edit.qpdfArguments(QStringLiteral("out"));
    output.pages = m_edit.count();
    output.target = to.copy;
    auto *job = new PaneroPdfNewFiles({output}, to.keepExisting, m_host, i18n("Saving a copy of %1", fileName(m_path)), this);
    setBusy(true);
    connect(job, &PaneroPdfNewFiles::finished, this, [this](const QStringList &written, const QString &error) {
        setBusy(false);
        if (!error.isEmpty()) {
            fail(i18n("The copy was not saved"), error);
            return;
        }
        if (written.isEmpty())
            return; // stopped
        const QString path = written.first();
        PaneroPdfSigned::known(path);
        const int page = qMin(m_currentPage, m_edit.count() - 1);
        Q_EMIT savedCopy(path, page, i18n("Saved as “%1”. “%2” is as it was, with its signature.", fileName(path), fileName(m_path)));
    });
    job->start();
}

void PaneroPdfPagesMode::write(const PaneroSafeWriter::State &state)
{
    const QString name = fileName(m_path);
    if (state.changed) {
        fail(i18n("“%1” was changed by another program", name), i18n("Nothing was saved. Leave Pages and open the file again to see the changes."));
        return;
    }
    if (state.readOnly) {
        fail(i18n("“%1” is read-only", name),
             i18n("Nothing was saved. Extract saves pages as a new PDF; or allow changes in the file's Properties and save again."));
        return;
    }
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty()) {
        fail(i18n("Saving pages needs the qpdf program"), i18n("It was not found. Install the package qpdf."));
        return;
    }
    m_staged = state.staged;
    if (!m_staged) {
        fail(i18n("“%1” cannot be changed", name), i18n("Panero cannot write in %1.", QFileInfo(m_original.path).absolutePath()));
        return;
    }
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
        notSaved(i18n("Saving was stopped"), i18n("“%1” is as it was.", fileName(m_path))); // no message: the user did it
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
    QPointer<PaneroPdfPagesMode> self(this);
    const QString original = m_original.path;
    PaneroTrashCopy::keep({original}, [self, original](const QString &error) {
        if (!self)
            return;
        if (!error.isEmpty()) {
            self->fail(PANERO_TEXT(i18n("The original could not be copied to the Trash"), i18n("The original could not be copied to the Recycle Bin")), i18n("So it was not replaced.") + QStringLiteral("\n") + error);
            return;
        }
        // Undo takes it from there.
        PaneroTrashCopy::find({original}, [self, original](const QHash<QString, QUrl> &items) {
            if (self)
                self->trashed(items.value(original));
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
        fail(i18n("“%1” was changed by another program", fileName(m_path)), PANERO_TEXT(i18n("Nothing was saved; a copy of the original is in the Trash."), i18n("Nothing was saved; a copy of the original is in the Recycle Bin.")));
        return;
    case PaneroSafeWriter::Outcome::ReadOnly:
    case PaneroSafeWriter::Outcome::Exists:
    case PaneroSafeWriter::Outcome::NotWritten:
    case PaneroSafeWriter::Outcome::NotReplaced:
        fail(i18n("The pages could not be saved"), PANERO_TEXT(i18n("“%1” is as it was; a copy of it is in the Trash.", fileName(m_path)), i18n("“%1” is as it was; a copy of it is in the Recycle Bin.", fileName(m_path))) + QStringLiteral("\n") + commit.detail);
        return;
    }
    trace(QStringLiteral("saved %1 pages").arg(m_edit.count()));
    if (m_host)
        m_host->endActivity(m_activityKey, true, fileName(m_path), m_path, QString());
    m_activityKey.clear();
    m_busy = false;
    const int page = qMin(m_currentPage, m_edit.count() - 1);
    Q_EMIT saved(m_path, page, PANERO_TEXT(i18n("The pages are saved. The original is in the Trash; Undo (Ctrl+Z) brings it back."), i18n("The pages are saved. The original is in the Recycle Bin; Undo (Ctrl+Z) brings it back.")));
}

void PaneroPdfPagesMode::restore(const QUrl &trashed, const QString &path, QWidget *parent)
{
    // Panero's Undo: the original comes back from the Trash into the file's
    // place. The version it replaces goes to the Trash first, so nothing is lost.
    QPointer<QWidget> window(parent);
    PaneroTrashCopy::restore(trashed, path, [window, path](const QString &error) {
        if (!error.isEmpty()) {
            if (tracing())
                qInfo("ui: pdf pages undo failed %s", qPrintable(error));
            PaneroPopup popup(window, PaneroPopup::Error, i18n("The original could not be brought back"), error);
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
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
}
