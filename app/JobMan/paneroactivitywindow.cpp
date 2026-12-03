/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroactivitywindow.h"

#include "../icon.h"
#include "../panerowording.h"

#include <QApplication>
#include <QButtonGroup>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>

namespace
{
QColor stateColor(PaneroActivitySource::State state)
{
    switch (state) {
    case PaneroActivitySource::UpToDate:
        return QColor(0x2e, 0x9d, 0x58);
    case PaneroActivitySource::Syncing:
        return QApplication::palette().color(QPalette::Highlight);
    case PaneroActivitySource::Error:
        return QColor(0xc4, 0x2b, 0x1c);
    default:
        return QColor(0x8a, 0x91, 0x99);
    }
}

/// A coloured disc with a white sign: check, arrows, pause, cross or "!" (shape and colour).
QPixmap stateBadge(PaneroActivitySource::State state, int size, qreal dpr)
{
    QPixmap pixmap(QSize(size, size) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(stateColor(state));
    p.drawEllipse(QRectF(0, 0, size, size));
    QPen pen(Qt::white, qMax(1.6, size / 11.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const qreal s = size;
    switch (state) {
    case PaneroActivitySource::UpToDate: {
        QPainterPath check;
        check.moveTo(s * 0.29, s * 0.52);
        check.lineTo(s * 0.44, s * 0.66);
        check.lineTo(s * 0.71, s * 0.37);
        p.drawPath(check);
        break;
    }
    case PaneroActivitySource::Syncing: {
        const QRectF ring(s * 0.28, s * 0.28, s * 0.44, s * 0.44);
        p.drawArc(ring, 30 * 16, 150 * 16);
        p.drawArc(ring, 210 * 16, 150 * 16);
        p.drawLine(QPointF(s * 0.70, s * 0.30), QPointF(s * 0.70, s * 0.42));
        p.drawLine(QPointF(s * 0.30, s * 0.58), QPointF(s * 0.30, s * 0.70));
        break;
    }
    case PaneroActivitySource::Paused:
        p.drawLine(QPointF(s * 0.41, s * 0.32), QPointF(s * 0.41, s * 0.68));
        p.drawLine(QPointF(s * 0.59, s * 0.32), QPointF(s * 0.59, s * 0.68));
        break;
    case PaneroActivitySource::Offline:
        p.drawLine(QPointF(s * 0.34, s * 0.34), QPointF(s * 0.66, s * 0.66));
        p.drawLine(QPointF(s * 0.66, s * 0.34), QPointF(s * 0.34, s * 0.66));
        break;
    case PaneroActivitySource::Error:
        p.drawLine(QPointF(s * 0.5, s * 0.28), QPointF(s * 0.5, s * 0.56));
        p.drawPoint(QPointF(s * 0.5, s * 0.71));
        break;
    }
    return pixmap;
}

QString actionText(PaneroActivityEntry::Action action)
{
    switch (action) {
    case PaneroActivityEntry::Trashed:
        return PANERO_TEXT(i18n("Moved to Trash"), i18n("Moved to Recycle Bin"));
    case PaneroActivityEntry::Deleted:
        return i18n("Deleted permanently");
    case PaneroActivityEntry::Copied:
        return i18n("Copied");
    case PaneroActivityEntry::Moved:
        return i18n("Moved");
    case PaneroActivityEntry::Renamed:
        return i18n("Renamed");
    case PaneroActivityEntry::Extracted:
        return i18n("Extracted");
    case PaneroActivityEntry::Downloaded:
        return i18n("Downloaded");
    case PaneroActivityEntry::Uploaded:
        return i18n("Uploaded");
    }
    return QString();
}

QIcon actionIcon(PaneroActivityEntry::Action action)
{
    switch (action) {
    case PaneroActivityEntry::Trashed:
        return Icon(QStringLiteral("user-trash"));
    case PaneroActivityEntry::Deleted:
        return Icon(QStringLiteral("edit-delete"));
    case PaneroActivityEntry::Copied:
        return Icon(QStringLiteral("edit-copy"));
    case PaneroActivityEntry::Moved:
        return Icon(QStringLiteral("edit-move"));
    case PaneroActivityEntry::Renamed:
        return Icon(QStringLiteral("edit-rename"));
    case PaneroActivityEntry::Extracted:
        return Icon(QStringLiteral("archive-extract"));
    case PaneroActivityEntry::Downloaded:
        return Icon(QStringLiteral("go-down"));
    case PaneroActivityEntry::Uploaded:
        return Icon(QStringLiteral("go-up"));
    }
    return QIcon();
}

QIcon itemIcon(const QString &name, bool folder)
{
    if (folder)
        return QIcon::fromTheme(QStringLiteral("folder"));
    if (!name.contains(QLatin1Char('.'))) // "3 items"
        return QIcon::fromTheme(QStringLiteral("document-multiple"), QIcon::fromTheme(QStringLiteral("folder-documents")));
    static QMimeDatabase db;
    const QMimeType type = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension);
    return QIcon::fromTheme(type.iconName(), QIcon::fromTheme(type.genericIconName(), QIcon::fromTheme(QStringLiteral("text-x-generic"))));
}

QLabel *secondary(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QPalette p = label->palette();
    QColor c = p.color(QPalette::WindowText);
    c.setAlphaF(0.62);
    p.setColor(QPalette::WindowText, c);
    label->setPalette(p);
    return label;
}

QLabel *sectionTitle(const QString &text, QWidget *parent)
{
    auto *label = secondary(text.toUpper(), parent);
    QFont f = label->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 0.85);
    f.setLetterSpacing(QFont::PercentageSpacing, 106);
    label->setFont(f);
    label->setContentsMargins(4, 10, 0, 2);
    return label;
}

QString dayOf(const QDateTime &when)
{
    const QDate day = when.date(), today = QDate::currentDate();
    if (day == today)
        return i18n("Today");
    if (day == today.addDays(-1))
        return i18n("Yesterday");
    return QLocale().toString(day, QLocale::ShortFormat);
}

QPushButton *smallButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(QStringLiteral("paneroActivityAction"));
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}
} // namespace

namespace
{
PaneroActivitySource source(const QString &id, const QString &label, const QIcon &icon, PaneroActivitySource::State state,
                            const QString &status, const QString &detail)
{
    PaneroActivitySource s;
    s.id = id;
    s.label = label;
    s.icon = icon;
    s.state = state;
    s.status = status;
    s.detail = detail;
    return s;
}

PaneroActivityTransfer transfer(const QString &name, const QString &source, const QString &detail, bool upload, qint64 done, qint64 total)
{
    PaneroActivityTransfer t;
    t.name = name;
    t.source = source;
    t.detail = detail;
    t.upload = upload;
    t.done = done;
    t.total = total;
    return t;
}

PaneroActivityEntry entry(PaneroActivityEntry::Action action, const QString &name, const QString &where, const QString &source,
                          const QDateTime &when, const QString &undo, bool folder)
{
    PaneroActivityEntry e;
    e.action = action;
    e.name = name;
    e.where = where;
    e.source = source;
    e.when = when;
    e.undo = undo;
    e.folder = folder;
    return e;
}
} // namespace

PaneroActivityData PaneroActivityData::sample()
{
    PaneroActivityData d;
    const QIcon oneDrive(QStringLiteral(":/panero-cloud/onedrive.svg"));
    const QIcon googleDrive(QStringLiteral(":/panero-cloud/google-drive.svg"));
    d.sources = QList<PaneroActivitySource>{
        source(QStringLiteral("files"), i18n("Files"), Icon(QStringLiteral("folder")), PaneroActivitySource::Syncing,
         i18n("1 operation running"), i18n("Copying to Backup (USB)")),
        source(QStringLiteral("onedrive"), QStringLiteral("OneDrive"), oneDrive, PaneroActivitySource::UpToDate, i18n("Up to date"),
         i18n("Last synced 2 minutes ago")),
        source(QStringLiteral("gdrive"), QStringLiteral("Google Drive"), googleDrive, PaneroActivitySource::Syncing,
         i18n("Syncing 3 files"), i18n("2.1 MB of 9.8 MB · about 1 minute left")),
    };
    d.transfers = QList<PaneroActivityTransfer>{
        transfer(QStringLiteral("Holiday 2026.zip"), QStringLiteral("files"), i18n("Copying to Backup (USB)"), false, 744LL << 20, 1200LL << 20),
        transfer(QStringLiteral("IMG_2041.jpg"), QStringLiteral("gdrive"), i18n("Uploading to Google Drive › Photos"), true, 2100LL << 10, 4700LL << 10),
        transfer(QStringLiteral("IMG_2042.jpg"), QStringLiteral("gdrive"), i18n("Waiting · Google Drive › Photos"), true, 0, 5100LL << 10),
        transfer(QStringLiteral("Budget 2027.xlsx"), QStringLiteral("gdrive"), i18n("Downloading for Quick View"), false, 310LL << 10, 380LL << 10),
    };
    const QDateTime now = QDateTime::currentDateTime();
    auto at = [&now](int daysBack, int hour, int minute) {
        QDateTime t(now.date().addDays(-daysBack), QTime(hour, minute));
        return daysBack == 0 && t > now ? now.addSecs(-60L * (minute + 1)) : t;
    };
    d.history = QList<PaneroActivityEntry>{
        entry(PaneroActivityEntry::Downloaded, QStringLiteral("IMG_1988.jpg"), i18n("by the viewer · OneDrive › Pictures"), QStringLiteral("onedrive"), now.addSecs(-120), i18n("Show"), false),
        entry(PaneroActivityEntry::Trashed, i18n("3 items"), i18n("in Projects"), QStringLiteral("files"), now.addSecs(-900), i18n("Undo"), false),
        entry(PaneroActivityEntry::Uploaded, QStringLiteral("Invoice 0423.pdf"), i18n("to Google Drive › Invoices"), QStringLiteral("gdrive"), now.addSecs(-1800), i18n("Show"), false),
        entry(PaneroActivityEntry::Renamed, QStringLiteral("assembly-notes.md"), i18n("in Projects (was notes.md)"), QStringLiteral("files"), now.addSecs(-2700), i18n("Undo"), false),
        entry(PaneroActivityEntry::Copied, QStringLiteral("Reference"), i18n("to Backup (USB)"), QStringLiteral("files"), now.addSecs(-4200), i18n("Show"), true),
        entry(PaneroActivityEntry::Deleted, QStringLiteral("old-drafts"), i18n("in Documents"), QStringLiteral("files"), at(1, 17, 40), QString(), true),
        entry(PaneroActivityEntry::Extracted, QStringLiteral("workshop-parts.tar.gz"), i18n("to Projects"), QStringLiteral("files"), at(1, 16, 5), i18n("Show"), false),
        entry(PaneroActivityEntry::Moved, QStringLiteral("Scan 12.pdf"), i18n("to Documents › Taxes"), QStringLiteral("files"), at(1, 11, 22), i18n("Undo"), false),
        entry(PaneroActivityEntry::Downloaded, QStringLiteral("Contract.docx"), i18n("for Quick View · OneDrive › Work"), QStringLiteral("onedrive"), at(1, 9, 48), i18n("Show"), false),
    };
    return d;
}

PaneroActivityView::PaneroActivityView(const QString &design, const PaneroActivityData &data, QWidget *parent)
    : QFrame(parent, design == QLatin1String("a") ? Qt::Popup : Qt::Window)
    , m_design(design)
    , m_data(data)
{
    setObjectName(QStringLiteral("paneroActivity"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(i18n("Activity"));
    setStyleSheet(QStringLiteral(
        "QFrame#paneroActivity[design=\"a\"] { border: 1px solid palette(mid); background: palette(window); }"
        "QPushButton#paneroActivityAction { border: 1px solid palette(midlight); border-radius: 6px; padding: 2px 10px;"
        " background: palette(base); }"
        "QPushButton#paneroActivityAction:hover { border-color: palette(highlight); }"
        "QToolButton#paneroActivityTab { border: 1px solid transparent; border-radius: 7px; padding: 3px 10px; }"
        "QToolButton#paneroActivityTab:checked { background: palette(base); border: 1px solid palette(mid); }"
        "QToolButton#paneroActivityTab:hover:!checked { background: palette(midlight); }"
        "QFrame#paneroActivityCard { border: 1px solid palette(midlight); border-radius: 10px; background: palette(base); }"
        "QFrame#paneroActivityRow { border-radius: 8px; }"
        "QFrame#paneroActivityRow:hover { background: palette(midlight); }"
        "QProgressBar { border: none; border-radius: 2px; background: palette(midlight); max-height: 4px; }"
        "QProgressBar::chunk { border-radius: 2px; background: palette(highlight); }"
        "QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }"
        "QListWidget#paneroActivitySources { border: none; background: transparent; }"
        "QListWidget#paneroActivitySources::item { border-radius: 8px; padding: 6px 6px; margin: 1px 0; }"
        "QListWidget#paneroActivitySources::item:selected { background: palette(highlight); color: palette(highlighted-text); }"
        "QTreeWidget#paneroActivityHistory { border: 1px solid palette(midlight); border-radius: 10px; background: palette(base); }"));
    setProperty("design", design);
    if (design == QLatin1String("a"))
        buildFlyout();
    else
        buildWindow();
}

QString PaneroActivityView::design()
{
    const QString value = qEnvironmentVariable("PANERO_ACTIVITY").trimmed().toLower();
    return value == QLatin1String("a") || value == QLatin1String("b") ? value : QString();
}

void PaneroActivityView::showPrototype(QWidget *anchor, QWidget *window)
{
    static QPointer<PaneroActivityView> open;
    if (open) {
        open->close();
        return;
    }
    const QString d = design().isEmpty() ? QStringLiteral("a") : design();
    auto *view = new PaneroActivityView(d, PaneroActivityData::sample(), d == QLatin1String("a") ? anchor : window);
    open = view;
    if (d == QLatin1String("a"))
        view->adjustSize(); // the window keeps its own size
    if (d == QLatin1String("a") && anchor) {
        // under the button, right edges aligned, inside the window
        QPoint pos = anchor->mapToGlobal(QPoint(anchor->width(), anchor->height() + 4)) - QPoint(view->width(), 0);
        if (window)
            pos.setX(qMax(window->mapToGlobal(QPoint(8, 0)).x(), pos.x()));
        view->move(pos);
    } else if (window) {
        view->move(window->mapToGlobal(QPoint((window->width() - view->width()) / 2, (window->height() - view->height()) / 2)));
    }
    view->show();
    // mockups: PANERO_DEV_ACTIVITY_GRAB=/path.png saves the view itself (Xvfb has no frames)
    const QString grab = qEnvironmentVariable("PANERO_DEV_ACTIVITY_GRAB");
    if (!grab.isEmpty())
        QTimer::singleShot(1200, view, [view, grab]() { view->grab().save(grab); });
}

QList<PaneroActivitySource> PaneroActivityView::visibleSources(const QString &id) const
{
    QList<PaneroActivitySource> list;
    for (const PaneroActivitySource &s : m_data.sources) {
        if (id.isEmpty() || s.id == id)
            list << s;
    }
    return list;
}

QWidget *PaneroActivityView::statusCard(const PaneroActivitySource &source, bool large)
{
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("paneroActivityCard"));
    auto *row = new QHBoxLayout(card);
    row->setContentsMargins(12, 10, 12, 10);
    row->setSpacing(12);
    const int side = large ? 40 : 30;
    auto *icon = new QLabel(card);
    // the drive's icon with the state badge in its corner
    QPixmap pixmap(QSize(side, side) * devicePixelRatioF());
    pixmap.setDevicePixelRatio(devicePixelRatioF());
    pixmap.fill(Qt::transparent);
    {
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        const int inner = int(side * 0.78);
        source.icon.paint(&p, QRect(0, 0, inner, inner));
        const int b = int(side * 0.5);
        p.drawPixmap(side - b, side - b, stateBadge(source.state, b, devicePixelRatioF()));
    }
    icon->setPixmap(pixmap);
    icon->setFixedSize(side, side);
    row->addWidget(icon);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(1);
    auto *title = new QLabel(large ? i18nc("drive: status", "%1 · %2", source.label, source.status) : source.status, card);
    QFont f = title->font();
    f.setBold(true);
    if (large)
        f.setPointSizeF(f.pointSizeF() * 1.15);
    title->setFont(f);
    texts->addWidget(title);
    texts->addWidget(secondary(source.detail, card));
    row->addLayout(texts, 1);
    if (large) {
        if (!source.id.isEmpty() && source.id != QLatin1String("files")) {
            row->addWidget(smallButton(source.state == PaneroActivitySource::Paused ? i18n("Resume") : i18n("Pause"), card));
            row->addWidget(smallButton(i18n("Open Folder"), card));
        }
    }
    return card;
}

QWidget *PaneroActivityView::transferRow(const PaneroActivityTransfer &t)
{
    const bool window = m_design == QLatin1String("b");
    auto *rowFrame = new QFrame(this);
    rowFrame->setObjectName(QStringLiteral("paneroActivityRow"));
    auto *grid = new QGridLayout(rowFrame);
    grid->setContentsMargins(8, window ? 4 : 6, 8, window ? 4 : 6);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(3);
    auto *icon = new QLabel(rowFrame);
    icon->setPixmap(itemIcon(t.name, false).pixmap(window ? 18 : 24, window ? 18 : 24));
    auto *name = new QLabel(t.name, rowFrame);
    QFont f = name->font();
    f.setBold(true);
    name->setFont(f);
    const int percent = t.total > 0 ? int(t.done * 100 / t.total) : 0;
    const QString amount = window ? (t.done > 0 ? i18nc("transferred of total", "%1 of %2", KFormat().formatByteSize(t.done, 1),
                                                        KFormat().formatByteSize(t.total, 1))
                                               : KFormat().formatByteSize(t.total, 1))
                                  : (t.done > 0 ? i18nc("percent done", "%1 %", percent) : KFormat().formatByteSize(t.total, 1));
    auto *bar = new QProgressBar(rowFrame);
    bar->setTextVisible(false);
    bar->setRange(0, 1000);
    bar->setValue(t.total > 0 ? int(t.done * 1000 / t.total) : 0);
    auto *detail = secondary(t.detail, rowFrame);
    detail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (window) {
        // one line: icon, name, what, bar, amount
        name->setFixedWidth(170);
        grid->addWidget(icon, 0, 0);
        grid->addWidget(name, 0, 1);
        grid->addWidget(detail, 0, 2);
        bar->setFixedWidth(150);
        grid->addWidget(bar, 0, 3);
        auto *amountLabel = secondary(amount, rowFrame);
        amountLabel->setFixedWidth(140);
        amountLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        grid->addWidget(amountLabel, 0, 4);
        grid->setColumnStretch(2, 1);
    } else {
        grid->addWidget(icon, 0, 0, 3, 1, Qt::AlignTop);
        grid->addWidget(name, 0, 1);
        grid->addWidget(secondary(amount, rowFrame), 0, 2, Qt::AlignRight);
        grid->addWidget(bar, 1, 1, 1, 2);
        grid->addWidget(detail, 2, 1, 1, 2);
        grid->setColumnStretch(1, 1);
    }
    return rowFrame;
}

QWidget *PaneroActivityView::historyRow(const PaneroActivityEntry &e)
{
    auto *rowFrame = new QFrame(this);
    rowFrame->setObjectName(QStringLiteral("paneroActivityRow"));
    auto *grid = new QGridLayout(rowFrame);
    grid->setContentsMargins(8, 5, 8, 5);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(1);
    auto *icon = new QLabel(rowFrame);
    icon->setPixmap(itemIcon(e.name, e.folder).pixmap(24, 24));
    grid->addWidget(icon, 0, 0, 2, 1, Qt::AlignVCenter);
    auto *name = new QLabel(e.name, rowFrame);
    QFont f = name->font();
    f.setBold(true);
    name->setFont(f);
    grid->addWidget(name, 0, 1);
    auto *what = new QWidget(rowFrame);
    auto *whatRow = new QHBoxLayout(what);
    whatRow->setContentsMargins(0, 0, 0, 0);
    whatRow->setSpacing(5);
    auto *actionIconLabel = new QLabel(what);
    actionIconLabel->setPixmap(actionIcon(e.action).pixmap(14, 14));
    whatRow->addWidget(actionIconLabel);
    auto *whatText = secondary(i18nc("action, place", "%1 %2", actionText(e.action), e.where), what);
    if (e.action == PaneroActivityEntry::Deleted) {
        QPalette p = whatText->palette();
        p.setColor(QPalette::WindowText, QColor(0xc4, 0x2b, 0x1c));
        whatText->setPalette(p);
    }
    whatText->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    whatRow->addWidget(whatText, 1);
    grid->addWidget(what, 1, 1);
    grid->addWidget(secondary(QLocale().toString(e.when.time(), QLocale::ShortFormat), rowFrame), 0, 2, Qt::AlignRight);
    if (!e.undo.isEmpty())
        grid->addWidget(smallButton(e.undo, rowFrame), 1, 2, Qt::AlignRight);
    grid->setColumnStretch(1, 1);
    return rowFrame;
}

void PaneroActivityView::buildFlyout()
{
    setFixedWidth(440);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 12, 14, 10);
    outer->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(i18n("Activity"), this);
    QFont f = title->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.25);
    title->setFont(f);
    header->addWidget(title, 1);
    for (const auto &b : {qMakePair(QStringLiteral("media-playback-pause"), i18n("Pause all")),
                          qMakePair(QStringLiteral("configure"), i18n("Cloud and transfer settings"))}) {
        auto *button = new QToolButton(this);
        button->setAutoRaise(true);
        button->setIcon(Icon(b.first));
        button->setToolTip(b.second);
        header->addWidget(button);
    }
    outer->addLayout(header);

    // the tabs: All, Files, one per connected cloud drive
    auto *tabs = new QHBoxLayout;
    tabs->setSpacing(4);
    m_tabs = new QButtonGroup(this);
    QStringList ids{QString()};
    QStringList labels{i18n("All")};
    for (const PaneroActivitySource &s : qAsConst(m_data.sources)) {
        ids << s.id;
        labels << s.label;
    }
    for (int i = 0; i < ids.size(); ++i) {
        auto *tab = new QToolButton(this);
        tab->setObjectName(QStringLiteral("paneroActivityTab"));
        tab->setText(labels[i]);
        tab->setCheckable(true);
        tab->setChecked(i == 0);
        m_tabs->addButton(tab, i);
        tabs->addWidget(tab);
        const QString id = ids[i];
        connect(tab, &QToolButton::clicked, this, [this, id]() { showSource(id); });
    }
    tabs->addStretch(1);
    outer->addLayout(tabs);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget(scroll);
    m_content = new QVBoxLayout(body);
    m_content->setContentsMargins(0, 0, 4, 0);
    m_content->setSpacing(2);
    scroll->setWidget(body);
    scroll->setMinimumHeight(470);
    outer->addWidget(scroll, 1);

    auto *footer = new QHBoxLayout;
    footer->addWidget(smallButton(PANERO_TEXT(i18n("Open Trash"), i18n("Open Recycle Bin")), this));
    footer->addStretch(1);
    footer->addWidget(smallButton(i18n("Clear History"), this));
    outer->addLayout(footer);
    showSource(QString());
}

void PaneroActivityView::buildWindow()
{
    resize(960, 660);
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(10, 10, 14, 12);
    outer->setSpacing(14);

    // sources on the left, each with its state
    m_sourceList = new QListWidget(this);
    m_sourceList->setObjectName(QStringLiteral("paneroActivitySources"));
    m_sourceList->setFixedWidth(210);
    m_sourceList->setIconSize(QSize(22, 22));
    m_sourceList->setSpacing(2);
    m_sourceList->setFocusPolicy(Qt::NoFocus);
    auto *all = new QListWidgetItem(Icon(QStringLiteral("view-list-details")), i18n("All activity"));
    all->setData(Qt::UserRole, QString());
    m_sourceList->addItem(all);
    for (const PaneroActivitySource &s : qAsConst(m_data.sources)) {
        QPixmap pixmap(QSize(22, 22) * devicePixelRatioF());
        pixmap.setDevicePixelRatio(devicePixelRatioF());
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        s.icon.paint(&p, QRect(0, 0, 18, 18));
        p.drawPixmap(11, 11, stateBadge(s.state, 11, devicePixelRatioF()));
        p.end();
        auto *item = new QListWidgetItem(QIcon(pixmap), s.label + QLatin1Char('\n') + s.status);
        item->setData(Qt::UserRole, s.id);
        m_sourceList->addItem(item);
    }
    m_sourceList->setCurrentRow(0);
    outer->addWidget(m_sourceList);
    connect(m_sourceList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (item)
            showSource(item->data(Qt::UserRole).toString());
    });

    auto *right = new QWidget(this);
    m_content = new QVBoxLayout(right);
    m_content->setContentsMargins(0, 0, 0, 0);
    m_content->setSpacing(8);
    outer->addWidget(right, 1);
    showSource(QString());
}

void PaneroActivityView::showSource(const QString &id)
{
    // empty the changing part
    while (QLayoutItem *item = m_content->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    const bool window = m_design == QLatin1String("b");

    // status: the selected source, or a summary of all of them
    if (window) {
        auto *top = new QHBoxLayout;
        auto *search = new QLineEdit(this);
        search->setPlaceholderText(i18n("Search activity"));
        search->setClearButtonEnabled(true);
        search->setMaximumWidth(260);
        top->addStretch(1);
        top->addWidget(search);
        auto *holder = new QWidget(this);
        holder->setLayout(top);
        m_content->addWidget(holder);
    }
    if (id.isEmpty()) {
        int syncing = 0;
        for (const PaneroActivitySource &s : qAsConst(m_data.sources))
            syncing += s.state == PaneroActivitySource::Syncing && s.id != QLatin1String("files");
        PaneroActivitySource summary;
        summary.label = i18n("All activity");
        summary.icon = Icon(QStringLiteral("folder-cloud"));
        summary.state = syncing ? PaneroActivitySource::Syncing : PaneroActivitySource::UpToDate;
        summary.status = syncing ? i18np("1 cloud drive is syncing", "%1 cloud drives are syncing", syncing) : i18n("Everything is up to date");
        summary.detail = i18n("1 operation running · OneDrive up to date");
        m_content->addWidget(statusCard(summary, window));
    } else {
        for (const PaneroActivitySource &s : visibleSources(id))
            m_content->addWidget(statusCard(s, window));
    }

    // the queue
    QList<PaneroActivityTransfer> transfers;
    for (const PaneroActivityTransfer &t : qAsConst(m_data.transfers)) {
        if (id.isEmpty() || t.source == id)
            transfers << t;
    }
    if (!transfers.isEmpty()) {
        m_content->addWidget(sectionTitle(i18n("In progress"), this));
        for (const PaneroActivityTransfer &t : qAsConst(transfers))
            m_content->addWidget(transferRow(t));
    }

    // the history, by day
    QList<PaneroActivityEntry> entries;
    for (const PaneroActivityEntry &e : qAsConst(m_data.history)) {
        if (id.isEmpty() || e.source == id)
            entries << e;
    }
    if (window) {
        m_content->addWidget(sectionTitle(i18n("History"), this));
        auto *tree = new QTreeWidget(this);
        tree->setObjectName(QStringLiteral("paneroActivityHistory"));
        tree->setColumnCount(5);
        tree->setHeaderLabels({i18n("Name"), i18n("What"), i18n("Where"), i18n("When"), QString()});
        tree->setRootIsDecorated(false);
        tree->setIconSize(QSize(18, 18));
        tree->setFocusPolicy(Qt::NoFocus);
        tree->header()->setStretchLastSection(false);
        tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
        tree->setColumnWidth(1, 175);
        tree->setColumnWidth(3, 80);
        tree->setColumnWidth(4, 76);
        QString day;
        for (const PaneroActivityEntry &e : qAsConst(entries)) {
            if (dayOf(e.when) != day) {
                day = dayOf(e.when);
                auto *group = new QTreeWidgetItem(tree, {day});
                QFont f = group->font(0);
                f.setBold(true);
                group->setFont(0, f);
                group->setFirstColumnSpanned(true);
                group->setFlags(Qt::ItemIsEnabled);
            }
            auto *item = new QTreeWidgetItem(tree, {e.name, actionText(e.action), e.where, QLocale().toString(e.when.time(), QLocale::ShortFormat)});
            item->setIcon(0, itemIcon(e.name, e.folder));
            item->setIcon(1, actionIcon(e.action));
            if (e.action == PaneroActivityEntry::Deleted)
                item->setForeground(1, QColor(0xc4, 0x2b, 0x1c));
            if (!e.undo.isEmpty()) {
                auto *holder = new QWidget(tree);
                auto *h = new QHBoxLayout(holder);
                h->setContentsMargins(2, 1, 6, 1);
                h->addWidget(smallButton(e.undo, holder));
                tree->setItemWidget(item, 4, holder);
            }
        }
        m_content->addWidget(tree, 1);
    } else {
        QString day;
        for (const PaneroActivityEntry &e : qAsConst(entries)) {
            if (dayOf(e.when) != day) {
                day = dayOf(e.when);
                m_content->addWidget(sectionTitle(day, this));
            }
            m_content->addWidget(historyRow(e));
        }
        m_content->addStretch(1);
    }
}
