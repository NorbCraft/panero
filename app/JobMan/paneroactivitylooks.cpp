/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroactivitylooks.h"
#include "../Dialogs/paneropopup.h"
#include "../icon.h"
#include "paneroactivity.h"
#include "panerojobwindow.h"

#include <KIO/Global>
#include <KLocalizedString>

#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QToolBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusMessage>
#endif

namespace
{
bool tracing()
{
    static const bool on = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    return on;
}

QColor faded(QColor color, qreal alpha)
{
    color.setAlphaF(alpha);
    return color;
}

QColor accent()
{
    return PaneroPopup::toneColor(PaneroPopup::Information);
}

/// "48 %", "48 %  ·  0:12 left", "Paused  ·  48 %"
QString numbers(const PaneroActivityLooks::Summary &s, qint64 left)
{
    QString text = i18nc("activity: percent done", "%1 %", s.percent);
    if (s.paused)
        return i18nc("activity: paused, percent done", "Paused  ·  %1", text);
    if (left >= 0)
        text = i18nc("activity: percent, time left", "%1  ·  %2 left", text, PaneroJobWindow::formatDuration(left));
    return text;
}

// ---------------------------------------------------------------------------
// e: a thin line along the toolbar's bottom edge

class ProgressLine : public QWidget
{
public:
    ProgressLine(QToolBar *bar)
        : QWidget(bar->window())
        , m_bar(bar)
    {
        setObjectName(QStringLiteral("paneroActivityLine"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        bar->installEventFilter(this);
        hide();
        QObject::connect(PaneroActivity::self(), &PaneroActivity::changed, this, [this]() { refresh(); });
        refresh();
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Move || event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::Hide)
            place();
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), faded(palette().color(QPalette::WindowText), 0.10));
        p.fillRect(QRect(0, 0, width() * m_percent / 100, height()), accent());
    }

private:
    void place()
    {
        if (!m_bar)
            return;
        const QRect r(m_bar->mapTo(parentWidget(), QPoint(0, 0)), m_bar->size());
        setGeometry(0, r.bottom() - 2, parentWidget()->width(), 3);
        raise();
    }

    void refresh()
    {
        const PaneroActivityLooks::Summary s = PaneroActivityLooks::summarize();
        const bool show = s.running > 0 && m_bar && m_bar->isVisible();
        const int percent = qBound(2, s.percent, 100);
        if (show != isVisible()) {
            if (show)
                place();
            setVisible(show);
            if (tracing())
                fprintf(stderr, "ui: activity line %s\n", show ? "shown" : "hidden");
        }
        if (percent != m_percent) {
            m_percent = percent;
            update();
        }
    }

    QPointer<QToolBar> m_bar;
    int m_percent = 0;
};

// ---------------------------------------------------------------------------
// g: a small card at the window's bottom right

class CornerCard : public QFrame
{
public:
    explicit CornerCard(QMainWindow *window)
        : QFrame(window->centralWidget())
        , m_window(window)
    {
        setObjectName(QStringLiteral("paneroActivityCard"));
        setAttribute(Qt::WA_StyledBackground);
        const QColor ink = palette().color(QPalette::WindowText);
        setStyleSheet(QStringLiteral("#paneroActivityCard { background: %1; border: 1px solid %2; border-radius: 10px; }")
                          .arg(palette().color(QPalette::Base).name(), faded(ink, 0.18).name(QColor::HexArgb)));
        auto *shadow = new QGraphicsDropShadowEffect(this);
        shadow->setBlurRadius(24);
        shadow->setOffset(0, 4);
        shadow->setColor(faded(Qt::black, 0.28));
        setGraphicsEffect(shadow);
        setCursor(Qt::PointingHandCursor);
        setToolTip(i18n("Show the progress window"));

        // the badge on the left; the title and the buttons, the bar, the numbers
        auto *grid = new QGridLayout(this);
        grid->setContentsMargins(14, 10, 8, 12);
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(5);
        m_badge = new QLabel(this);
        grid->addWidget(m_badge, 0, 0, 3, 1, Qt::AlignTop);
        m_title = new QLabel(this);
        QFont bold = m_title->font();
        bold.setBold(true);
        m_title->setFont(bold);
        m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        grid->addWidget(m_title, 0, 1);
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(0);
        m_pause = tool(QStringLiteral("media-playback-pause"), i18n("Pause"));
        m_cancel = tool(QStringLiteral("process-stop"), i18n("Cancel"));
        m_close = tool(QStringLiteral("window-close"), i18n("Hide until the next operation (the Activity button keeps showing it)"));
        buttons->addWidget(m_pause);
        buttons->addWidget(m_cancel);
        buttons->addWidget(m_close);
        grid->addLayout(buttons, 0, 2);
        m_bar = new QWidget(this);
        m_bar->setFixedHeight(6);
        m_bar->installEventFilter(this);
        grid->addWidget(m_bar, 1, 1, 1, 2);
        m_line = new QLabel(this);
        m_line->setStyleSheet(QStringLiteral("color: %1;").arg(faded(ink, 0.68).name(QColor::HexArgb)));
        grid->addWidget(m_line, 2, 1, 1, 2);
        grid->setColumnStretch(1, 1);
        connect(m_pause, &QToolButton::clicked, this, [this]() {
            if (m_summary.pauseResume)
                m_summary.pauseResume();
        });
        connect(m_cancel, &QToolButton::clicked, this, [this]() {
            if (m_summary.cancel)
                m_summary.cancel();
        });
        connect(m_close, &QToolButton::clicked, this, [this]() {
            m_dismissed = m_summary.key;
            refresh();
        });
        setFixedWidth(400);
        hide();
        window->centralWidget()->installEventFilter(this);
        m_wait.setSingleShot(true);
        connect(&m_wait, &QTimer::timeout, this, [this]() { refresh(); });
        connect(PaneroActivity::self(), &PaneroActivity::changed, this, [this]() { refresh(); });
        refresh();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_bar && event->type() == QEvent::Paint) {
            QPainter p(m_bar);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            const QRectF r = m_bar->rect();
            p.setBrush(faded(palette().color(QPalette::WindowText), 0.12));
            p.drawRoundedRect(r, 3, 3);
            p.setBrush(m_summary.paused ? faded(palette().color(QPalette::WindowText), 0.45) : accent());
            p.drawRoundedRect(QRectF(r.left(), r.top(), qMax(6.0, r.width() * m_summary.percent / 100.0), r.height()), 3, 3);
            return true;
        }
        if (watched != m_bar && event->type() == QEvent::Resize)
            place();
        return false;
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_summary.details)
            m_summary.details();
    }

private:
    QToolButton *tool(const QString &icon, const QString &tip)
    {
        auto *b = new QToolButton(this);
        b->setIcon(Icon(icon));
        b->setIconSize(QSize(16, 16));
        b->setAutoRaise(true);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::ArrowCursor);
        return b;
    }

    void place()
    {
        QWidget *area = parentWidget();
        int bottom = area->height() - 14;
        // above the function-key bar
        for (QWidget *w : area->findChildren<QWidget *>()) {
            if (w->inherits("KFnKeys") && w->isVisible()) {
                // and above the panels' status rows
                bottom = qMin(bottom, w->mapTo(area, QPoint(0, 0)).y() - 50);
                break;
            }
        }
        adjustSize();
        move(area->width() - width() - 18, bottom - height());
        raise();
    }

    void refresh()
    {
        m_summary = PaneroActivityLooks::summarize();
        const bool running = m_summary.running > 0;
        if (!running) {
            m_since.invalidate();
            m_dismissed.clear();
            m_meter.reset();
        } else if (!m_since.isValid()) {
            m_since.start();
        }
        // only for an operation that takes a moment (none for a quick rename)
        const bool waited = m_since.isValid() && m_since.elapsed() >= 800;
        if (running && !waited && !m_wait.isActive())
            m_wait.start(850);
        const bool show = running && waited && m_dismissed != m_summary.key;
        if (show) {
            const qint64 left = m_meter.secondsLeft(m_summary.done, m_summary.total, m_summary.paused);
            m_title->setText(m_title->fontMetrics().elidedText(m_summary.what, Qt::ElideMiddle, m_title->width() > 40 ? m_title->width() : 220));
            QString line = numbers(m_summary, left);
            if (m_summary.total > 0)
                line = i18nc("activity card: numbers, amount", "%1  ·  %2 of %3", line, KIO::convertSize(m_summary.done), KIO::convertSize(m_summary.total));
            m_line->setText(line);
            m_pause->setIcon(Icon(m_summary.paused ? QStringLiteral("media-playback-start") : QStringLiteral("media-playback-pause")));
            m_pause->setToolTip(m_summary.paused ? i18n("Resume") : i18n("Pause"));
            m_pause->setVisible(bool(m_summary.pauseResume));
            m_cancel->setVisible(bool(m_summary.cancel));
            const qreal dpr = devicePixelRatioF();
            m_badge->setPixmap(PaneroPopup::badge(Icon(QStringLiteral("edit-copy")), accent(), dpr, 36));
            m_bar->update();
        }
        if (show != isVisible()) {
            setVisible(show);
            if (show)
                place();
            if (tracing())
                fprintf(stderr, "ui: activity card %s\n", show ? "shown" : "hidden");
        }
    }

    QPointer<QMainWindow> m_window;
    QLabel *m_badge, *m_title, *m_line;
    QWidget *m_bar;
    QToolButton *m_pause, *m_cancel, *m_close;
    PaneroActivityLooks::Summary m_summary;
    PaneroActivityLooks::RateMeter m_meter;
    QString m_dismissed; ///< the operation whose card was closed
    QElapsedTimer m_since;
    QTimer m_wait;
};

// ---------------------------------------------------------------------------
// f: the status row of the panel the files go to

class PanelRow;
QList<QPointer<PanelRow>> &panelRows()
{
    static QList<QPointer<PanelRow>> rows;
    return rows;
}

class PanelRow : public QWidget
{
public:
    PanelRow(QWidget *panel, QWidget *left, QWidget *right, const std::function<QUrl()> &folder)
        : QWidget(panel)
        , m_left(left)
        , m_right(right)
        , m_folder(folder)
    {
        setObjectName(QStringLiteral("paneroActivityRow"));
        setCursor(Qt::PointingHandCursor);
        setToolTip(i18n("Show the progress window"));
        left->installEventFilter(this);
        right->installEventFilter(this);
        hide();
        panelRows().append(this);
        connect(PaneroActivity::self(), &PaneroActivity::changed, this, [this]() { refresh(); });
    }
    ~PanelRow() override
    {
        panelRows().removeAll(this);
    }

    QUrl folder() const
    {
        return m_folder().adjusted(QUrl::StripTrailingSlash);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Move || event->type() == QEvent::Resize)
            place();
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QColor ink = palette().color(QPalette::WindowText);
        const QColor tint = m_summary.paused ? faded(ink, 0.35) : accent();
        p.fillRect(rect(), palette().color(QPalette::Window));
        // a rounded row as the active panel's, filled to the percentage
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        p.setClipPath(shape);
        p.fillRect(rect(), faded(tint, 0.10));
        const int fill = width() * qBound(0, m_summary.percent, 100) / 100;
        p.fillRect(QRect(0, 0, fill, height()), faded(tint, 0.30));
        p.setClipping(false);
        QFont bold = font();
        bold.setBold(true);
        const QString right = m_numbers;
        const QFontMetrics fm(font()), bm(bold);
        const QRect text = rect().adjusted(10, 0, -10, 0);
        const int rightWidth = fm.horizontalAdvance(right);
        p.setPen(faded(ink, 0.75));
        p.setFont(font());
        p.drawText(text, Qt::AlignRight | Qt::AlignVCenter, right);
        p.setPen(ink);
        p.setFont(bold);
        p.drawText(text.adjusted(0, 0, -rightWidth - 16, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   bm.elidedText(m_summary.what, Qt::ElideMiddle, text.width() - rightWidth - 16));
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_summary.details)
            m_summary.details();
    }

private:
    void place()
    {
        if (!m_left || !m_right)
            return;
        // the frame both labels are in (the panel's status row), else the two labels
        QWidget *box = m_left->parentWidget();
        if (box && box != parentWidget() && box == m_right->parentWidget()) {
            if (!m_boxWatched) {
                box->installEventFilter(this);
                m_boxWatched = true;
            }
            setGeometry(QRect(box->mapTo(parentWidget(), QPoint(0, 0)), box->size()));
        } else {
            const QRect a(m_left->mapTo(parentWidget(), QPoint(0, 0)), m_left->size());
            const QRect b(m_right->mapTo(parentWidget(), QPoint(0, 0)), m_right->size());
            setGeometry(a.united(b));
        }
        raise();
    }

    /// what goes to (or, when no panel shows that, comes from) this panel's folder
    bool mine(const PaneroActivityTransfer &t) const
    {
        const QUrl here = folder();
        const auto shows = [](const QUrl &url) {
            for (const QPointer<PanelRow> &row : panelRows()) {
                if (row && row->parentWidget()->isVisible() && row->folder().matches(url, QUrl::StripTrailingSlash))
                    return true;
            }
            return false;
        };
        if (!t.target.isEmpty() && t.target.matches(here, QUrl::StripTrailingSlash))
            return true;
        return (t.target.isEmpty() || !shows(t.target)) && !t.from.isEmpty() && t.from.matches(here, QUrl::StripTrailingSlash);
    }

    void refresh()
    {
        m_summary = PaneroActivityLooks::summarize([this](const PaneroActivityTransfer &t) { return mine(t); });
        const bool show = m_summary.running > 0;
        if (show) {
            m_numbers = numbers(m_summary, m_meter.secondsLeft(m_summary.done, m_summary.total, m_summary.paused));
            update();
        } else {
            m_meter.reset();
        }
        if (show != isVisible()) {
            if (show)
                place();
            setVisible(show);
            if (tracing())
                fprintf(stderr, "ui: activity row %s in %s\n", show ? "shown" : "hidden", qPrintable(folder().fileName()));
        }
    }

    QPointer<QWidget> m_left, m_right;
    std::function<QUrl()> m_folder;
    PaneroActivityLooks::Summary m_summary;
    PaneroActivityLooks::RateMeter m_meter;
    QString m_numbers;
    bool m_boxWatched = false;
};

// ---------------------------------------------------------------------------
// h: outside Panero: the window title and the taskbar

class OutsideProgress : public QObject
{
public:
    explicit OutsideProgress(QMainWindow *window)
        : QObject(window)
        , m_window(window)
    {
        m_base = window->windowTitle();
        window->installEventFilter(this);
        connect(PaneroActivity::self(), &PaneroActivity::changed, this, [this]() { refresh(); });
        refresh();
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::WindowTitleChange && !m_setting) {
            m_base = m_window->windowTitle();
            if (!m_prefix.isEmpty() && m_base.startsWith(m_prefix))
                m_base = m_base.mid(m_prefix.size());
            QTimer::singleShot(0, this, [this]() { applyTitle(); });
        }
        return false;
    }

private:
    void applyTitle()
    {
        const QString title = m_prefix + m_base;
        if (m_window->windowTitle() == title)
            return;
        m_setting = true;
        m_window->setWindowTitle(title);
        m_setting = false;
    }

    void refresh()
    {
        const PaneroActivityLooks::Summary s = PaneroActivityLooks::summarize();
        const QString prefix = s.running > 0 ? (s.paused ? i18nc("window title while paused", "Paused %1 % · ", s.percent)
                                                         : i18nc("window title while copying", "%1 % · ", s.percent))
                                             : QString();
        if (prefix != m_prefix) {
            m_prefix = prefix;
            applyTitle();
        }
        const int percent = s.running > 0 ? s.percent : -1;
        if (percent == m_sentPercent && s.running == m_sentCount)
            return;
        m_sentPercent = percent;
        m_sentCount = s.running;
        if (tracing())
            fprintf(stderr, "ui: activity outside: title=\"%s\" progress=%d count=%d\n", qPrintable(m_window->windowTitle()), percent, s.running);
#ifndef Q_OS_WIN
        // Ubuntu's dock and KDE's taskbar: a progress bar on the icon; Zorin's taskbar: the count
        QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/io/github/norbcraft/panero"),
                                                          QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"));
        QVariantMap properties;
        properties.insert(QStringLiteral("progress"), qMax(0, percent) / 100.0);
        properties.insert(QStringLiteral("progress-visible"), percent >= 0);
        properties.insert(QStringLiteral("count"), qint64(s.running));
        properties.insert(QStringLiteral("count-visible"), s.running > 0);
        message << QStringLiteral("application://" PANERO_APP_ID ".desktop") << properties;
        QDBusConnection::sessionBus().send(message);
#endif
    }

    QPointer<QMainWindow> m_window;
    QString m_base, m_prefix;
    bool m_setting = false;
    int m_sentPercent = -2;
    int m_sentCount = -1;
};
} // namespace

namespace PaneroActivityLooks
{
char look()
{
    static const char value = []() {
        const QByteArray env = qgetenv("PANERO_ACTIVITY_LOOK").trimmed().toLower();
        return (env.size() == 1 && env.at(0) >= 'a' && env.at(0) <= 'h') ? env.at(0) : 'a';
    }();
    return value;
}

char buttonLook()
{
    const char l = look();
    return (l == 'b' || l == 'c' || l == 'd') ? l : 'a';
}

qint64 RateMeter::secondsLeft(qint64 done, qint64 total, bool paused)
{
    if (!m_clock.isValid())
        m_clock.start();
    const qint64 now = m_clock.elapsed();
    if (paused || total <= 0 || (!m_samples.isEmpty() && done < m_samples.last().second))
        m_samples.clear();
    else if (m_samples.isEmpty() || now - m_samples.last().first >= 200)
        m_samples.append(qMakePair(now, done));
    while (m_samples.size() > 2 && now - m_samples.first().first > 5000)
        m_samples.removeFirst();
    if (m_samples.size() >= 2 && m_samples.last().first - m_samples.first().first >= 1000) {
        const double seconds = (m_samples.last().first - m_samples.first().first) / 1000.0;
        const double speed = double(m_samples.last().second - m_samples.first().second) / seconds;
        if (speed > 0)
            return qint64(double(total - done) / speed);
    }
    return -1;
}

Summary summarize(const std::function<bool(const PaneroActivityTransfer &)> &accept)
{
    Summary s;
    int percentSum = 0;
    for (const PaneroActivityTransfer &t : PaneroActivity::self()->transfers()) {
        if (t.source != QLatin1String("files") || t.queued || (accept && !accept(t)))
            continue;
        if (++s.running == 1) {
            s.what = t.name;
            s.key = t.key;
            s.pauseResume = t.pauseResume;
            s.cancel = t.cancel;
            s.details = t.details;
        }
        s.paused = s.paused || t.paused;
        percentSum += qMax(0, t.percent);
        if (t.total > 0 && t.done >= 0) {
            s.done += t.done;
            s.total += t.total;
        }
    }
    if (s.running > 1) {
        s.what = i18np("1 file operation", "%1 file operations", s.running);
        s.pauseResume = nullptr;
        s.cancel = nullptr;
        s.details = nullptr;
    }
    if (s.total > 0)
        s.percent = int(s.done * 100 / s.total);
    else if (s.running > 0)
        s.percent = percentSum / s.running;
    s.percent = qBound(0, s.percent, 100);
    return s;
}

void attach(QToolBar *bar)
{
    auto *window = qobject_cast<QMainWindow *>(bar ? bar->window() : nullptr);
    if (!window || window->property("paneroActivityLooks").toBool())
        return;
    const char l = look();
    if (l != 'e' && l != 'g' && l != 'h')
        return;
    window->setProperty("paneroActivityLooks", true);
    if (l == 'e')
        new ProgressLine(bar);
    else if (l == 'g' && window->centralWidget())
        new CornerCard(window);
    else if (l == 'h')
        new OutsideProgress(window);
}

void attachPanelRow(QWidget *panel, QWidget *left, QWidget *right, const std::function<QUrl()> &folder)
{
    if (look() == 'f' && panel && left && right)
        new PanelRow(panel, left, right, folder);
}
}
