/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroactivitywindow.h"
#include "../compat/paneroqtcompat.h"
#include "../ToolKit/panerocolours.h"
#include "panerointerrupted.h"
#include "paneroopjournal.h"
#include "../Dialogs/paneropopup.h"

#include "../icon.h"
#include "../panerowording.h"
#include "../Tools/panerowindowfront.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCursor>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QStyledItemDelegate>
#include <QLocale>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>

namespace
{
QPointer<PaneroActivityView> s_flyout;
QPointer<PaneroActivityView> s_window;
QPointer<QAction> s_undo;
QPointer<QAction> s_queueMode;
QPointer<QAction> s_pauseAll;

constexpr int FlyoutHistory = 40; // the window has the rest
const QColor Danger(0xc4, 0x2b, 0x1c);

QColor stateColor(PaneroActivitySource::State state)
{
    switch (state) {
    case PaneroActivitySource::UpToDate:
        return QColor(0x2e, 0x9d, 0x58);
    case PaneroActivitySource::Syncing:
        return QApplication::palette().color(QPalette::Highlight);
    case PaneroActivitySource::Error:
        return Danger;
    default:
        return PaneroColours::quiet(QApplication::palette());
    }
}

/// The button beside a drive's status: what the drive needs now, else its folder.
void openOrAct(const PaneroActivitySource &source)
{
    if (!source.actionText.isEmpty() && source.action)
        source.action();
    else if (!source.folder.isEmpty())
        PaneroActivity::self()->show(QUrl::fromLocalFile(source.folder + QLatin1Char('/')));
}

/// The place's icon with the state badge in its corner.
QPixmap placePixmap(const PaneroActivitySource &source, int side, qreal dpr)
{
    QPixmap pixmap(QSize(side, side) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    const int inner = int(side * 0.8);
    source.icon.paint(&p, QRect(0, 0, inner, inner));
    const int b = int(side * 0.5);
    p.drawPixmap(side - b, side - b, PaneroActivityView::stateBadge(source.state, b, dpr));
    return pixmap;
}

QIcon itemIcon(const QString &name, bool folder, bool multiple)
{
    if (multiple)
        return Icon(QStringLiteral("document-multiple"), Icon(QStringLiteral("folder-documents")));
    if (folder)
        return Icon(QStringLiteral("folder"));
    static QMimeDatabase db;
    const QMimeType type = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension);
    if (type.isDefault())
        return Icon(QStringLiteral("text-x-generic"));
    return QIcon::fromTheme(type.iconName(), QIcon::fromTheme(type.genericIconName(), Icon(QStringLiteral("text-x-generic"))));
}

/// The history list draws no focus frame around the clicked cell (dev.4: it looked
/// like an edit box in the selected row); the selected row shows the keyboard's place.
class PaneroNoFocusFrameDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->state &= ~QStyle::State_HasFocus;
    }
};

QLabel *secondary(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    QPalette p = label->palette();
    QColor c = p.color(QPalette::WindowText);
    c.setAlphaF(0.65);
    p.setColor(QPalette::WindowText, c);
    label->setPalette(p);
    return label;
}

void setDanger(QLabel *label)
{
    QPalette p = label->palette();
    const bool dark = p.color(QPalette::Window).lightness() < 128;
    p.setColor(QPalette::WindowText, dark ? QColor(0xff, 0x8a, 0x7a) : Danger);
    label->setPalette(p);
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
    return QLocale().toString(day, QLocale::LongFormat);
}

QPushButton *smallButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(QStringLiteral("paneroActivityAction"));
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QToolButton *iconButton(const QString &icon, const QString &tip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setAutoRaise(true);
    button->setIcon(Icon(icon));
    button->setToolTip(tip);
    button->setIconSize(QSize(16, 16));
    return button;
}

QString resultSuffix(const PaneroActivityEntry &e)
{
    if (e.result == PaneroActivityEntry::Canceled)
        return i18nc("history: appended to the action", " · canceled");
    if (e.result == PaneroActivityEntry::Failed)
        return i18nc("history: appended to the action", " · failed");
    return QString();
}

/// "Copied to Documents", "Renamed in Projects (was notes.md)", "Copied to USB · failed"
QString whatText(const PaneroActivityEntry &e)
{
    QString text = i18nc("history: action, place", "%1 %2", PaneroActivity::actionText(e.action), e.where).trimmed();
    if (e.action == PaneroActivityEntry::Renamed && !e.detail.isEmpty())
        text = i18nc("history: renamed in folder (was old name)", "%1 (%2)", text, e.detail);
    return text + resultSuffix(e);
}

bool matches(const PaneroActivityEntry &e, const QString &filter)
{
    return filter.isEmpty() || e.name.contains(filter, Qt::CaseInsensitive) || e.where.contains(filter, Qt::CaseInsensitive)
        || PaneroActivity::actionText(e.action).contains(filter, Qt::CaseInsensitive);
}

QString plain(const QString &text)
{
    return KLocalizedString::removeAcceleratorMarker(text);
}

bool isPopup(QWidget *w)
{
    return w && (w->windowFlags() & Qt::Popup) == Qt::Popup;
}
} // namespace

QPixmap PaneroActivityView::stateBadge(PaneroActivitySource::State state, int size, qreal dpr)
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

/// One running operation: icon, name, amount, bar, what it is doing, Pause/Cancel/Details.
class PaneroActivityTransferRow : public QFrame
{
public:
    PaneroActivityTransferRow(bool window, QWidget *parent)
        : QFrame(parent)
        , m_window(window)
    {
        setObjectName(QStringLiteral("paneroActivityRow"));
        auto *grid = new QGridLayout(this);
        grid->setContentsMargins(8, window ? 4 : 6, 6, window ? 4 : 6);
        grid->setHorizontalSpacing(10);
        grid->setVerticalSpacing(3);
        m_icon = new QLabel(this);
        m_name = new QLabel(this);
        m_name->setTextFormat(Qt::PlainText);
        m_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        QFont f = m_name->font();
        f.setBold(true);
        m_name->setFont(f);
        m_amount = secondary(QString(), this);
        m_amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_bar = new QProgressBar(this);
        m_bar->setTextVisible(false);
        m_bar->setRange(0, 1000);
        m_detail = secondary(QString(), this);
        m_detail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(0);
        m_pause = iconButton(QStringLiteral("media-playback-pause"), QString(), this);
        m_cancel = iconButton(QStringLiteral("dialog-cancel"), i18n("Cancel"), this);
        m_details = iconButton(QStringLiteral("view-visible"), i18n("Show the progress window"), this);
        for (QToolButton *b : {m_pause, m_cancel, m_details})
            buttons->addWidget(b);
        connect(m_pause, &QToolButton::clicked, this, [this]() {
            if (m_transfer.pauseResume)
                m_transfer.pauseResume();
        });
        connect(m_cancel, &QToolButton::clicked, this, [this]() {
            if (m_transfer.cancel) {
                m_cancel->setEnabled(false);
                m_transfer.cancel();
            }
        });
        connect(m_details, &QToolButton::clicked, this, &PaneroActivityTransferRow::showDetails);
        if (window) {
            // two lines (dev.4, owner: from where to where): icon, the title with the
            // folders, bar, amount and buttons; below it what happens, items and speed.
            // The buttons keep their room, so the bars of all rows line up.
            m_bar->setFixedWidth(150);
            m_amount->setFixedWidth(150);
            grid->addWidget(m_icon, 0, 0, 2, 1, Qt::AlignVCenter);
            grid->addWidget(m_name, 0, 1);
            grid->addWidget(m_bar, 0, 2);
            grid->addWidget(m_amount, 0, 3);
            grid->addLayout(buttons, 0, 4, 2, 1, Qt::AlignRight | Qt::AlignVCenter);
            grid->addWidget(m_detail, 1, 1, 1, 2);
            m_rate = secondary(QString(), this);
            m_rate->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            grid->addWidget(m_rate, 1, 3);
            grid->setColumnStretch(1, 1);
            grid->setColumnMinimumWidth(4, 3 * m_cancel->sizeHint().width());
        } else {
            grid->addWidget(m_icon, 0, 0, 3, 1, Qt::AlignTop);
            grid->addWidget(m_name, 0, 1);
            grid->addWidget(m_amount, 0, 2);
            grid->addWidget(m_bar, 1, 1, 1, 2);
            grid->addWidget(m_detail, 2, 1);
            grid->addLayout(buttons, 2, 2, Qt::AlignRight);
            grid->setColumnStretch(1, 1);
        }
    }

    /// The progress window of a file job (the button, or a click on the row).
    void showDetails()
    {
        if (!m_transfer.details)
            return;
        const auto details = m_transfer.details;
        if (isPopup(window()))
            window()->close(); // the progress window comes up in front
        details();
    }

    void update(const PaneroActivityTransfer &t)
    {
        m_transfer = t;
        setCursor(t.details ? Qt::PointingHandCursor : Qt::ArrowCursor);
        setToolTip(t.details ? i18n("Click to show the progress window") : QString());
        const int side = m_window ? 18 : 24;
        const QIcon fallback = itemIcon(t.name, false, false);
        const QIcon icon = t.key.startsWith(QLatin1String("job:")) ? Icon(QStringLiteral("edit-copy"))
            : t.source == QLatin1String("files")                    ? fallback
            : t.upload ? Icon(QStringLiteral("cloud-upload"), fallback)
                       : Icon(QStringLiteral("cloud-download"), fallback);
        m_icon->setPixmap(icon.pixmap(side, side));
        m_name->setText(t.name);
        m_name->setToolTip(t.paths.isEmpty() ? t.name : t.name + QLatin1Char('\n') + t.paths);
        KFormat format;
        const int permille = t.total > 0 && t.done >= 0 ? int(qBound<qint64>(0, t.done * 1000 / t.total, 1000))
                           : t.percent >= 0              ? t.percent * 10
                                                         : -1;
        if (permille < 0) {
            m_bar->setRange(0, 0); // busy, amount unknown
        } else {
            m_bar->setRange(0, 1000);
            m_bar->setValue(permille);
        }
        QString amount;
        if (t.total > 0 && t.done >= 0 && m_window)
            amount = i18nc("transferred of total", "%1 of %2", format.formatByteSize(double(t.done), 1), format.formatByteSize(double(t.total), 1));
        else if (permille >= 0)
            amount = i18nc("percent done", "%1 %", permille / 10);
        m_amount->setText(amount);
        const QString counts = t.filesTotal > 1 && t.filesDone >= 0
            ? i18nc("items done of all (always several)", "%1 of %2 items", QLocale().toString(t.filesDone), QLocale().toString(t.filesTotal))
            : QString();
        const QString rate = t.rate > 0 && !t.paused ? i18nc("transfer speed", "%1/s", format.formatByteSize(double(t.rate), 1)) : QString();
        if (m_window) {
            // the window's second line: what happens and the items (the folders are in
            // the title, dev.5 owner: the usual wording); the speed under the amount
            const QString cloud = t.where.isEmpty() ? QString()
                : t.upload ? i18nc("activity: uploading to <drive › folder>", "Uploading to %1", t.where)
                           : i18nc("activity: downloading from <drive › folder>", "Downloading from %1", t.where);
            QStringList detail;
            for (const QString &part : {t.state, cloud, t.current, counts}) {
                if (!part.isEmpty())
                    detail << part;
            }
            m_detailFull = detail.join(QStringLiteral(" · "));
            m_detail->setToolTip(m_detailFull);
            m_rate->setText(rate);
            fitDetail();
        } else {
            QStringList detail;
            for (const QString &part : {t.state, t.where, t.current, counts, rate}) {
                if (!part.isEmpty())
                    detail << part;
            }
            m_detail->setText(detail.join(QStringLiteral(" · ")));
            m_detail->setToolTip(m_detail->text());
        }
        m_pause->setVisible(bool(t.pauseResume));
        m_pause->setIcon(Icon(t.paused || t.queued ? QStringLiteral("media-playback-start") : QStringLiteral("media-playback-pause")));
        m_pause->setToolTip(t.paused ? i18n("Resume") : t.queued ? i18n("Start Now") : i18n("Pause"));
        m_cancel->setVisible(bool(t.cancel));
        m_details->setVisible(bool(t.details));
    }

    /// The window's second line in the width it has.
    void fitDetail() { m_detail->setText(m_detail->fontMetrics().elidedText(m_detailFull, Qt::ElideRight, m_detail->width())); }

    /// For the window tests: where the name and the state text are ("x+width").
    QString geometryTrace() const
    {
        return QStringLiteral("name=%1+%2 detail=%3+%4 overlap=%5 title=%6 | text=%7")
            .arg(m_name->x()).arg(m_name->width()).arg(m_detail->x()).arg(m_detail->width())
            .arg(m_name->geometry().intersects(m_detail->geometry()) ? QStringLiteral("yes") : QStringLiteral("no"), m_name->text(), m_detailFull);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QFrame::resizeEvent(event);
        if (m_window)
            fitDetail(); // the layout has placed the labels already
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QFrame::mouseReleaseEvent(event);
        if (event->button() == Qt::LeftButton && rect().contains(PaneroQt::position(event).toPoint()))
            showDetails();
    }

private:
    bool m_window;
    PaneroActivityTransfer m_transfer;
    QLabel *m_icon;
    QLabel *m_name;
    QLabel *m_amount;
    QProgressBar *m_bar;
    QLabel *m_detail;
    QLabel *m_rate = nullptr; ///< window: the speed under the amount
    QString m_detailFull;     ///< window: the second line before shortening
    QToolButton *m_pause;
    QToolButton *m_cancel;
    QToolButton *m_details;
};

// ---------------------------------------------------------------------------------

void PaneroActivityView::setJobActions(QAction *undo, QAction *queueMode, QAction *pauseAll)
{
    s_undo = undo;
    s_queueMode = queueMode;
    s_pauseAll = pauseAll;
}

bool PaneroActivityView::isFlyoutVisible()
{
    return s_flyout && s_flyout->isVisible();
}

bool PaneroActivityView::isFlyoutVisible(Scope scope)
{
    return isFlyoutVisible() && s_flyout->m_scope == scope;
}

void PaneroActivityView::toggleFlyout(QWidget *anchor, Scope scope)
{
    if (isFlyoutVisible(scope)) {
        s_flyout->close();
        return;
    }
    showFlyout(anchor, false, scope);
}

void PaneroActivityView::showFlyout(QWidget *anchor, bool forNewJob, Scope scope)
{
    if (isFlyoutVisible(scope))
        return;
    if (isFlyoutVisible())
        s_flyout->close(); // the other button's
    QWidget *window = anchor ? anchor->window() : QApplication::activeWindow();
    auto *view = new PaneroActivityView(Flyout, scope, window);
    s_flyout = view;
    view->m_closeWhenDone = forNewJob;
    view->refresh();
    view->adjustSize();
    QPoint pos;
    if (anchor && anchor->isVisible()) {
        // under the button, right edges aligned
        pos = anchor->mapToGlobal(QPoint(anchor->width(), anchor->height() + 4)) - QPoint(view->width(), 0);
    } else if (window) {
        pos = window->mapToGlobal(QPoint(window->width() - view->width() - 12, 48));
    }
    if (QScreen *screen = QGuiApplication::screenAt(pos.isNull() ? QCursor::pos() : pos)) {
        const QRect area = screen->availableGeometry();
        pos.setX(qBound(area.left() + 4, pos.x(), qMax(area.left() + 4, area.right() - view->width() - 4)));
        pos.setY(qBound(area.top() + 4, pos.y(), qMax(area.top() + 4, area.bottom() - view->height() - 4)));
    }
    view->move(pos);
    view->show();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // for the window tests: where "Open in a Window" is
        if (auto *open = view->findChild<QPushButton *>(QStringLiteral("paneroActivityOpenWindow"))) {
            const QPoint at = open->mapToGlobal(open->rect().center());
            fprintf(stderr, "ui: activity flyout open-window at %d,%d\n", at.x(), at.y());
        }
        fprintf(stderr, "ui: activity flyout at %d,%d size %dx%d\n", view->x(), view->y(), view->width(), view->height());
        auto *show = view->findChild<QPushButton *>(QStringLiteral("paneroActivityInterruptedShow"));
        if (show && show->isVisibleTo(view)) {
            const QPoint at = show->mapToGlobal(show->rect().center());
            fprintf(stderr, "ui: activity flyout interrupted-show at %d,%d\n", at.x(), at.y());
        }
    }
    // mockups: PANERO_DEV_ACTIVITY_GRAB=/path.png saves the view itself (Xvfb has no frames)
    const QString grab = qEnvironmentVariable("PANERO_DEV_ACTIVITY_GRAB");
    if (!grab.isEmpty())
        QTimer::singleShot(1200, view, [view, grab]() { view->grab().save(grab); });
}

void PaneroActivityView::showWindow(QWidget *parent, const QString &source)
{
    if (!s_window) {
        QWidget *main = parent ? parent->window() : nullptr;
        auto *view = new PaneroActivityView(Window, Scope::Files, main);
        s_window = view;
        if (main)
            view->move(main->mapToGlobal(QPoint((main->width() - view->width()) / 2, (main->height() - view->height()) / 2)));
    }
    s_window->selectSource(source);
    PaneroWindowFront::bring(s_window);
    const QString grab = qEnvironmentVariable("PANERO_DEV_ACTIVITY_GRAB");
    if (!grab.isEmpty()) {
        QPointer<PaneroActivityView> view = s_window;
        QTimer::singleShot(1200, view, [view, grab]() {
            if (view)
                view->grab().save(grab);
        });
    }
}

PaneroActivityView::PaneroActivityView(Design design, Scope scope, QWidget *parent)
    : QFrame(parent, design == Flyout ? Qt::Popup : Qt::Window)
    , m_design(design)
    , m_scope(scope)
{
    // the Activity button's flyout: the file operations only; the Cloud button's: all drives
    if (design == Flyout)
        m_source = scope == Scope::Files ? QStringLiteral("files") : QStringLiteral("cloud");
    setObjectName(QStringLiteral("paneroActivity"));
    setAttribute(Qt::WA_DeleteOnClose);
    // a click on the toolbar button while the flyout is open only closes it
    setAttribute(Qt::WA_NoMouseReplay);
    setWindowTitle(i18n("Activity"));
    setProperty("design", design == Flyout ? QStringLiteral("flyout") : QStringLiteral("window"));
    setStyleSheet(QStringLiteral(
        "QFrame#paneroActivity[design=\"flyout\"] { border: 1px solid palette(mid); background: palette(window); }"
        "QPushButton#paneroActivityAction { border: 1px solid palette(midlight); border-radius: 6px; padding: 3px 10px;"
        " background: palette(base); }"
        "QPushButton#paneroActivityAction:hover { border-color: palette(highlight); }"
        "QPushButton#paneroActivityAction:disabled { color: palette(mid); }"
        "QToolButton#paneroActivityTab { border: 1px solid transparent; border-radius: 7px; padding: 3px 10px; }"
        "QToolButton#paneroActivityTab:checked { background: palette(base); border: 1px solid palette(mid); }"
        "QToolButton#paneroActivityTab:hover:!checked { background: palette(midlight); }"
        "QFrame#paneroActivityCard { border: 1px solid palette(midlight); border-radius: 10px; background: palette(base); }"
        "QFrame#paneroActivityRow { border-radius: 8px; }"
        "QFrame#paneroActivityRow:hover { background: palette(midlight); }"
        "QFrame#paneroActivityRow QProgressBar { border: none; border-radius: 2px; background: palette(midlight); max-height: 4px; }"
        "QFrame#paneroActivityRow QProgressBar::chunk { border-radius: 2px; background: palette(highlight); }"
        "QScrollArea#paneroActivityScroll, QScrollArea#paneroActivityScroll > QWidget > QWidget { background: transparent; border: none; }"
        "QListWidget#paneroActivitySources { border: none; background: transparent; }"
        "QListWidget#paneroActivitySources::item { border-radius: 8px; padding: 6px 6px; margin: 1px 0; }"
        "QListWidget#paneroActivitySources::item:selected { background: palette(highlight); color: palette(highlighted-text); }"
        "QTreeWidget#paneroActivityHistory { border: 1px solid palette(midlight); border-radius: 10px; background: palette(base);"
        " padding: 4px; }"
        "QTreeWidget#paneroActivityHistory::item { padding: 5px 4px; border: none; }"
        "QTreeWidget#paneroActivityHistory::item:selected { background: palette(highlight); color: palette(highlighted-text); }"
        "QTreeWidget#paneroActivityHistory QHeaderView::section { border: none; padding: 4px 8px; background: palette(base);"
        " color: palette(placeholder-text); }"));
    if (design == Flyout)
        buildFlyout();
    else
        buildWindow();
    connect(PaneroActivity::self(), &PaneroActivity::changed, this, &PaneroActivityView::refresh);
    if (s_undo && m_scope == Scope::Files) {
        auto follow = [this]() {
            if (!m_undo || !s_undo)
                return;
            m_undo->setText(plain(s_undo->text()));
            m_undo->setEnabled(s_undo->isEnabled());
        };
        connect(s_undo, &QAction::changed, this, follow);
        follow();
    } else {
        m_undo->hide();
    }
    if (m_pauseAll && m_scope == Scope::Cloud)
        m_pauseAll->hide(); // pauses file operations only
    if (m_pauseAll && m_scope == Scope::Files) {
        auto follow = [this]() {
            if (!m_pauseAll)
                return;
            m_pauseAll->setVisible(s_pauseAll && s_pauseAll->isVisible());
            if (s_pauseAll) {
                m_pauseAll->setIcon(s_pauseAll->icon());
                m_pauseAll->setToolTip(plain(s_pauseAll->text()));
            }
        };
        if (s_pauseAll)
            connect(s_pauseAll, &QAction::changed, this, follow);
        follow();
    }
}

void PaneroActivityView::showEvent(QShowEvent *event)
{
    QFrame::showEvent(event);
    PaneroActivity::self()->setWatched(true);
    trace();
}

void PaneroActivityView::hideEvent(QHideEvent *event)
{
    PaneroActivity::self()->setWatched(false);
    QFrame::hideEvent(event);
}

void PaneroActivityView::buildFlyout()
{
    setFixedWidth(450);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 12, 14, 10);
    outer->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(m_scope == Scope::Files ? i18n("Activity") : i18n("Cloud Drives"), this);
    if (m_scope == Scope::Cloud)
        setWindowTitle(i18n("Cloud Drives"));
    QFont f = title->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.25);
    title->setFont(f);
    header->addWidget(title, 1);
    m_pauseAll = iconButton(QStringLiteral("media-playback-pause"), i18n("Pause All"), this);
    connect(m_pauseAll, &QToolButton::clicked, this, []() {
        if (s_pauseAll)
            s_pauseAll->trigger();
    });
    header->addWidget(m_pauseAll);
    auto *more = iconButton(QStringLiteral("overflow-menu"), i18n("More"), this);
    if (!QIcon::hasThemeIcon(QStringLiteral("overflow-menu")))
        more->setIcon(Icon(QStringLiteral("application-menu")));
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    if (s_queueMode && m_scope == Scope::Files)
        menu->addAction(s_queueMode);
    menu->addSeparator();
    // the history of what this flyout shows
    const QString scope = m_source;
    menu->addAction(Icon(QStringLiteral("edit-clear-history")), i18n("Clear History"), this, [scope]() {
        PaneroActivity::self()->clearHistory(scope);
    });
    more->setMenu(menu);
    header->addWidget(more);
    outer->addLayout(header);

    // the tabs: All, Files, one per cloud drive
    m_tabsRow = new QHBoxLayout;
    m_tabsRow->setSpacing(4);
    m_tabs = new QButtonGroup(this);
    outer->addLayout(m_tabsRow);
    buildInterrupted(outer);

    // the status of the tab
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("paneroActivityCard"));
    auto *cardRow = new QHBoxLayout(card);
    cardRow->setContentsMargins(12, 10, 12, 10);
    cardRow->setSpacing(12);
    m_statusIcon = new QLabel(card);
    m_statusIcon->setFixedSize(32, 32);
    cardRow->addWidget(m_statusIcon);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(1);
    m_statusTitle = new QLabel(card);
    m_statusTitle->setTextFormat(Qt::PlainText);
    QFont tf = m_statusTitle->font();
    tf.setBold(true);
    m_statusTitle->setFont(tf);
    texts->addWidget(m_statusTitle);
    m_statusDetail = secondary(QString(), card);
    m_statusDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    texts->addWidget(m_statusDetail);
    cardRow->addLayout(texts, 1);
    if (m_scope == Scope::Cloud) {
        // the drive shown: open it in the panel
        m_openFolder = smallButton(i18n("Open"), card);
        m_openFolder->setObjectName(QStringLiteral("paneroActivityOpenDrive"));
        connect(m_openFolder, &QPushButton::clicked, this, [this]() {
            const PaneroActivitySource source = PaneroActivity::self()->source(m_source);
            close();
            openOrAct(source);
        });
        cardRow->addWidget(m_openFolder);
    }
    outer->addWidget(card);

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("paneroActivityScroll"));
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget(scroll);
    auto *content = new QVBoxLayout(body);
    content->setContentsMargins(0, 0, 4, 0);
    content->setSpacing(2);
    m_runningTitle = sectionTitle(i18n("In progress"), body);
    content->addWidget(m_runningTitle);
    m_running = new QVBoxLayout;
    m_running->setSpacing(2);
    content->addLayout(m_running);
    m_historyBox = new QVBoxLayout;
    m_historyBox->setSpacing(2);
    content->addLayout(m_historyBox);
    m_empty = secondary(m_scope == Scope::Files ? i18n("Nothing yet. Copies, moves and deletions appear here.")
                                                : i18n("Nothing yet. Uploads and downloads of your cloud drives appear here."),
                        body);
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setContentsMargins(12, 24, 12, 24);
    content->addWidget(m_empty);
    content->addStretch(1);
    scroll->setWidget(body);
    scroll->setFixedHeight(400);
    outer->addWidget(scroll, 1);

    auto *footer = new QHBoxLayout;
    m_undo = smallButton(i18n("Undo"), this);
    m_undo->setIcon(Icon(QStringLiteral("edit-undo")));
    connect(m_undo, &QPushButton::clicked, this, []() {
        if (s_undo)
            s_undo->trigger();
    });
    footer->addWidget(m_undo);
    footer->addStretch(1);
    auto *open = smallButton(i18n("Open in a Window"), this);
    open->setObjectName(QStringLiteral("paneroActivityOpenWindow"));
    open->setIcon(Icon(QStringLiteral("window-new")));
    connect(open, &QPushButton::clicked, this, [this]() {
        const QString source = m_source;
        QWidget *main = parentWidget() ? parentWidget()->window() : nullptr;
        close();
        showWindow(main, source);
    });
    footer->addWidget(open);
    outer->addLayout(footer);
}

void PaneroActivityView::buildInterrupted(QBoxLayout *outer)
{
    // operations a crash or a forced stop interrupted (25A, D-057 C1): until the user
    // has decided about them, here as well as in the notice at start
    m_interrupted = new QFrame(this);
    m_interrupted->setObjectName(QStringLiteral("paneroActivityInterrupted"));
    m_interrupted->setStyleSheet(QStringLiteral("QFrame#paneroActivityInterrupted { border: 1px solid %1; border-radius: 8px; }")
                                     .arg(PaneroPopup::toneColor(PaneroPopup::Warning).name()));
    auto *row = new QHBoxLayout(m_interrupted);
    row->setContentsMargins(10, 6, 8, 6);
    row->setSpacing(10);
    auto *icon = new QLabel(m_interrupted);
    icon->setPixmap(PaneroPopup::badge(Icon(QStringLiteral("dialog-warning")), PaneroPopup::toneColor(PaneroPopup::Warning),
                                       devicePixelRatioF(), 28));
    row->addWidget(icon);
    m_interruptedText = new QLabel(m_interrupted);
    m_interruptedText->setWordWrap(true);
    row->addWidget(m_interruptedText, 1);
    auto *show = new QPushButton(i18n("Show"), m_interrupted);
    show->setObjectName(QStringLiteral("paneroActivityInterruptedShow"));
    row->addWidget(show);
    connect(show, &QPushButton::clicked, this, [this]() {
        QWidget *owner = parentWidget() ? parentWidget()->window() : nullptr;
        if (m_design == Flyout)
            close();
        PaneroInterrupted::resolve(owner);
    });
    outer->addWidget(m_interrupted);
    auto update = [this]() {
        const QString text = PaneroInterrupted::notice();
        m_interruptedText->setText(text);
        m_interrupted->setVisible(!text.isEmpty());
        if (isVisible())
            adjustSize();
    };
    connect(PaneroOperationJournal::self(), &PaneroOperationJournal::pendingChanged, this, update);
    update();
}

void PaneroActivityView::buildWindow()
{
    resize(980, 640);
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(10, 10, 14, 12);
    outer->setSpacing(14);
    new QShortcut(QKeySequence(Qt::Key_Escape), this, this, &QWidget::close);

    // the places on the left, each with its state
    m_places = new QListWidget(this);
    m_places->setObjectName(QStringLiteral("paneroActivitySources"));
    m_places->setFixedWidth(220);
    m_places->setIconSize(QSize(24, 24));
    m_places->setSpacing(2);
    outer->addWidget(m_places);
    connect(m_places, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_placeIds.size() && m_placeIds.at(row) != m_source) {
            m_source = m_placeIds.at(row);
            refresh();
        }
    });

    auto *right = new QVBoxLayout;
    right->setSpacing(8);
    outer->addLayout(right, 1);
    buildInterrupted(right);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("paneroActivityCard"));
    auto *cardRow = new QHBoxLayout(card);
    cardRow->setContentsMargins(14, 12, 14, 12);
    cardRow->setSpacing(14);
    m_statusIcon = new QLabel(card);
    m_statusIcon->setFixedSize(40, 40);
    cardRow->addWidget(m_statusIcon);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(1);
    m_statusTitle = new QLabel(card);
    m_statusTitle->setTextFormat(Qt::PlainText);
    QFont tf = m_statusTitle->font();
    tf.setBold(true);
    tf.setPointSizeF(tf.pointSizeF() * 1.15);
    m_statusTitle->setFont(tf);
    texts->addWidget(m_statusTitle);
    m_statusDetail = secondary(QString(), card);
    texts->addWidget(m_statusDetail);
    cardRow->addLayout(texts, 1);
    m_openFolder = smallButton(i18n("Open Folder"), card);
    connect(m_openFolder, &QPushButton::clicked, this, [this]() {
        openOrAct(PaneroActivity::self()->source(m_source));
    });
    cardRow->addWidget(m_openFolder);
    right->addWidget(card);

    auto *runningBox = new QWidget(this);
    auto *runningLayout = new QVBoxLayout(runningBox);
    runningLayout->setContentsMargins(0, 0, 0, 0);
    runningLayout->setSpacing(1);
    m_runningTitle = sectionTitle(i18n("In progress"), runningBox);
    runningLayout->addWidget(m_runningTitle);
    m_running = new QVBoxLayout;
    m_running->setSpacing(1);
    runningLayout->addLayout(m_running);
    right->addWidget(runningBox);

    auto *historyHeader = new QHBoxLayout;
    historyHeader->addWidget(sectionTitle(i18n("History"), this), 1);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(i18n("Search activity"));
    m_search->setClearButtonEnabled(true);
    m_search->setMaximumWidth(280);
    connect(m_search, &QLineEdit::textChanged, this, &PaneroActivityView::rebuildHistory);
    historyHeader->addWidget(m_search);
    right->addLayout(historyHeader);

    m_historyTree = new QTreeWidget(this);
    m_historyTree->setObjectName(QStringLiteral("paneroActivityHistory"));
    m_historyTree->setColumnCount(4);
    m_historyTree->setHeaderLabels({i18n("Name"), i18n("What"), i18n("Where"), i18n("When")});
    m_historyTree->setRootIsDecorated(false);
    m_historyTree->setItemDelegate(new PaneroNoFocusFrameDelegate(m_historyTree));
    m_historyTree->setIconSize(QSize(18, 18));
    m_historyTree->header()->setStretchLastSection(false);
    m_historyTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_historyTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_historyTree->setColumnWidth(1, 200);
    m_historyTree->setColumnWidth(3, 90);
    right->addWidget(m_historyTree, 1);
    m_empty = secondary(i18n("Nothing yet. Copies, moves, deletions and cloud transfers appear here."), this);
    m_empty->setAlignment(Qt::AlignCenter);
    right->addWidget(m_empty, 1);

    auto *footer = new QHBoxLayout;
    m_undo = smallButton(i18n("Undo"), this);
    m_undo->setIcon(Icon(QStringLiteral("edit-undo")));
    connect(m_undo, &QPushButton::clicked, this, []() {
        if (s_undo)
            s_undo->trigger();
    });
    footer->addWidget(m_undo);
    auto *clear = smallButton(i18n("Clear History"), this);
    // the history of the place shown (All activity: everything)
    connect(clear, &QPushButton::clicked, this, [this]() { PaneroActivity::self()->clearHistory(m_source); });
    footer->addWidget(clear);
    footer->addStretch(1);
    m_show = smallButton(i18n("Show"), this);
    m_show->setEnabled(false);
    footer->addWidget(m_show);
    right->addLayout(footer);

    auto showSelected = [this]() {
        QTreeWidgetItem *item = m_historyTree->currentItem();
        if (item && item->data(0, Qt::UserRole).toUrl().isValid())
            PaneroActivity::self()->show(item->data(0, Qt::UserRole).toUrl());
    };
    connect(m_show, &QPushButton::clicked, this, showSelected);
    connect(m_historyTree, &QTreeWidget::itemActivated, this, showSelected);
    connect(m_historyTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        m_show->setEnabled(item && item->data(0, Qt::UserRole).toUrl().isValid());
    });
}

void PaneroActivityView::keyPressEvent(QKeyEvent *event)
{
    // Ctrl+Tab / Ctrl+Page Down: the next tab or place, as in a browser
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    int step = 0;
    if (ctrl && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_PageDown))
        step = 1;
    else if (ctrl && (event->key() == Qt::Key_Backtab || event->key() == Qt::Key_PageUp))
        step = -1;
    if (step == 0 || m_placeIds.isEmpty()) {
        QFrame::keyPressEvent(event);
        return;
    }
    const int count = int(m_placeIds.size());
    const int next = (int(m_placeIds.indexOf(m_source)) + step + count) % count;
    selectSource(m_placeIds.at(next));
    event->accept();
}

bool PaneroActivityView::event(QEvent *event)
{
    // the flyout opened for a new job stays once it is used (a click, a key or the
    // wheel); the pointer only passing over it does not count (25A, the owner's bug:
    // it then stayed open for good), it only postpones the closing
    if (m_closeWhenDone
        && (event->type() == QEvent::KeyPress || event->type() == QEvent::MouseButtonPress || event->type() == QEvent::Wheel)) {
        m_closeWhenDone = false;
        if (m_closeTimer)
            m_closeTimer->stop();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: activity flyout stays (used)\n");
    }
    // Ctrl+Tab would otherwise move the focus before keyPressEvent() sees it
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if ((key->modifiers() & Qt::ControlModifier) && (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab)) {
            keyPressEvent(key);
            return true;
        }
    }
    return QFrame::event(event);
}

void PaneroActivityView::selectSource(const QString &id)
{
    m_source = id;
    refresh();
}

void PaneroActivityView::rebuildPlaces(const QList<PaneroActivitySource> &sources)
{
    QList<PaneroActivitySource> drives;
    for (const PaneroActivitySource &s : sources) {
        if (s.id != QLatin1String("files"))
            drives << s;
    }
    QStringList ids, labels;
    QList<QIcon> icons;
    if (m_design == Window) {
        ids << QString() << QStringLiteral("files");
        labels << i18n("All activity") << i18n("Files");
        if (drives.size() >= 2) {
            ids << QStringLiteral("cloud");
            labels << i18n("All cloud drives");
        }
    } else if (m_scope == Scope::Files) {
        ids << QStringLiteral("files"); // no tabs: the file operations only
        labels << i18n("Files");
    } else {
        ids << QStringLiteral("cloud");
        labels << i18nc("@title:tab all cloud drives", "All");
        icons << QIcon();
    }
    if (m_design == Window || (m_scope == Scope::Cloud && drives.size() >= 2)) {
        for (const PaneroActivitySource &s : qAsConst(drives)) {
            ids << s.id;
            labels << s.label;
            icons << s.icon;
        }
    }
    if (m_source == QLatin1String("cloud") && !ids.contains(m_source) && drives.size() == 1)
        m_source = drives.first().id; // the Cloud flyout's "Open in a Window" with one drive
    if (!ids.contains(m_source))
        m_source = ids.first();
    if (m_design == Flyout) {
        const bool tabs = ids.size() > 1;
        if (ids != m_placeIds || labels != m_placeLabels) {
            for (QAbstractButton *b : m_tabs->buttons()) {
                m_tabs->removeButton(b);
                b->deleteLater();
            }
            while (QLayoutItem *item = m_tabsRow->takeAt(0))
                delete item;
            for (int i = 0; tabs && i < ids.size(); ++i) {
                auto *tab = new QToolButton(this);
                tab->setObjectName(QStringLiteral("paneroActivityTab"));
                tab->setText(labels.at(i));
                if (i < icons.size() && !icons.at(i).isNull()) {
                    tab->setIcon(icons.at(i));
                    tab->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
                }
                tab->setCheckable(true);
                tab->setMaximumWidth(150);
                m_tabs->addButton(tab, i);
                m_tabsRow->addWidget(tab);
                const QString id = ids.at(i);
                connect(tab, &QToolButton::clicked, this, [this, id]() { selectSource(id); });
            }
            if (tabs)
                m_tabsRow->addStretch(1);
        }
        if (QAbstractButton *b = m_tabs->button(ids.indexOf(m_source)))
            b->setChecked(true);
    } else {
        // the window: the state of each place, refreshed every time
        const QSignalBlocker blocker(m_places);
        if (ids != m_placeIds) {
            m_places->clear();
            for (int i = 0; i < ids.size(); ++i)
                m_places->addItem(new QListWidgetItem);
        }
        const PaneroActivitySource all = PaneroActivity::self()->overall();
        for (int i = 0; i < ids.size(); ++i) {
            const PaneroActivitySource s = i == 0 ? all : PaneroActivity::self()->source(ids.at(i));
            QListWidgetItem *item = m_places->item(i);
            item->setIcon(QIcon(placePixmap(s, 24, devicePixelRatioF())));
            item->setText(labels.at(i) + QLatin1Char('\n') + s.status);
            item->setToolTip(s.detail);
        }
        m_places->setCurrentRow(ids.indexOf(m_source));
    }
    m_placeIds = ids;
    m_placeLabels = labels;
}

void PaneroActivityView::updateStatus(const PaneroActivitySource &s)
{
    const int side = m_design == Flyout ? 32 : 40;
    m_statusIcon->setPixmap(placePixmap(s, side, devicePixelRatioF()));
    m_statusTitle->setText(m_design == Window && !m_source.isEmpty() ? i18nc("drive: status", "%1 · %2", s.label, s.status) : s.status);
    m_statusDetail->setText(s.detail);
    m_statusDetail->setToolTip(s.detail);
    if (m_openFolder) {
        m_openFolder->setText(!s.actionText.isEmpty() ? s.actionText : m_design == Flyout ? i18n("Open") : i18n("Open Folder"));
        m_openFolder->setVisible(!s.folder.isEmpty() || !s.actionText.isEmpty());
    }
}

void PaneroActivityView::updateTransfers(const QList<PaneroActivityTransfer> &transfers)
{
    QSet<QString> keep;
    int index = 0;
    for (const PaneroActivityTransfer &t : transfers) {
        if (!PaneroActivity::inScope(t.source, m_source))
            continue;
        keep.insert(t.key);
        PaneroActivityTransferRow *row = m_rows.value(t.key);
        if (!row) {
            row = new PaneroActivityTransferRow(m_design == Window, m_runningTitle->parentWidget());
            m_rows.insert(t.key, row);
        }
        row->update(t);
        if (m_running->indexOf(row) != index) {
            m_running->removeWidget(row);
            m_running->insertWidget(index, row);
        }
        row->show();
        ++index;
    }
    for (auto it = m_rows.begin(); it != m_rows.end();) {
        if (keep.contains(it.key())) {
            ++it;
            continue;
        }
        m_running->removeWidget(it.value());
        it.value()->deleteLater();
        it = m_rows.erase(it);
    }
    m_runningTitle->setVisible(index > 0);
}

QWidget *PaneroActivityView::historyRow(const PaneroActivityEntry &e)
{
    auto *rowFrame = new QFrame(m_runningTitle->parentWidget());
    rowFrame->setObjectName(QStringLiteral("paneroActivityRow"));
    auto *grid = new QGridLayout(rowFrame);
    grid->setContentsMargins(8, 5, 6, 5);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(1);
    auto *icon = new QLabel(rowFrame);
    icon->setPixmap(itemIcon(e.name, e.folder, e.multiple).pixmap(24, 24));
    grid->addWidget(icon, 0, 0, 2, 1, Qt::AlignVCenter);
    auto *name = new QLabel(e.name, rowFrame);
    name->setTextFormat(Qt::PlainText);
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont f = name->font();
    f.setBold(true);
    name->setFont(f);
    name->setToolTip(e.name);
    grid->addWidget(name, 0, 1);
    auto *what = new QWidget(rowFrame);
    auto *whatRow = new QHBoxLayout(what);
    whatRow->setContentsMargins(0, 0, 0, 0);
    whatRow->setSpacing(5);
    auto *actionIconLabel = new QLabel(what);
    actionIconLabel->setPixmap(PaneroActivity::actionIcon(e.action).pixmap(14, 14));
    whatRow->addWidget(actionIconLabel);
    auto *whatLabel = secondary(whatText(e), what);
    whatLabel->setToolTip(e.result == PaneroActivityEntry::Failed && !e.detail.isEmpty() ? e.detail : whatLabel->text());
    whatLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (e.action == PaneroActivityEntry::Deleted || e.result == PaneroActivityEntry::Failed)
        setDanger(whatLabel);
    whatRow->addWidget(whatLabel, 1);
    grid->addWidget(what, 1, 1);
    grid->addWidget(secondary(QLocale().toString(e.when.time(), QLocale::ShortFormat), rowFrame), 0, 2, Qt::AlignRight);
    if (e.show.isValid()) {
        auto *show = smallButton(i18n("Show"), rowFrame);
        show->setToolTip(e.show.toDisplayString(QUrl::PreferLocalFile));
        const QUrl url = e.show;
        connect(show, &QPushButton::clicked, this, [this, url]() {
            close();
            PaneroActivity::self()->show(url);
        });
        grid->addWidget(show, 1, 2, Qt::AlignRight);
    }
    grid->setColumnStretch(1, 1);
    return rowFrame;
}

void PaneroActivityView::rebuildHistory()
{
    PaneroActivity *activity = PaneroActivity::self();
    const QString filter = m_search ? m_search->text().trimmed() : QString();
    m_shownRevision = activity->historyRevision();
    m_shownFilter = m_source + QLatin1Char('\n') + filter;
    int shown = 0;
    if (m_design == Flyout) {
        while (QLayoutItem *item = m_historyBox->takeAt(0)) {
            if (QWidget *w = item->widget())
                w->deleteLater();
            delete item;
        }
        QString day;
        for (const PaneroActivityEntry &e : activity->history()) {
            if (!PaneroActivity::inScope(e.source, m_source))
                continue;
            if (++shown > FlyoutHistory)
                break;
            if (dayOf(e.when) != day) {
                day = dayOf(e.when);
                m_historyBox->addWidget(sectionTitle(day, m_runningTitle->parentWidget()));
            }
            m_historyBox->addWidget(historyRow(e));
        }
    } else {
        const QUrl selected = m_historyTree->currentItem() ? m_historyTree->currentItem()->data(0, Qt::UserRole).toUrl() : QUrl();
        m_historyTree->clear();
        QString day;
        for (const PaneroActivityEntry &e : activity->history()) {
            if (!PaneroActivity::inScope(e.source, m_source) || !matches(e, filter))
                continue;
            ++shown;
            if (dayOf(e.when) != day) {
                day = dayOf(e.when);
                auto *group = new QTreeWidgetItem(m_historyTree, {day.toUpper()});
                QFont f = group->font(0);
                f.setBold(true);
                f.setPointSizeF(f.pointSizeF() * 0.85);
                group->setFont(0, f);
                group->setForeground(0, m_historyTree->palette().color(QPalette::PlaceholderText));
                group->setSizeHint(0, QSize(0, 34));
                group->setFirstColumnSpanned(true);
                group->setFlags(Qt::ItemIsEnabled);
            }
            const QString where = e.action == PaneroActivityEntry::Renamed && !e.detail.isEmpty()
                ? i18nc("history: folder (was old name)", "%1 (%2)", e.where, e.detail)
                : e.where;
            auto *item = new QTreeWidgetItem(m_historyTree, {e.name, PaneroActivity::actionText(e.action) + resultSuffix(e), where,
                                                             QLocale().toString(e.when.time(), QLocale::ShortFormat)});
            item->setIcon(0, itemIcon(e.name, e.folder, e.multiple));
            item->setIcon(1, PaneroActivity::actionIcon(e.action));
            item->setToolTip(0, e.show.isValid() ? e.show.toDisplayString(QUrl::PreferLocalFile) : e.name);
            if (e.result == PaneroActivityEntry::Failed)
                item->setToolTip(1, e.detail);
            if (e.action == PaneroActivityEntry::Deleted || e.result == PaneroActivityEntry::Failed)
                item->setForeground(1, Danger);
            item->setData(0, Qt::UserRole, e.show);
            if (selected.isValid() && e.show == selected)
                m_historyTree->setCurrentItem(item);
        }
        m_historyTree->setVisible(shown > 0 || !filter.isEmpty());
    }
    m_empty->setVisible(shown == 0 && filter.isEmpty());
}

void PaneroActivityView::refresh()
{
    PaneroActivity *activity = PaneroActivity::self();
    const QList<PaneroActivitySource> sources = activity->sources();
    rebuildPlaces(sources);
    updateStatus(m_source.isEmpty() ? activity->overall() : activity->source(m_source));
    updateTransfers(activity->transfers());
    if (m_closeWhenDone)
        scheduleCloseWhenDone();
    const QString filter = m_source + QLatin1Char('\n') + (m_search ? m_search->text().trimmed() : QString());
    if (m_shownRevision != activity->historyRevision() || m_shownFilter != filter)
        rebuildHistory();
    if (isVisible())
        trace();
}

bool PaneroActivityView::fileJobsRunning() const
{
    // only file operations count: a cloud drive that syncs all the time would
    // otherwise keep the flyout open for good
    for (auto it = m_rows.cbegin(); it != m_rows.cend(); ++it) {
        if (it.key().startsWith(QLatin1String("job:")))
            return true;
    }
    return false;
}

void PaneroActivityView::scheduleCloseWhenDone()
{
    // dev.4 (owner): a short copy is over before the flyout is read; it closes by
    // itself a moment after the file operations are done (the history shows what
    // happened). While the pointer is over it, the closing waits.
    if (fileJobsRunning()) {
        if (m_closeTimer)
            m_closeTimer->stop();
        return;
    }
    if (!m_closeTimer) {
        m_closeTimer = new QTimer(this);
        m_closeTimer->setSingleShot(true);
        m_closeTimer->setInterval(2000);
        connect(m_closeTimer, &QTimer::timeout, this, [this]() {
            if (!m_closeWhenDone || fileJobsRunning())
                return;
            // the geometry, not underMouse(): a window that appears under a pointer
            // that does not move gets no Enter event
            if (rect().contains(mapFromGlobal(QCursor::pos()))) {
                if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                    fprintf(stderr, "ui: activity flyout waits (pointer over it)\n");
                m_closeTimer->start();
                return;
            }
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                fprintf(stderr, "ui: activity flyout closed (done)\n");
            close();
        });
    }
    if (!m_closeTimer->isActive())
        m_closeTimer->start();
}

void PaneroActivityView::trace()
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    int files = 0, cloud = 0;
    for (const PaneroActivityEntry &e : PaneroActivity::self()->history()) {
        if (!PaneroActivity::inScope(e.source, m_source))
            continue;
        ++(e.source == QLatin1String("files") ? files : cloud);
    }
    QString line = QString::asprintf("ui: activity design=%s scope=%s source=%s running=%d files=%d cloud=%d",
                                           m_design == Flyout ? "flyout" : "window",
                                           m_design == Window ? "all" : m_scope == Scope::Files ? "files" : "cloud",
                                           m_source.isEmpty() ? "all" : qPrintable(m_source), int(m_rows.size()), files, cloud);
    if (m_design == Window && !m_rows.isEmpty()) {
        for (PaneroActivityTransferRow *row : qAsConst(m_rows))
            fprintf(stderr, "ui: activity window row %s\n", qPrintable(row->geometryTrace()));
    }
    if (m_openFolder && m_openFolder->isVisible() && !m_source.isEmpty()) {
        const QPoint at = m_openFolder->mapToGlobal(m_openFolder->rect().center());
        line += QStringLiteral("\nui: activity status \"%1\" button \"%2\" at %3,%4").arg(m_statusTitle->text(), m_openFolder->text()).arg(at.x()).arg(at.y());
    }
    if (line == m_traced)
        return; // only what changed
    m_traced = line;
    fprintf(stderr, "%s\n", qPrintable(line));
}
