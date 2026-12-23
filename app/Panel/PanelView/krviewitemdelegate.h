/*
    SPDX-FileCopyrightText: 2009 Csaba Karai <cskarai@freemail.hu>
    SPDX-FileCopyrightText: 2009-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef KRVIEWITEMDELEGATE_H
#define KRVIEWITEMDELEGATE_H

// QtWidgets
#include <QItemDelegate>
#include <QPointer>

/// Opacity of hidden files and folders (name and icon), D-024.
constexpr qreal PaneroHiddenOpacity = 0.6;

class KrViewItemDelegate : public QItemDelegate
{
public:
    explicit KrViewItemDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    void drawDisplay(QPainter *painter, const QStyleOptionViewItem &option, const QRect &rect,
                     const QString &text) const override;
    void drawDecoration(QPainter *painter, const QStyleOptionViewItem &option, const QRect &rect,
                        const QPixmap &pixmap) const override;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &sovi,
                          const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;
    bool eventFilter(QObject *object, QEvent *event) override;

    /// Set the next file name selection in the editor.
    void cycleEditorSelection();

    /// Close an open editor; what was typed is not used.
    void dropEditor();

    /// Paint one tile of the thumbnails grid (preview on top, wrapped name below).
    void paintTile(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const;

private:
    /// the index being painted is a hidden file or folder (drawn faded, D-024)
    bool fadedNow() const;
    mutable int _currentlyEdited;
    mutable bool _dontDraw;
    mutable QPointer<QWidget> _editor;
    mutable QModelIndex _paintIndex; ///< index being painted (for drawDecoration/drawDisplay)
    mutable bool _decorationDrawn = false;

    /// Init editor-related members when editor is closed.
    void onEditorClose()
    {
        _currentlyEdited = -1;
        _editor = nullptr;
    }
};

#endif
