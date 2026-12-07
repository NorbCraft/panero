/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
// Round 2 design mockups (Phase 24, planning). Dev only, branch
// mockup/round2, never merged: PANERO_R2_MOCKUP=<name> turns the real viewer
// window into a mockup built from the real widgets, saves a screenshot to
// PANERO_MOCKUP_OUT and quits. Pages come from PANERO_MOCKUP_PAGES
// (page-NN.png), video frames are photos.

#include "paneroimagecanvas.h"
#include "paneroimageviewer.h"
#include "paneroeditwidgets.h"
#include "panerothumbstrip.h"
#include "paneroviewerchrome.h"
#include "paneroviewertoolbar.h"

#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QMenu>
#include <QPainterPath>
#include <QScrollBar>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include <memory>

namespace
{
QIcon themed(const char *name, const char *fallback = nullptr)
{
    QIcon icon = QIcon::fromTheme(QLatin1String(name));
    if (icon.isNull() && fallback)
        icon = QIcon::fromTheme(QLatin1String(fallback));
    return icon;
}

QStringList pageFiles()
{
    QDir dir(qEnvironmentVariable("PANERO_MOCKUP_PAGES"));
    QStringList files;
    for (const QString &name : dir.entryList({QStringLiteral("page-*.png")}, QDir::Files, QDir::Name))
        files << dir.filePath(name);
    return files;
}

QWidget *stretch(QWidget *parent)
{
    auto *gap = new QWidget(parent);
    gap->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    return gap;
}

QWidget *fixedGap(QWidget *parent, int width)
{
    auto *gap = new QWidget(parent);
    gap->setFixedWidth(width);
    return gap;
}

QLabel *timeLabel(const QString &text, QWidget *parent, bool muted = false)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    label->setFont(font);
    if (muted) {
        QPalette p = label->palette();
        p.setColor(QPalette::WindowText, p.color(QPalette::PlaceholderText));
        label->setPalette(p);
    }
    return label;
}

/// A seek bar drawn like the editor's sliders: a thin track, the played
/// part in the accent colour, a round knob.
class SeekBar : public QWidget
{
public:
    SeekBar(double position, QWidget *parent, bool onDark = false)
        : QWidget(parent)
        , m_position(position)
        , m_onDark(onDark)
    {
        setMinimumHeight(22);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF track(6, height() / 2.0 - 2, width() - 12, 4);
        QColor rest = m_onDark ? QColor(255, 255, 255, 70) : palette().color(QPalette::Mid);
        p.setPen(Qt::NoPen);
        p.setBrush(rest);
        p.drawRoundedRect(track, 2, 2);
        QRectF played = track;
        played.setWidth(track.width() * m_position);
        p.setBrush(palette().color(QPalette::Highlight));
        p.drawRoundedRect(played, 2, 2);
        p.setBrush(m_onDark ? QColor(Qt::white) : palette().color(QPalette::Base));
        p.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
        p.drawEllipse(QPointF(played.right(), track.center().y()), 7, 7);
    }

private:
    double m_position;
    bool m_onDark;
};

/// The trim timeline: frame thumbnails, the kept range between two
/// handles, the rest dimmed, the play position.
class TrimTimeline : public QWidget
{
public:
    TrimTimeline(const QImage &frame, QWidget *parent)
        : QWidget(parent)
        , m_frame(frame)
    {
        setMinimumHeight(104);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRect strip(20, 14, width() - 40, 58);
        const int count = 12;
        const double w = strip.width() / double(count);
        QPainterPath clip;
        clip.addRoundedRect(strip, 8, 8);
        p.save();
        p.setClipPath(clip);
        for (int i = 0; i < count; ++i) {
            // Frames: windows moving across one photo, like a slow pan.
            const QImage &img = m_frame;
            const int sw = img.width() / 3;
            const int sx = int((img.width() - sw) * (i / double(count - 1)));
            const QRect source(sx, img.height() / 4, sw, int(sw * strip.height() / w));
            p.drawImage(QRectF(strip.left() + i * w, strip.top(), w + 1, strip.height()), img, source);
        }
        const double from = 0.25, to = 0.72;
        const QRectF kept(strip.left() + strip.width() * from, strip.top(), strip.width() * (to - from), strip.height());
        p.fillRect(QRectF(strip.left(), strip.top(), kept.left() - strip.left(), strip.height()), QColor(0, 0, 0, 150));
        p.fillRect(QRectF(kept.right(), strip.top(), strip.right() - kept.right(), strip.height()), QColor(0, 0, 0, 150));
        p.restore();
        const QColor accent = palette().color(QPalette::Highlight);
        p.setPen(QPen(accent, 3));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(kept.adjusted(1.5, 1.5, -1.5, -1.5), 6, 6);
        for (double x : {kept.left(), kept.right()}) {
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            p.drawRoundedRect(QRectF(x - 7, strip.top() - 4, 14, strip.height() + 8), 5, 5);
            p.setBrush(Qt::white);
            p.drawRoundedRect(QRectF(x - 1.5, strip.center().y() - 10, 3, 20), 1.5, 1.5);
        }
        const double play = strip.left() + strip.width() * 0.41;
        p.setPen(QPen(Qt::white, 2));
        p.drawLine(QPointF(play, strip.top() - 6), QPointF(play, strip.bottom() + 6));
        p.setPen(palette().color(QPalette::WindowText));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 0.9);
        p.setFont(f);
        p.drawText(QRectF(kept.left() - 60, strip.bottom() + 6, 120, 16), Qt::AlignCenter, QStringLiteral("0:12.4"));
        p.drawText(QRectF(kept.right() - 60, strip.bottom() + 6, 120, 16), Qt::AlignCenter, QStringLiteral("0:47.0"));
    }

private:
    QImage m_frame;
};

QToolButton *flatButton(QWidget *parent, const QIcon &icon, const QString &text, Qt::ToolButtonStyle style = Qt::ToolButtonIconOnly)
{
    auto *action = new QAction(icon, text, parent);
    if (style == Qt::ToolButtonIconOnly)
        return new PaneroFlatButton(action, parent);
    // Labelled like Edit's Cancel (the viewer's flat() helper).
    auto *button = new QToolButton(parent);
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    button->setIconSize(QSize(20, 20));
    button->setToolButtonStyle(style);
    return button;
}

/// The player's controls in one row; on a dark floating panel for B.
QWidget *playerControls(QWidget *parent, bool floating)
{
    QWidget *row = floating ? static_cast<QWidget *>(new PaneroFloatingPanel(parent, 14)) : new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(floating ? 14 : 16, floating ? 8 : 6, floating ? 14 : 16, floating ? 8 : 8);
    layout->setSpacing(8);
    layout->addWidget(flatButton(row, themed("media-skip-backward"), QStringLiteral("Previous")));
    layout->addWidget(flatButton(row, themed("media-playback-pause"), QStringLiteral("Pause")));
    layout->addWidget(flatButton(row, themed("media-skip-forward"), QStringLiteral("Next")));
    layout->addWidget(fixedGap(row, 6));
    layout->addWidget(timeLabel(QStringLiteral("12:40"), row));
    layout->addWidget(new SeekBar(0.264, row), 1);
    layout->addWidget(timeLabel(QStringLiteral("48:03"), row, true));
    layout->addWidget(fixedGap(row, 6));
    layout->addWidget(flatButton(row, themed("audio-volume-high"), QStringLiteral("Volume")));
    layout->addWidget(flatButton(row, themed("media-view-subtitles-symbolic", "media-view-subtitles"), QStringLiteral("Subtitles")));
    layout->addWidget(flatButton(row, themed("view-fullscreen"), QStringLiteral("Full Screen")));
    layout->addWidget(flatButton(row, themed("view-more-symbolic", "overflow-menu"), QStringLiteral("More")));
    return row;
}
} // namespace

void PaneroImageViewer::runMockup(const QString &name)
{
    using Group = PaneroViewerToolbar::Group;
    resize(1440, 900);
    auto header = [this](const QStringList &order) {
        m_toolbar->hide();
        auto *bar = new PaneroViewerToolbar(this);
        bar->setDefaultOrder(order);
        addToolBar(Qt::TopToolBarArea, bar);
        return bar;
    };
    auto accent = [](PaneroViewerToolbar *bar, const char *id, Group group, const QIcon &icon, const QString &text) {
        auto *action = new QAction(icon, text, bar);
        auto *button = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, bar);
        button->setDefaultAction(action);
        button->follow(bar);
        bar->addWidgetCommand(QLatin1String(id), group, icon, text, button);
    };
    auto menuButton = [](PaneroViewerToolbar *bar, const char *id, Group group, const QIcon &icon, const QString &text) {
        auto *action = new QAction(icon, text, bar);
        auto *button = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, bar);
        button->setDefaultAction(action);
        button->setMenu(new QMenu(button));
        button->setPopupMode(QToolButton::InstantPopup);
        button->follow(bar);
        bar->addWidgetCommand(QLatin1String(id), group, icon, text, button);
    };
    auto statusTexts = std::make_shared<QStringList>();
    auto status = [this, statusTexts](const QString &nameText, const QString &detail) {
        m_statusName->setText(nameText);
        m_statusDetail->setText(detail);
        *statusTexts = QStringList{nameText, detail};
    };

    const bool pdf = name.startsWith(QLatin1String("pdf"));
    if (pdf) {
        auto *bar = header({QStringLiteral("outline"), QStringLiteral("previous"), QStringLiteral("next"), QStringLiteral("page"),
                            QStringLiteral("space"), QStringLiteral("search"), QStringLiteral("zoom"), QStringLiteral("full-screen"),
                            QStringLiteral("pages"), QStringLiteral("sign"), QStringLiteral("print"), QStringLiteral("info")});
        auto *outline = bar->addCommand(QStringLiteral("outline"), Group::Folder, themed("view-sidetree"), QStringLiteral("Contents"));
        outline->setCheckable(true);
        outline->setChecked(name == QLatin1String("pdf-b"));
        bar->addCommand(QStringLiteral("previous"), Group::Folder, themed("go-up"), QStringLiteral("Previous Page"));
        bar->addCommand(QStringLiteral("next"), Group::Folder, themed("go-down"), QStringLiteral("Next Page"));
        auto *page = new QLabel(QStringLiteral("  3 of 6  "), bar);
        bar->addWidgetCommand(QStringLiteral("page"), Group::Folder, QIcon(), QStringLiteral("Page"), page);
        bar->addSpaceCommand();
        auto *search = new QLineEdit(bar);
        search->setPlaceholderText(QStringLiteral("Search in document"));
        search->addAction(themed("edit-find"), QLineEdit::LeadingPosition);
        search->setFixedWidth(230);
        bar->addWidgetCommand(QStringLiteral("search"), Group::Viewing, themed("edit-find"), QStringLiteral("Search"), search);
        auto *zoomAction = new QAction(QStringLiteral("Fit Width"), bar);
        auto *zoom = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, bar);
        zoom->setDefaultAction(zoomAction);
        zoom->setMenu(new QMenu(zoom));
        zoom->setPopupMode(QToolButton::InstantPopup);
        zoom->applyStyle(Qt::ToolButtonTextOnly);
        bar->addWidgetCommand(QStringLiteral("zoom"), Group::Viewing, QIcon(), QStringLiteral("Zoom"), zoom);
        bar->addCommand(QStringLiteral("full-screen"), Group::Viewing, themed("view-fullscreen"), QStringLiteral("Full Screen"));
        accent(bar, "pages", Group::Changing, themed("view-pages-overview"), QStringLiteral("Pages"));
        bar->addCommand(QStringLiteral("sign"), Group::Changing, themed("document-edit-sign"), QStringLiteral("Fill & Sign"));
        menuButton(bar, "print", Group::Changing, themed("document-print"), QStringLiteral("Print"));
        bar->addCommand(QStringLiteral("info"), Group::Details, themed("dialog-information"), QStringLiteral("Info"));
        bar->restoreCommands();
        status(QStringLiteral("Coast trip 2026.pdf"), QStringLiteral("Page 3 of 6 · A4 · 2.4 MB"));
    }

    if (name == QLatin1String("pdf-a")) {
        m_strip->hide();
        auto *list = new QListWidget(centralWidget());
        list->setViewMode(QListView::IconMode);
        list->setFlow(QListView::LeftToRight);
        list->setWrapping(false);
        list->setIconSize(QSize(64, 90));
        list->setSpacing(6);
        list->setFrameShape(QFrame::NoFrame);
        list->setMovement(QListView::Static);
        list->setFixedHeight(128);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        const QStringList pages = pageFiles();
        for (int i = 0; i < pages.size(); ++i)
            new QListWidgetItem(QIcon(QPixmap(pages[i])), QString::number(i + 1), list);
        if (pages.size() > 2)
            list->setCurrentRow(2);
        if (auto *layout = qobject_cast<QVBoxLayout *>(centralWidget()->layout()))
            layout->insertWidget(layout->indexOf(m_strip), list);
    }
    if (name == QLatin1String("pdf-b") || name == QLatin1String("pages")) {
        const QStringList pages = pageFiles();
        if (name == QLatin1String("pdf-b")) {
            m_strip->hide();
            // The page column on the left.
            auto *dock = new QDockWidget(this);
            dock->setTitleBarWidget(new QWidget(dock));
            dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
            auto *list = new QListWidget(dock);
            list->setViewMode(QListView::IconMode);
            list->setFlow(QListView::TopToBottom);
            list->setWrapping(false);
            list->setIconSize(QSize(120, 170));
            list->setSpacing(8);
            list->setFrameShape(QFrame::NoFrame);
            list->setMovement(QListView::Static);
            for (int i = 0; i < pages.size(); ++i)
                new QListWidgetItem(QIcon(QPixmap(pages[i])), QString::number(i + 1), list);
            if (pages.size() > 2)
                list->setCurrentRow(2);
            list->setFixedWidth(170);
            dock->setWidget(list);
            addDockWidget(Qt::LeftDockWidgetArea, dock);
            // Continuous pages in the middle.
            auto *scroll = new QScrollArea(m_modes);
            scroll->setFrameShape(QFrame::NoFrame);
            auto *column = new QWidget(scroll);
            QPalette back = column->palette();
            back.setColor(QPalette::Window, back.color(QPalette::Window).darker(m_statusName->palette().color(QPalette::Window).lightness() > 128 ? 106 : 80));
            column->setPalette(back);
            column->setAutoFillBackground(true);
            auto *v = new QVBoxLayout(column);
            v->setContentsMargins(0, 18, 0, 18);
            v->setSpacing(18);
            for (int i = 1; i < pages.size() && i < 4; ++i) {
                auto *label = new QLabel(column);
                label->setPixmap(QPixmap(pages[i]).scaledToWidth(860, Qt::SmoothTransformation));
                label->setAlignment(Qt::AlignHCenter);
                v->addWidget(label);
            }
            scroll->setWidget(column);
            scroll->setWidgetResizable(true);
            m_modes->addWidget(scroll);
            m_modes->setCurrentWidget(scroll);
            QTimer::singleShot(300, scroll, [scroll]() { scroll->verticalScrollBar()->setValue(1215); });
        } else {
            // Pages mode: the mode bar and a grid of pages.
            m_toolbar->hide();
            auto *modeBar = new QToolBar(this);
            modeBar->setMovable(false);
            modeBar->setContentsMargins(6, 2, 6, 2);
            addToolBar(Qt::TopToolBarArea, modeBar);
            modeBar->addWidget(flatButton(modeBar, themed("edit-undo"), QStringLiteral("Undo")));
            modeBar->addWidget(flatButton(modeBar, themed("edit-redo"), QStringLiteral("Redo")));
            modeBar->addWidget(stretch(modeBar));
            const std::pair<const char *, const char *> tools[] = {{"object-rotate-left", "Rotate Left"}, {"object-rotate-right", "Rotate Right"},
                                                                     {"user-trash", "Delete"}, {"document-export", "Extract…"},
                                                                     {"list-add", "Insert…"}, {"edit-cut", "Split…"}};
            for (const auto &[icon, text] : tools)
                modeBar->addWidget(flatButton(modeBar, themed(icon), QString::fromUtf8(text), Qt::ToolButtonTextBesideIcon));
            modeBar->addWidget(stretch(modeBar));
            modeBar->addWidget(flatButton(modeBar, themed("dialog-cancel"), QStringLiteral("Cancel"), Qt::ToolButtonTextBesideIcon));
            auto *done = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, modeBar);
            done->setDefaultAction(new QAction(QStringLiteral("Save"), done));
            modeBar->addWidget(done);
            m_strip->hide();
            auto *grid = new QListWidget(m_modes);
            grid->setViewMode(QListView::IconMode);
            grid->setIconSize(QSize(190, 268));
            grid->setGridSize(QSize(236, 320));
            grid->setSpacing(12);
            grid->setFrameShape(QFrame::NoFrame);
            grid->setMovement(QListView::Snap);
            grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
            grid->setResizeMode(QListView::Adjust);
            for (int i = 0; i < pages.size(); ++i)
                new QListWidgetItem(QIcon(QPixmap(pages[i])), QString::number(i + 1), grid);
            for (int i : {3, 4})
                if (i < grid->count())
                    grid->item(i)->setSelected(true);
            m_modes->addWidget(grid);
            m_modes->setCurrentWidget(grid);
            status(QStringLiteral("Coast trip 2026.pdf · Pages"), QStringLiteral("6 pages · 2 selected · drag to move them"));
        }
    }

    const bool player = name.startsWith(QLatin1String("player")) || name == QLatin1String("trim");
    if (player) {
        QPalette dark = m_pages->palette();
        dark.setColor(QPalette::Window, Qt::black);
        dark.setColor(QPalette::Base, Qt::black);
        for (QWidget *w : std::initializer_list<QWidget *>{m_pages, m_canvas, m_canvas->viewport()}) {
            w->setPalette(dark);
            w->setAutoFillBackground(true);
        }
        status(QStringLiteral("VID_20260712_coast.mp4"), QStringLiteral("2 of 5 · 48:03 · 1920 × 1080 · 1.1 GB"));
    }
    if (name == QLatin1String("player-a") || name == QLatin1String("player-b")) {
        auto *bar = header({QStringLiteral("previous"), QStringLiteral("next"), QStringLiteral("mark"), QStringLiteral("delete"),
                            QStringLiteral("space"), QStringLiteral("trim"), QStringLiteral("frame"), QStringLiteral("open-in"),
                            QStringLiteral("info")});
        bar->addCommand(QStringLiteral("previous"), Group::Folder, themed("go-previous"), QStringLiteral("Previous"));
        bar->addCommand(QStringLiteral("next"), Group::Folder, themed("go-next"), QStringLiteral("Next"));
        bar->addCommand(QStringLiteral("mark"), Group::Sorting, themed("checkbox", "emblem-checked"), QStringLiteral("Mark"));
        bar->addCommand(QStringLiteral("delete"), Group::Sorting, themed("user-trash"), QStringLiteral("Trash"));
        bar->addSpaceCommand();
        accent(bar, "trim", Group::Changing, themed("edit-cut"), QStringLiteral("Trim"));
        bar->addCommand(QStringLiteral("frame"), Group::Changing, themed("camera-photo"), QStringLiteral("Save Frame"));
        menuButton(bar, "open-in", Group::Changing, themed("document-share"), QStringLiteral("Open In"));
        bar->addCommand(QStringLiteral("info"), Group::Details, themed("dialog-information"), QStringLiteral("Info"));
        bar->restoreCommands();
        auto *central = centralWidget();
        auto *layout = qobject_cast<QVBoxLayout *>(central->layout());
        if (name == QLatin1String("player-a")) {
            if (layout)
                layout->insertWidget(layout->indexOf(m_strip), playerControls(central, false));
        } else {
            auto *panel = playerControls(m_pages, true);
            panel->setFixedWidth(760);
            panel->adjustSize();
            QTimer::singleShot(200, panel, [this, panel]() {
                panel->move((m_pages->width() - panel->width()) / 2, m_pages->height() - panel->height() - 22);
                panel->show();
                panel->raise();
            });
        }
    }
    if (name == QLatin1String("trim")) {
        m_toolbar->hide();
        auto *modeBar = new QToolBar(this);
        modeBar->setMovable(false);
        modeBar->setContentsMargins(6, 2, 6, 2);
        addToolBar(Qt::TopToolBarArea, modeBar);
        modeBar->addWidget(flatButton(modeBar, themed("media-playback-start"), QStringLiteral("Play Selection"), Qt::ToolButtonTextBesideIcon));
        modeBar->addWidget(stretch(modeBar));
        auto *keep = new QLabel(QStringLiteral("Keep 0:12.4 – 0:47.0  ·  34.6 s  ·  starts at the nearest key frame"), modeBar);
        modeBar->addWidget(keep);
        modeBar->addWidget(stretch(modeBar));
        modeBar->addWidget(flatButton(modeBar, themed("dialog-cancel"), QStringLiteral("Cancel"), Qt::ToolButtonTextBesideIcon));
        auto *save = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, modeBar);
        save->setDefaultAction(new QAction(QStringLiteral("Save Clip…"), save));
        modeBar->addWidget(save);
        m_strip->hide();
        if (auto *layout = qobject_cast<QVBoxLayout *>(centralWidget()->layout())) {
            QImage frame(m_session->paths().value(m_session->current()));
            layout->addWidget(new TrimTimeline(frame, centralWidget()));
        }
    }

    // The screenshot, then quit.
    QTimer::singleShot(2200, this, [this, name, statusTexts]() {
        if (statusTexts->size() == 2) {
            m_statusName->setText(statusTexts->at(0));
            m_statusDetail->setText(statusTexts->at(1));
        }
        const QString out = qEnvironmentVariable("PANERO_MOCKUP_OUT");
        grab().save(QDir(out).filePath(name + QLatin1String(".png")));
        qInfo("mockup saved: %s", qPrintable(name));
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
    });
}
