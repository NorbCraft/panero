/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPAGES_H
#define PANEROPDFPAGES_H

#include "paneropdfdocument.h"

#include <QAbstractListModel>
#include <QHash>
#include <QListView>
#include <QPixmap>
#include <QSet>

#include <memory>

/**
 * The pages of a PDF as small pictures with their numbers, for the page
 * column (and the Pages mode's grid). A picture is rendered on a worker the
 * first time a view asks for it; the most recently asked come first, so
 * scrolling through a long file renders what is on screen.
 */
class PaneroPdfPageModel : public QAbstractListModel
{
    Q_OBJECT
public:
    PaneroPdfPageModel(int side, QObject *parent);
    void setDocument(const std::shared_ptr<PaneroPdfDocument> &document);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    int side() const { return m_side; }

private:
    void request(int page) const;
    void startNext() const;

    std::shared_ptr<PaneroPdfDocument> m_document;
    int m_side;
    quint64 m_generation = 0;
    mutable QHash<int, QPixmap> m_pictures;
    mutable QList<int> m_queue;
    mutable QSet<int> m_running;
};

/// The page column: page pictures one below the other, the current page
/// highlighted; a click goes to the page.
class PaneroPdfPageColumn : public QListView
{
    Q_OBJECT
public:
    explicit PaneroPdfPageColumn(QWidget *parent = nullptr);
    void setDocument(const std::shared_ptr<PaneroPdfDocument> &document);
    void setCurrentPage(int page);

Q_SIGNALS:
    void pageChosen(int page);

private:
    PaneroPdfPageModel *m_model;
};

#endif // PANEROPDFPAGES_H
