/*
    SPDX-FileCopyrightText: 2002 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2002 Rafi Yanai <yanai@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "listmodel.h"
#include "../../ImageViewer/paneroimagedecoder.h"

#include "krinterview.h"
#include "krviewproperties.h"
#include "../FileSystem/fileitem.h"
#include "../defaults.h"
#include "../krcolorcache.h"
#include "../krglobal.h"
#include "../krpanel.h"

#include "../../FileSystem/paneroslowpaths.h"

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <QtConcurrentRun>

ListModel::ListModel(KrInterView *view)
    : QAbstractListModel(nullptr), _extensionEnabled(true), _view(view), _dummyFileItem(nullptr), _ready(false),
      _justForSizeHint(false), _alternatingTable(false)
{
    KConfigGroup grpSvr(krConfig, "Look&Feel");
    _defaultFont = grpSvr.readEntry("Filelist Font", _FilelistFont);
    _photoFactsTimer.setSingleShot(true);
    _photoFactsTimer.setInterval(60);
    connect(&_photoFactsTimer, &QTimer::timeout, this, &ListModel::loadPhotoFacts);
    connect(&_photoFactsTask, &QFutureWatcher<PhotoFacts>::finished, this, [this]() {
        _photoFactsRunning = false;
        if (_cancelPhotoFacts->load()) {
            queuePhotoFacts();
            return;
        }
        const PhotoFacts facts = _photoFactsTask.result();
        _dateTaken = facts.times;
        _ratings = facts.ratings;
        if (lastSortOrder() == KrViewProperties::DateTaken || lastSortOrder() == KrViewProperties::Rating)
            sort();
        else if (rowCount() > 0)
            Q_EMIT dataChanged(index(0, KrViewProperties::DateTaken),
                               index(rowCount() - 1, KrViewProperties::Rating));
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: date taken ready rows=%d dated=%d rated=%d", rowCount(), _dateTaken.size(), _ratings.size());
    });

    // Panero (FM-5): the metadata columns
    _fileFactsTimer.setSingleShot(true);
    _fileFactsTimer.setInterval(80);
    connect(&_fileFactsTimer, &QTimer::timeout, this, &ListModel::loadFileFacts);
    connect(&_fileFactsTask, &QFutureWatcher<FactsList>::finished, this, [this]() {
        _fileFactsRunning = false;
        if (_cancelFileFacts->load()) {
            queueFileFacts();
            return;
        }
        const FactsList read = _fileFactsTask.result();
        QStringList traced;
        for (const auto &entry : read) {
            _factsAsked.insert(entry.first);
            if (entry.second.isEmpty())
                continue;
            _fileFacts.insert(entry.first, entry.second);
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
                const PaneroFileFacts::Facts &f = entry.second;
                QStringList parts;
                if (f.width > 0)
                    parts << QStringLiteral("%1x%2").arg(f.width).arg(f.height);
                if (f.duration > 0)
                    parts << QStringLiteral("duration=%1").arg(qRound(f.duration));
                if (f.pages > 0)
                    parts << QStringLiteral("pages=%1").arg(f.pages);
                if (!f.artist.isEmpty())
                    parts << QStringLiteral("artist=%1").arg(f.artist);
                if (!f.album.isEmpty())
                    parts << QStringLiteral("album=%1").arg(f.album);
                if (!f.camera.isEmpty())
                    parts << QStringLiteral("camera=%1").arg(f.camera);
                traced << QUrl::fromLocalFile(entry.first).fileName() + QLatin1Char('{') + parts.join(QLatin1Char(',')) + QLatin1Char('}');
            }
        }
        if (isFactColumn(lastSortOrder()))
            sort();
        else if (rowCount() > 0 && !read.isEmpty())
            Q_EMIT dataChanged(index(0, KrViewProperties::Dimensions), index(rowCount() - 1, KrViewProperties::Camera));
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: file facts read=%d rows=%d visible=%d-%d %s", int(read.size()), rowCount(), _visibleFirst, _visibleLast,
                  qPrintable(traced.join(QLatin1Char(' '))));
        queueFileFacts(); // the rows on screen may have changed meanwhile
    });
}

void ListModel::populate(const QList<FileItem *> &files, FileItem *dummy)
{
    _fileItems = files;
    _dummyFileItem = dummy;
    _ready = true;
    _hasPlaces = false;
    for (const FileItem *file : files) {
        if (file != dummy && file->getName().contains(QLatin1Char('/'))) {
            _hasPlaces = true;
            break;
        }
    }

    if(lastSortOrder() != KrViewProperties::NoColumn)
        sort();
    else {
        emit layoutAboutToBeChanged();
        for(int i = 0; i < _fileItems.count(); i++) {
            updateIndices(_fileItems[i], i);
        }
        emit layoutChanged();
    }
    queuePhotoFacts();
    queueFileFacts();
}

ListModel::~ListModel()
{
    if (_cancelPhotoFacts)
        _cancelPhotoFacts->store(true);
    if (_cancelFileFacts)
        _cancelFileFacts->store(true);
}

void ListModel::clear(bool emitLayoutChanged)
{
    _hasPlaces = false;
    _dateTaken.clear();
    _ratings.clear();
    _photoFactsTimer.stop();
    if (_cancelPhotoFacts)
        _cancelPhotoFacts->store(true);
    _fileFacts.clear();
    _factsAsked.clear();
    _fileFactsTimer.stop();
    if (_cancelFileFacts)
        _cancelFileFacts->store(true);
    if(!_fileItems.count())
        return;

    emit layoutAboutToBeChanged();
    // clear persistent indexes
    QModelIndexList oldPersistentList = persistentIndexList();
    QModelIndexList newPersistentList;
    newPersistentList.reserve(oldPersistentList.size());
    for (int i=0; i< oldPersistentList.size(); ++i)
        newPersistentList.append(QModelIndex());
    changePersistentIndexList(oldPersistentList, newPersistentList);

    _fileItems.clear();
    _fileItemNdx.clear();
    _nameNdx.clear();
    _urlNdx.clear();
    _dummyFileItem = nullptr;

    if (emitLayoutChanged)
        emit layoutChanged();
}

int ListModel::rowCount(const QModelIndex& /*parent*/) const
{
    return _fileItems.count();
}


int ListModel::columnCount(const QModelIndex& /*parent*/) const
{
    return KrViewProperties::MAX_COLUMNS;
}

QVariant ListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= rowCount())
        return QVariant();
    FileItem *fileitem = _fileItems.at(index.row());
    if (fileitem == nullptr)
        return QVariant();

    switch (role) {
    case MarkedRole:
        return fileitem != _dummyFileItem && _view->isSelected(index);
    case ActivePanelRole:
        return _view->isFocused();
    case HiddenRole: {
        const QString &name = fileitem->getName();
        return fileitem != _dummyFileItem && name.startsWith(QLatin1Char('.')) && name != QLatin1String("..");
    }
    case Qt::FontRole:
        return _defaultFont;
    case Qt::EditRole: {
        if (index.column() == 0) {
            return fileitem->getName();
        }
        return QVariant();
    }
    case Qt::UserRole: {
        if (index.column() == 0) {
            return nameWithoutExtension(fileitem, false);
        }
        return QVariant();
    }
    case Qt::ToolTipRole: {
        if (index.column() == KrViewProperties::Name) {
            return fileitem == _dummyFileItem ? QVariant() : toolTipText(fileitem);
        }
#if __GNUC__ >= 7
        [[gnu::fallthrough]];
#endif
    }
    case Qt::DisplayRole: {
        switch (index.column()) {
        case KrViewProperties::Name: {
            return nameWithoutExtension(fileitem);
        }
        case KrViewProperties::Ext: {
            QString nameOnly = nameWithoutExtension(fileitem);
            const QString fileitemName = KrView::shownName(fileitem);
            return fileitemName.mid(nameOnly.length() + 1);
        }
        case KrViewProperties::Folder: {
            return fileitem == _dummyFileItem ? QVariant() : KrView::placeText(fileitem);
        }
        case KrViewProperties::Size: {
            if (fileitem->getUISize() == (KIO::filesize_t)-1) {
                //HACK add <> brackets AFTER translating - otherwise KUIT thinks it's a tag
                static QString label = QString("<") +
                    i18nc("Show the string 'DIR' instead of file size in detailed view (for folders)", "DIR") + '>';
                return label;
            } else
                return KrView::sizeText(properties(), fileitem->getUISize());
        }
        case KrViewProperties::Type: {
            if (fileitem == _dummyFileItem)
                return QVariant();
            const QString mimeType = KrView::mimeTypeText(fileitem);
            return mimeType.isEmpty() ? QVariant() : mimeType;
        }
        case KrViewProperties::Modified: {
            return fileitem == _dummyFileItem ? QVariant() : dateText(fileitem->getModificationTime());
        }
        case KrViewProperties::Changed: {
            return fileitem == _dummyFileItem ? QVariant() : dateText(fileitem->getChangeTime());
        }
        case KrViewProperties::Accessed: {
            return fileitem == _dummyFileItem ? QVariant() : dateText(fileitem->getAccessTime());
        }
        case KrViewProperties::DateTaken: {
            const auto time = _dateTaken.constFind(fileitem->getUrl().toLocalFile());
            if (time == _dateTaken.cend())
                return {};
            QString display = QLocale().toString(time->clockTime, QLocale::ShortFormat);
            if (role == Qt::ToolTipRole && !time->fraction.isEmpty())
                display += QStringLiteral(" · ") + i18n("Fractional second: 0.%1", time->fraction);
            return display;
        }
        case KrViewProperties::Rating: {
            // Panero (PH-7): ★★★☆☆
            const int stars = _ratings.value(fileitem->getUrl().toLocalFile(), 0);
            if (stars <= 0)
                return {};
            if (role == Qt::ToolTipRole)
                return i18np("Rated 1 star", "Rated %1 stars", stars);
            return QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));
        }
        case KrViewProperties::Dimensions:
        case KrViewProperties::Duration:
        case KrViewProperties::Pages:
        case KrViewProperties::Artist:
        case KrViewProperties::Album:
        case KrViewProperties::Camera: {
            // Panero (FM-5)
            const auto facts = _fileFacts.constFind(fileitem->getUrl().toLocalFile());
            if (facts == _fileFacts.cend())
                return {};
            switch (index.column()) {
            case KrViewProperties::Dimensions:
                return PaneroFileFacts::dimensionsText(*facts);
            case KrViewProperties::Duration:
                return PaneroFileFacts::durationText(facts->duration);
            case KrViewProperties::Pages:
                return facts->pages > 0 ? QLocale().toString(facts->pages) : QString();
            case KrViewProperties::Artist:
                return facts->artist;
            case KrViewProperties::Album:
                return facts->album;
            default:
                return facts->camera;
            }
        }
        case KrViewProperties::Permissions: {
            if (fileitem == _dummyFileItem)
                return QVariant();
            return KrView::permissionsText(properties(), fileitem);
        }
        case KrViewProperties::KrPermissions: {
            if (fileitem == _dummyFileItem)
                return QVariant();
            return KrView::krPermissionText(fileitem);
        }
        case KrViewProperties::Owner: {
            if (fileitem == _dummyFileItem)
                return QVariant();
            return fileitem->getOwner();
        }
        case KrViewProperties::Group: {
            if (fileitem == _dummyFileItem)
                return QVariant();
            return fileitem->getGroup();
        }
        default: return QString();
        }
        return QVariant();
    }
    case Qt::DecorationRole: {
        switch (index.column()) {
        case KrViewProperties::Name: {
            if (properties()->displayIcons) {
                if (_justForSizeHint)
                    return QPixmap(_view->fileIconSize(), _view->fileIconSize());
                return QIcon(_view->getIcon(fileitem));
            }
            break;
        }
        default:
            break;
        }
        return QVariant();
    }
    case Qt::TextAlignmentRole: {
        if (_thumbnailMode)
            return QVariant(Qt::AlignHCenter | Qt::AlignTop);
        switch (index.column()) {
        case KrViewProperties::Size:
        case KrViewProperties::Duration:
        case KrViewProperties::Pages:
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        default:
            return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
        }
        return QVariant();
    }
    case Qt::BackgroundRole:
    case Qt::ForegroundRole: {
        KrColorItemType colorItemType;
        colorItemType.m_activePanel = _view->isFocused();
        int actRow = index.row();
        if (_alternatingTable) {
            int itemNum = _view->itemsPerPage();
            if (itemNum == 0)
                itemNum++;
            if ((itemNum & 1) == 0)
                actRow += (actRow / itemNum);
        }
        colorItemType.m_alternateBackgroundColor = !_thumbnailMode && (actRow & 1);
        colorItemType.m_currentItem = _view->getCurrentIndex().row() == index.row();
        colorItemType.m_selectedItem = _view->isSelected(index);
        if (fileitem->isSymLink()) {
            if (fileitem->isBrokenLink())
                colorItemType.m_fileType = KrColorItemType::InvalidSymlink;
            else
                colorItemType.m_fileType = KrColorItemType::Symlink;
        } else if (fileitem->isDir())
            colorItemType.m_fileType = KrColorItemType::Directory;
        else if (fileitem->isExecutable())
            colorItemType.m_fileType = KrColorItemType::Executable;
        else
            colorItemType.m_fileType = KrColorItemType::File;

        KrColorGroup cols;
        KrColorCache::getColorCache().getColors(cols, colorItemType);

        if (colorItemType.m_selectedItem) {
            if (role == Qt::ForegroundRole)
                return cols.highlightedText();
            else
                return cols.highlight();
        }
        if (role == Qt::ForegroundRole)
            return cols.text();
        else
            return cols.background();
    }
    default:
        return QVariant();
    }
}

bool ListModel::setData(const QModelIndex & index, const QVariant & value, int role)
{
    if (role == Qt::EditRole && index.isValid()) {
        if (index.row() < rowCount() && index.row() >= 0) {
            FileItem *fileitem = _fileItems.at(index.row());
            if (fileitem == nullptr)
                return false;
            _view->op()->emitRenameItem(fileitem->getName(), value.toString());
        }
    }
    if (role == Qt::UserRole && index.isValid()) {
        _justForSizeHint = value.toBool();
    }
    return QAbstractListModel::setData(index, value, role);
}

void ListModel::sort(int column, Qt::SortOrder order)
{
    const int previousColumn = lastSortOrder();
    _view->sortModeUpdated(column, order);
    if (previousColumn != lastSortOrder()) {
        queuePhotoFacts();
        queueFileFacts(); // sorted by a metadata column: every row is read
    }

    if(lastSortOrder() == KrViewProperties::NoColumn)
        return;

    emit layoutAboutToBeChanged();

    QModelIndexList oldPersistentList = persistentIndexList();

    KrSort::Sorter sorter(createSorter());
    sorter.sort();

    _fileItems.clear();
    _fileItemNdx.clear();
    _nameNdx.clear();
    _urlNdx.clear();

    bool sortOrderChanged = false;
    QHash<int, int> changeMap;
    for (int i = 0; i < sorter.items().count(); ++i) {
        const KrSort::SortProps *props = sorter.items()[i];
        _fileItems.append(props->fileitem());
        changeMap[ props->originalIndex() ] = i;
        if (i != props->originalIndex())
            sortOrderChanged = true;
        updateIndices(props->fileitem(), i);
    }

    QModelIndexList newPersistentList;
    foreach(const QModelIndex &mndx, oldPersistentList)
        newPersistentList << index(changeMap[ mndx.row()], mndx.column());

    changePersistentIndexList(oldPersistentList, newPersistentList);

    emit layoutChanged();
    if (sortOrderChanged)
        _view->makeItemVisible(_view->getCurrentKrViewItem());
    if (isFactColumn(lastSortOrder()) && qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QStringList names;
        for (int i = 0; i < _fileItems.size() && names.size() < 8; ++i) {
            if (_fileItems.at(i) != _dummyFileItem && !_fileItems.at(i)->isDir())
                names << _fileItems.at(i)->getName();
        }
        qInfo("ui: file facts sorted column=%s %s: %s", qPrintable(headerData(lastSortOrder(), Qt::Horizontal).toString()),
              lastSortDir() == Qt::AscendingOrder ? "up" : "down", qPrintable(names.join(QLatin1Char('|'))));
    }
}

QModelIndex ListModel::addItem(FileItem *fileitem)
{
    if (fileitem->getName().contains(QLatin1Char('/')))
        _hasPlaces = true;
    queuePhotoFacts();
    emit layoutAboutToBeChanged();

    if (lastSortOrder() == KrViewProperties::NoColumn) {
        int idx = _fileItems.count();
        _fileItems.append(fileitem);
        updateIndices(fileitem, idx);
        emit layoutChanged();
        return index(idx, 0);
    }

    QModelIndexList oldPersistentList = persistentIndexList();

    KrSort::Sorter sorter(createSorter());

    const bool isDummy = fileitem == _dummyFileItem;
    const int insertIndex = sorter.insertIndex(fileitem, isDummy, customSortData(fileitem));
    if (insertIndex != _fileItems.count())
        _fileItems.insert(insertIndex, fileitem);
    else
        _fileItems.append(fileitem);

    for (int i = insertIndex; i < _fileItems.count(); ++i) {
        updateIndices(_fileItems[i], i);
    }

    QModelIndexList newPersistentList;
    foreach (const QModelIndex &mndx, oldPersistentList) {
        int newRow = mndx.row();
        if (newRow >= insertIndex)
            newRow++;
        newPersistentList << index(newRow, mndx.column());
    }

    changePersistentIndexList(oldPersistentList, newPersistentList);
    emit layoutChanged();

    return index(insertIndex, 0);
}

void ListModel::removeItem(FileItem *fileItem)
{
    const int rowToRemove = _fileItems.indexOf(fileItem);
    if (rowToRemove < 0)
        return;

    beginRemoveRows(QModelIndex(), rowToRemove, rowToRemove);

    _fileItems.removeAt(rowToRemove);
    _dateTaken.remove(fileItem->getUrl().toLocalFile());
    _ratings.remove(fileItem->getUrl().toLocalFile());
    queuePhotoFacts();
    // a changed file comes back as a new item: read again (the reader's cache knows the size and time)
    _fileFacts.remove(fileItem->getUrl().toLocalFile());
    _factsAsked.remove(fileItem->getUrl().toLocalFile());

    _fileItemNdx.remove(fileItem);
    _nameNdx.remove(fileItem->getName());
    _urlNdx.remove(fileItem->getUrl());

    // update indices for fileItems following the removed fileitem
    for (int i = rowToRemove; i < _fileItems.count(); i++) {
        updateIndices(_fileItems[i], i);
    }

    endRemoveRows();
}

QVariant ListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    // ignore anything that's not display, and not horizontal
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal)
        return QVariant();

    switch (section) {
    case KrViewProperties::Name: return i18nc("File property", "Name");
    case KrViewProperties::Ext: return i18nc("File property", "Ext");
    case KrViewProperties::Size: return i18nc("File property", "Size");
    case KrViewProperties::Type: return i18nc("File property", "Type");
    case KrViewProperties::Modified: return i18nc("File property", "Modified");
    case KrViewProperties::Changed: return i18nc("File property", "Changed");
    case KrViewProperties::Accessed: return i18nc("File property", "Accessed");
    case KrViewProperties::DateTaken: return i18nc("File property", "Date Taken");
    case KrViewProperties::Rating: return i18nc("File property", "Rating");
    case KrViewProperties::Dimensions: return i18nc("File property", "Dimensions");
    case KrViewProperties::Duration: return i18nc("File property", "Duration");
    case KrViewProperties::Pages: return i18nc("File property", "Pages");
    case KrViewProperties::Artist: return i18nc("File property", "Artist");
    case KrViewProperties::Album: return i18nc("File property", "Album");
    case KrViewProperties::Camera: return i18nc("File property", "Camera");
    case KrViewProperties::Folder: return i18nc("File property: where a search result is", "Folder");
    case KrViewProperties::Permissions: return i18nc("File property", "Perms");
    case KrViewProperties::KrPermissions: return i18nc("File property", "rwx");
    case KrViewProperties::Owner: return i18nc("File property", "Owner");
    case KrViewProperties::Group: return i18nc("File property", "Group");
    }
    return QString();
}

const KrViewProperties *ListModel::properties() const
{
    return _view->properties();
}

FileItem *ListModel::fileItemAt(const QModelIndex &index)
{
    if (!index.isValid() || index.row() < 0 || index.row() >= _fileItems.count())
        return nullptr;
    return _fileItems[ index.row()];
}

const QModelIndex & ListModel::fileItemIndex(const FileItem *fileitem)
{
    return _fileItemNdx[ const_cast<FileItem *>(fileitem) ];
}

const QModelIndex & ListModel::nameIndex(const QString & st)
{
    return _nameNdx[ st ];
}

Qt::ItemFlags ListModel::flags(const QModelIndex & index) const
{
    Qt::ItemFlags flags = QAbstractListModel::flags(index);

    if (!index.isValid())
        return flags;

    if (index.row() >= rowCount())
        return flags;
    FileItem *fileitem = _fileItems.at(index.row());
    if (fileitem == _dummyFileItem) {
        flags = (flags & (~Qt::ItemIsSelectable)) | Qt::ItemIsDropEnabled;
    } else
        flags = flags | Qt::ItemIsEditable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
    return flags;
}

Qt::SortOrder ListModel::lastSortDir() const
{
    return (properties()->sortOptions & KrViewProperties::Descending) ?
                Qt::DescendingOrder : Qt::AscendingOrder;
}

int ListModel::lastSortOrder() const
{
    return properties()->sortColumn;
}

QString ListModel::nameWithoutExtension(const FileItem *fileItem, bool checkEnabled) const
{
    // Panero (FM-2): a search result shows its name; its folder is in the Folder column
    const QString fileItemName = KrView::shownName(fileItem);
    if ((checkEnabled && !_extensionEnabled) || fileItem->isDir())
        return fileItemName;
    // check if the file has an extension
    int loc = fileItemName.lastIndexOf('.');
    // avoid mishandling of .bashrc and friend
    // and virtfs / search result names like "/dir/.file" which would become "/dir/"
    if (loc > 0 && fileItemName.lastIndexOf('/') < loc) {
        // check if it has one of the predefined 'atomic extensions'
        for (const auto & atomicExtension : properties()->atomicExtensions) {
            if (fileItemName.endsWith(atomicExtension) && fileItemName != atomicExtension) {
                loc = fileItemName.length() - atomicExtension.length();
                break;
            }
        }
    } else
        return fileItemName;
    return fileItemName.left(loc);
}

const QModelIndex &ListModel::indexFromUrl(const QUrl &url)
{
    return _urlNdx[url];
}

void ListModel::setDateTakenVisible(bool visible)
{
    if (_dateTakenVisible == visible)
        return;
    _dateTakenVisible = visible;
    queuePhotoFacts();
}

void ListModel::setRatingVisible(bool visible)
{
    if (_ratingVisible == visible)
        return;
    _ratingVisible = visible;
    queuePhotoFacts();
}

void ListModel::queuePhotoFacts()
{
    if (_cancelPhotoFacts)
        _cancelPhotoFacts->store(true);
    if (_dateTakenVisible || _ratingVisible || lastSortOrder() == KrViewProperties::DateTaken || lastSortOrder() == KrViewProperties::Rating)
        _photoFactsTimer.start();
    else
        _photoFactsTimer.stop();
}

void ListModel::loadPhotoFacts()
{
    if (_photoFactsRunning)
        return;
    struct Photo {
        QString path;
        qint64 size;
        qint64 modifiedSeconds;
    };
    QVector<Photo> photos;
    for (const FileItem *file : qAsConst(_fileItems)) {
        if (file->isDir() || !file->getUrl().isLocalFile())
            continue;
        const QString path = file->getUrl().toLocalFile();
        if (PaneroImageDecoder::supportsPath(path))
            photos.append({path, qint64(file->getSize()), qint64(file->getModificationTime())});
    }

    _photoFactsRunning = true;
    _cancelPhotoFacts = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = _cancelPhotoFacts;
    _photoFactsTask.setFuture(QtConcurrent::run([photos, cancelled]() {
        PhotoFacts results;
        for (const Photo &photo : photos) {
            if (cancelled->load())
                break;
            const auto facts = PaneroImageMetadata::factsForListing(photo.path, photo.size, photo.modifiedSeconds);
            if (facts.capture.isValid())
                results.times.insert(photo.path, facts.capture);
            if (facts.rating > 0)
                results.ratings.insert(photo.path, facts.rating);
        }
        return results;
    }));
}

void ListModel::setFactColumnVisible(int column, bool visible)
{
    if (!isFactColumn(column))
        return;
    const int bit = 1 << (column - KrViewProperties::Dimensions);
    const int columns = visible ? (_factColumns | bit) : (_factColumns & ~bit);
    if (columns == _factColumns)
        return;
    _factColumns = columns;
    queueFileFacts();
}

void ListModel::setVisibleRows(int first, int last)
{
    if (first == _visibleFirst && last == _visibleLast)
        return;
    _visibleFirst = first;
    _visibleLast = last;
    queueFileFacts();
}

void ListModel::queueFileFacts()
{
    if ((_factColumns != 0 || isFactColumn(lastSortOrder())) && PaneroFileFacts::available() && rowCount() > 0)
        _fileFactsTimer.start();
    else
        _fileFactsTimer.stop();
}

void ListModel::loadFileFacts()
{
    if (_fileFactsRunning)
        return; // queued again when it ends
    // the rows on screen and a page around them; every row while sorted by a metadata column
    constexpr int Margin = 40;
    int first = 0;
    int last = rowCount() - 1;
    if (!isFactColumn(lastSortOrder())) {
        if (_visibleLast < 0) {
            last = qMin(last, Margin * 2); // not told yet: the first screen
        } else {
            first = qMax(0, _visibleFirst - Margin);
            last = qMin(last, _visibleLast + Margin);
        }
    }
    struct Job {
        QString path;
        qint64 size;
        qint64 modified;
    };
    QVector<Job> jobs;
    for (int row = first; row <= last; ++row) {
        const FileItem *file = _fileItems.at(row);
        if (file == _dummyFileItem || file->isDir() || !file->getUrl().isLocalFile())
            continue;
        const QString path = file->getUrl().toLocalFile();
        if (_factsAsked.contains(path))
            continue;
        // never on cloud or network paths (D-018); other kinds have nothing to show
        if (PaneroSlowPaths::isSlowPath(path) || !PaneroFileFacts::mayHaveFacts(path)) {
            _factsAsked.insert(path);
            continue;
        }
        Job job;
        job.path = path;
        job.size = qint64(file->getSize());
        job.modified = qint64(file->getModificationTime());
        jobs.append(job);
    }
    if (jobs.isEmpty())
        return;
    _fileFactsRunning = true;
    _cancelFileFacts = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = _cancelFileFacts;
    _fileFactsTask.setFuture(QtConcurrent::run([jobs, cancelled]() {
        FactsList read;
        for (const Job &job : jobs) {
            if (cancelled->load())
                break;
            read.append(qMakePair(job.path, PaneroFileFacts::read(job.path, job.size, job.modified)));
        }
        return read;
    }));
}

QVariant ListModel::factValue(const FileItem *file, int column) const
{
    const auto facts = _fileFacts.constFind(file->getUrl().toLocalFile());
    if (facts == _fileFacts.cend())
        return {};
    switch (column) {
    case KrViewProperties::Dimensions:
        return facts->width > 0 ? QVariant(qint64(facts->width) * facts->height) : QVariant();
    case KrViewProperties::Duration:
        return facts->duration > 0 ? QVariant(facts->duration) : QVariant();
    case KrViewProperties::Pages:
        return facts->pages > 0 ? QVariant(facts->pages) : QVariant();
    case KrViewProperties::Artist:
        return facts->artist.isEmpty() ? QVariant() : QVariant(facts->artist);
    case KrViewProperties::Album:
        return facts->album.isEmpty() ? QVariant() : QVariant(facts->album);
    case KrViewProperties::Camera:
        return facts->camera.isEmpty() ? QVariant() : QVariant(facts->camera);
    }
    return {};
}

QVariant ListModel::customSortData(FileItem *file) const
{
    if (isFactColumn(lastSortOrder()))
        return factValue(file, lastSortOrder());
    if (lastSortOrder() == KrViewProperties::DateTaken)
        return QVariant::fromValue(_dateTaken.value(file->getUrl().toLocalFile()));
    if (lastSortOrder() == KrViewProperties::Rating)
        return _ratings.value(file->getUrl().toLocalFile(), 0);
    return {};
}

KrSort::Sorter ListModel::createSorter()
{
    KrSort::Sorter sorter(_fileItems.count(), properties(), lessThanFunc(), greaterThanFunc());
    for(int i = 0; i < _fileItems.count(); i++)
        sorter.addItem(_fileItems[i], _fileItems[i] == _dummyFileItem, i, customSortData(_fileItems[i]));
    return sorter;
}

void ListModel::updateIndices(FileItem *file, int i)
{
    _fileItemNdx[file] = index(i, 0);
    _nameNdx[file->getName()] = index(i, 0);
    _urlNdx[file->getUrl()] = index(i, 0);
}

QString ListModel::toolTipText(FileItem *fileItem) const
{
    //"<p style='white-space:pre'>"; // disable automatic word-wrap
    QString text = "<b>" + fileItem->getName() + "</b><hr>";
    if (fileItem->getUISize() != (KIO::filesize_t)-1) {
        const QString size = KrView::sizeText(properties(), fileItem->getUISize());
        text += i18n("Size: %1", size) + "<br>";
    }
    text += i18nc("File property", "Type: %1", KrView::mimeTypeText(fileItem));
    text += "<br>" + i18nc("File property", "Modified: %1", dateText(fileItem->getModificationTime()));
    text += "<br>" + i18nc("File property", "Changed: %1", dateText(fileItem->getChangeTime()));
    text += "<br>" + i18nc("File property", "Last Access: %1", dateText(fileItem->getAccessTime()));
    text += "<br>" + i18nc("File property", "Permissions: %1",
            KrView::permissionsText(properties(), fileItem));
    text += "<br>" + i18nc("File property", "Owner: %1", fileItem->getOwner());
    text += "<br>" + i18nc("File property", "Group: %1", fileItem->getGroup());
    if (fileItem->isSymLink()) {
        KLocalizedString ls;
        if (fileItem->isBrokenLink())
            ls = ki18nc("File property; broken symbolic link", "Link to: %1 - (broken)");
        else
            ls = ki18nc("File property", "Link to: %1");
        text += "<br>" + ls.subs(fileItem->getSymDest()).toString();
    }
    return text;
}

QString ListModel::dateText(time_t time)
{
    if (time == -1) {
        // unknown time
        return QString();
    }
    struct tm* t = localtime((time_t *) & time);

    const QDateTime dateTime(QDate(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday),
                             QTime(t->tm_hour, t->tm_min));
    return QLocale().toString(dateTime, QLocale::ShortFormat);
}
