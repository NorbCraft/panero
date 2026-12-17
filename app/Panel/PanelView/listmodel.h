/*
    SPDX-FileCopyrightText: 2002 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2002 Rafi Yanai <yanai@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LISTMODEL_H
#define LISTMODEL_H

// QtCore
#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QTimer>
#include <atomic>
#include <memory>
// QtGui
#include <QFont>

#include "krsort.h"
#include "krviewproperties.h"
#include "../../ImageViewer/paneroimagemetadata.h"
#include "../../FileSystem/panerofilefacts.h"

#include <QHash>
#include <QSet>
#include <QVector>

class FileItem;
class KrInterView;

/**
 * @brief The list model for all panel views.
 */
class ListModel: public QAbstractListModel
{
public:
    /// Extra data roles used by Panero's item painting
    enum PaneroRoles {
        MarkedRole = Qt::UserRole + 100, ///< bool: the item is marked (persistent selection)
        ActivePanelRole,                 ///< bool: the view belongs to the active panel
        HiddenRole                       ///< bool: a hidden file or folder (".name"), drawn faded (D-024)
    };

    Q_OBJECT

public:
    explicit ListModel(KrInterView *);
    ~ListModel() override;

    inline bool ready() const {
        return _ready;
    }
    void populate(const QList<FileItem*> &files, FileItem *dummy);
    QModelIndex addItem(FileItem *);
    void removeItem(FileItem *);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const  override;
    QVariant data(const QModelIndex &index, int role) const  override;
    bool setData(const QModelIndex & index, const QVariant & value, int role = Qt::EditRole)  override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const  override;
    void setExtensionEnabled(bool exten) {
        _extensionEnabled = exten;
    }
    const KrViewProperties * properties() const;
    void sort() {
        sort(lastSortOrder(), lastSortDir());
    }
    void clear(bool emitLayoutChanged = true);
    QList<FileItem*> fileItems() {
        return _fileItems;
    }
    FileItem * fileItemAt(const QModelIndex &index);
    FileItem *dummyFileItem() const {
        return _dummyFileItem;
    }
    const QModelIndex & fileItemIndex(const FileItem *);
    const QModelIndex & nameIndex(const QString &);
    const QModelIndex & indexFromUrl(const QUrl &url);
    Qt::ItemFlags flags(const QModelIndex & index) const override;
    void emitChanged() {
        emit layoutChanged();
    }
    Qt::SortOrder lastSortDir() const;
    int lastSortOrder() const;
    /// Panero thumbnails grid: centred tile labels, no row striping
    void setThumbnailMode(bool thumbnails) {
        _thumbnailMode = thumbnails;
    }
    void setAlternatingTable(bool altTable) {
        _alternatingTable = altTable;
    }
    void setDateTakenVisible(bool visible);
    void setRatingVisible(bool visible);
    /// Panero (FM-5): a metadata column (Dimensions … Camera) is shown or hidden.
    void setFactColumnVisible(int column, bool visible);
    /// The rows on screen (the detailed view): their metadata is read first.
    void setVisibleRows(int first, int last);
    /// Panero (FM-2): the rows are search results from several folders (the Folder column).
    bool hasPlaces() const
    {
        return _hasPlaces;
    }
    static bool isFactColumn(int column)
    {
        return column >= KrViewProperties::Dimensions && column <= KrViewProperties::Camera;
    }

public slots:
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

protected:
    KrSort::LessThanFunc lessThanFunc() {
        return KrSort::itemLessThan;
    }
    KrSort::LessThanFunc greaterThanFunc() const {
        return KrSort::itemGreaterThan;
    }
    QVariant customSortData(FileItem *file) const;
    KrSort::Sorter createSorter();
    QString nameWithoutExtension(const FileItem * fileitem, bool checkEnabled = true) const;

private:
    void updateIndices(FileItem *file, int index);
    QString toolTipText(FileItem *fileItem) const;
    static QString dateText(time_t time);
    /// The date taken and the rating of the photos (Panero, PH-4/PH-7),
    /// read on a worker while one of their columns shows or sorts.
    void queuePhotoFacts();
    void loadPhotoFacts();
    using CaptureTimes = QHash<QString, PaneroImageMetadata::CaptureTime>;
    using Ratings = QHash<QString, int>;
    struct PhotoFacts {
        CaptureTimes times;
        Ratings ratings;
    };
    CaptureTimes _dateTaken;
    Ratings _ratings;
    QFutureWatcher<PhotoFacts> _photoFactsTask;
    QTimer _photoFactsTimer;
    std::shared_ptr<std::atomic_bool> _cancelPhotoFacts;
    bool _dateTakenVisible = false;
    bool _ratingVisible = false;
    bool _photoFactsRunning = false;

    /// The metadata columns (FM-5): read on a worker for the rows on screen and a
    /// page around them (every row while sorted by one of them); never on cloud or
    /// network paths.
    void queueFileFacts();
    void loadFileFacts();
    QVariant factValue(const FileItem *file, int column) const;
    using FactsList = QVector<QPair<QString, PaneroFileFacts::Facts>>;
    QHash<QString, PaneroFileFacts::Facts> _fileFacts;
    QSet<QString> _factsAsked; ///< read (with or without facts) or never to be read
    QFutureWatcher<FactsList> _fileFactsTask;
    QTimer _fileFactsTimer;
    std::shared_ptr<std::atomic_bool> _cancelFileFacts;
    int _factColumns = 0; ///< a bit per visible metadata column
    bool _hasPlaces = false;
    int _visibleFirst = 0;
    int _visibleLast = -1; ///< -1: not told yet (the first screen is read)
    bool _fileFactsRunning = false;

    QList<FileItem*>               _fileItems;
    QHash<FileItem *, QModelIndex> _fileItemNdx;
    QHash<QString, QModelIndex> _nameNdx;
    QHash<QUrl, QModelIndex>    _urlNdx;
    bool                        _extensionEnabled;
    KrInterView                 * _view;
    FileItem *                     _dummyFileItem;
    bool                        _ready;
    QFont                       _defaultFont;
    bool                        _justForSizeHint;
    bool                        _alternatingTable;
    bool                        _thumbnailMode = false;
};

#endif // __listmodel__
