/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroquickviewpane.h"

#include "../ToolKit/panerochooserpreview.h"
#include "paneroquickview.h"

#include <QDateTime>
#include <QUrl>

namespace
{
class Preview : public PaneroChooserPreview
{
public:
    QWidget *create(QWidget *parent, const std::function<void()> &closed) override
    {
        auto *view = new PaneroQuickView(parent);
        view->setOnlyShows();
        QObject::connect(view, &PaneroQuickView::closeRequested, view, closed);
        return view;
    }
    void show(QWidget *pane, const File &file) override
    {
        PaneroQuickView::Item item;
        if (!file.path.isEmpty()) {
            item.url = QUrl::fromLocalFile(file.path);
            item.name = item.url.fileName();
            item.iconName = file.icon;
            item.isDir = file.dir;
            item.size = file.dir ? -1 : file.size;
            if (file.modified > 0)
                item.modified = QDateTime::fromSecsSinceEpoch(file.modified);
        }
        view(pane)->showItem(item);
    }
    bool isWaiting(const QWidget *pane) const override
    {
        return view(pane)->waitingForLoad();
    }
    void load(QWidget *pane) override
    {
        view(pane)->loadNow();
    }
    void focusContent(QWidget *pane) override
    {
        view(pane)->focusContent();
    }
    bool wantsEscape(const QWidget *pane) const override
    {
        return view(pane)->wantsEscape();
    }

private:
    static PaneroQuickView *view(QWidget *pane)
    {
        return static_cast<PaneroQuickView *>(pane);
    }
    static const PaneroQuickView *view(const QWidget *pane)
    {
        return static_cast<const PaneroQuickView *>(pane);
    }
};
}

void PaneroQuickViewPane::install()
{
    if (!PaneroChooserPreview::instance())
        PaneroChooserPreview::setInstance(new Preview); // as long as the program runs
}
