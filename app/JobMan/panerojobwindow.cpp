/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerojobwindow.h"
#include "paneroactivity.h"
#include "paneroactivitywindow.h"
#include "krjob.h"
#include "../Dialogs/paneropopup.h"
#include "../icon.h"
#include "../krglobal.h"
#include "../panerowording.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDebug>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <KCoreAddons/KFormat>
#include <KI18n/KLocalizedString>
#include <KIOCore/KIO/Global>

#ifdef Q_OS_WIN
#include <QSystemTrayIcon>
#else
#include <KNotifications/KNotification>
#endif

namespace
{
/// A label that shows a long path elided in the middle; the full text is the tooltip.
class ElidedLabel : public QLabel
{
public:
    explicit ElidedLabel(QWidget *parent)
        : QLabel(parent)
    {
        setMinimumWidth(80);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    void setFullText(const QString &text)
    {
        if (text == m_full)
            return;
        m_full = text;
        setToolTip(text);
        updateElided();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        updateElided();
    }

private:
    void updateElided() { setText(fontMetrics().elidedText(m_full, Qt::ElideMiddle, qMax(40, width()))); }
    QString m_full;
};

/// the icon on the window's disc: what the operation does
QString badgeIcon(KrJob *job)
{
    switch (job ? job->type() : KrJob::Copy) {
    case KrJob::Move:
        return QStringLiteral("edit-move");
    case KrJob::Link:
        return QStringLiteral("insert-link");
    case KrJob::Trash:
        return QStringLiteral("user-trash");
    case KrJob::Delete:
        return QStringLiteral("edit-delete");
    case KrJob::Pack:
        return QStringLiteral("archive-insert");
    case KrJob::Unpack:
    case KrJob::Test:
        return QStringLiteral("archive-extract");
    case KrJob::Copy:
        break;
    }
    return QStringLiteral("edit-copy");
}

QString shownUrl(const QUrl &url)
{
    return url.toDisplayString(QUrl::PreferLocalFile | QUrl::StripTrailingSlash);
}

/// "Source" / "Destination" fields from KIO arrive as URLs; show local paths
QString shownField(const QString &value)
{
    const QUrl url(value);
    if (url.isValid() && !url.scheme().isEmpty() && url.scheme().size() > 1)
        return shownUrl(url);
    return value;
}
} // namespace

PaneroJobWindow::PaneroJobWindow(KrJob *job, QWidget *parent, bool background)
    : QDialog(parent, Qt::Window), m_job(job), m_background(background)
{
    setObjectName(QStringLiteral("panero_job_window"));
    setAttribute(Qt::WA_ShowWithoutActivating); // keep typing in the panels
    setWindowIcon(Icon(QStringLiteral("edit-copy")));
    m_summary = summary(job);

    // Panero's pop-up look (D-059, the owner's dev.3 note): the operation's icon on a
    // tinted disc, the heading in bold, the folders with quiet captions, a slim bar in
    // the accent colour, and the buttons as the pop-ups have them
    const QColor accent = job && job->type() == KrJob::Delete ? PaneroPopup::toneColor(PaneroPopup::Danger)
                                                              : PaneroPopup::toneColor(PaneroPopup::Question);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 16);
    layout->setSpacing(14);
    auto *head = new QHBoxLayout;
    head->setSpacing(16);
    m_badge = new QLabel(this);
    m_badge->setObjectName(QStringLiteral("panero_job_badge"));
    m_badge->setFixedSize(48, 48);
    m_badge->setPixmap(PaneroPopup::badge(Icon(badgeIcon(job)), accent, devicePixelRatioF()));
    head->addWidget(m_badge, 0, Qt::AlignTop);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(6);
    auto *titleRow = new QHBoxLayout;
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("panero_job_title"));
    QFont bold = m_title->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.2);
    m_title->setFont(bold);
    m_title->setWordWrap(true);
    titleRow->addWidget(m_title, 1);
    m_percent = new QLabel(this);
    m_percent->setObjectName(QStringLiteral("panero_job_percent"));
    m_percent->setFont(bold);
    titleRow->addWidget(m_percent, 0, Qt::AlignTop);
    texts->addLayout(titleRow);

    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(4);
    m_fromCaption = new QLabel(i18nc("progress window: source of a file operation", "From"), this);
    m_from = new ElidedLabel(this);
    m_toCaption = new QLabel(i18nc("progress window: destination of a file operation", "To"), this);
    m_to = new ElidedLabel(this);
    QPalette quiet = m_fromCaption->palette();
    QColor dim = quiet.color(QPalette::WindowText);
    dim.setAlphaF(0.62);
    quiet.setColor(QPalette::WindowText, dim);
    for (QLabel *caption : {m_fromCaption, m_toCaption}) {
        caption->setPalette(quiet);
        caption->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
    grid->addWidget(m_fromCaption, 0, 0);
    grid->addWidget(m_from, 0, 1);
    grid->addWidget(m_toCaption, 1, 0);
    grid->addWidget(m_to, 1, 1);
    grid->setColumnStretch(1, 1);
    texts->addLayout(grid);
    texts->addSpacing(4);

    m_bar = new QProgressBar(this);
    m_bar->setObjectName(QStringLiteral("panero_job_bar"));
    m_bar->setRange(0, 100);
    m_bar->setValue(0);
    m_bar->setTextVisible(false);
    m_bar->setFixedHeight(8);
    QColor track = palette().color(QPalette::WindowText);
    track.setAlphaF(0.12);
    m_bar->setStyleSheet(QStringLiteral("QProgressBar#panero_job_bar { border: none; border-radius: 4px; background: %1; }"
                                        "QProgressBar#panero_job_bar::chunk { border-radius: 4px; background: %2; }")
                             .arg(track.name(QColor::HexArgb), accent.name()));
    texts->addWidget(m_bar);

    // "23.4 MiB of 300.0 MiB · 32.9 MiB/s · 0:08 left" in one quiet line
    m_amount = new QLabel(this);
    m_amount->setObjectName(QStringLiteral("panero_job_amount"));
    m_amount->setPalette(quiet);
    m_speed = new QLabel(this);
    m_speed->setPalette(quiet);
    auto *numbers = new QHBoxLayout;
    numbers->setSpacing(0);
    numbers->addWidget(m_amount);
    numbers->addStretch(1);
    numbers->addWidget(m_speed);
    texts->addLayout(numbers);
    head->addLayout(texts, 1);
    layout->addLayout(head);

    auto *buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    m_pause = new QPushButton(Icon(QStringLiteral("media-playback-pause")), i18n("&Pause"), this);
    m_pause->setFlat(true);
    m_hide = new QPushButton(i18n("&Keep in Background"), this);
    m_hide->setObjectName(QStringLiteral("paneroPopupPrimary"));
    m_hide->setToolTip(i18n("Hide this window; the job continues. The jobs button on the toolbar shows it again."));
    m_cancel = new QPushButton(i18n("&Cancel"), this);
    m_pause->setAutoDefault(false);
    m_cancel->setAutoDefault(false);
    m_hide->setDefault(true);
    // the pop-ups' buttons: rounded, the default one filled with the accent
    const QString fill = PaneroPopup::toneColor(PaneroPopup::Question).name();
    const QString plain = QStringLiteral("QPushButton { border-radius: 7px; padding: 6px 14px; }");
    m_pause->setStyleSheet(plain);
    m_cancel->setStyleSheet(plain);
    m_hide->setStyleSheet(QStringLiteral("QPushButton#paneroPopupPrimary { background: %1; color: white; border: 1px solid %1;"
                                         " border-radius: 7px; padding: 6px 14px; }"
                                         "QPushButton#paneroPopupPrimary:hover { background: %2; }"
                                         "QPushButton#paneroPopupPrimary:focus { border: 2px solid palette(window-text); }")
                              .arg(fill, QColor(fill).lighter(112).name()));
    buttons->addWidget(m_pause);
    buttons->addStretch(1);
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_hide);
    layout->addLayout(buttons);
    setMinimumWidth(520);
    setMaximumWidth(680);

    connect(m_pause, &QPushButton::clicked, this, &PaneroJobWindow::togglePause);
    connect(m_hide, &QPushButton::clicked, this, &PaneroJobWindow::keepInBackground);
    connect(m_cancel, &QPushButton::clicked, this, [this]() {
        m_cancelled = true;
        if (m_job)
            m_job->cancel();
    });

    m_timer = new QTimer(this);
    m_timer->setInterval(250);
    connect(m_timer, &QTimer::timeout, this, &PaneroJobWindow::tick);
    m_showTimer = new QTimer(this);
    m_showTimer->setSingleShot(true);
    m_showTimer->setInterval(qEnvironmentVariableIsSet("PANERO_JOB_WINDOW_DELAY")
                                 ? qEnvironmentVariableIntValue("PANERO_JOB_WINDOW_DELAY") : 600);
    connect(m_showTimer, &QTimer::timeout, this, [this]() {
        if (m_kjob && !m_background)
            show();
    });

    connect(job, &KrJob::started, this, [this](KIO::Job *kjob) { attach(kjob); });
    connect(job, &KrJob::terminated, this, &PaneroJobWindow::terminated);
    if (job->kioJob())
        attach(job->kioJob());
    tick();
}

QString PaneroJobWindow::summary(KrJob *job)
{
    if (!job)
        return QString();
    const QList<QUrl> sources = job->sources();
    const QString what = sources.count() == 1 ? sources.first().adjusted(QUrl::StripTrailingSlash).fileName()
                                              : i18np("1 item", "%1 items", sources.count());
    QUrl dest = job->destination().adjusted(QUrl::StripTrailingSlash);
    if (sources.count() == 1 && dest.fileName() == what)
        dest = dest.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    const QString where = dest.fileName().isEmpty() ? shownUrl(dest) : dest.fileName();
    switch (job->type()) {
    case KrJob::Copy:
        return i18nc("progress: copying <file(s)> to <folder>", "Copying %1 to %2", what, where);
    case KrJob::Move:
        return i18nc("progress: moving <file(s)> to <folder>", "Moving %1 to %2", what, where);
    case KrJob::Link:
        return i18nc("progress: linking <file(s)> in <folder>", "Linking %1 in %2", what, where);
    case KrJob::Trash:
        return PANERO_TEXT(i18nc("progress: moving <file(s)> to the trash", "Moving %1 to the Trash", what),
                           i18nc("progress: moving <file(s)> to the Windows Recycle Bin", "Moving %1 to the Recycle Bin", what));
    case KrJob::Delete:
        return i18nc("progress: deleting <file(s)>", "Deleting %1", what);
    case KrJob::Pack:
        return i18nc("progress: packing <file(s)> into <archive>", "Packing %1 into %2", what, dest.fileName());
    case KrJob::Unpack:
        return i18nc("progress: unpacking <archive(s)> to <folder>", "Unpacking %1 to %2", what, where);
    case KrJob::Test:
        return i18nc("progress: testing <archive(s)>", "Testing %1", what);
    }
    return job->description();
}

QString PaneroJobWindow::activityTitle(KrJob *job, QString *paths)
{
    paths->clear();
    if (!job || job->sources().isEmpty())
        return summary(job);
    const QList<QUrl> sources = job->sources();
    // the folder the items come from, when they all come from one
    QUrl from = sources.first().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    for (const QUrl &source : sources) {
        if (source.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) != from) {
            from = QUrl();
            break;
        }
    }
    const QString what = sources.count() == 1 ? sources.first().adjusted(QUrl::StripTrailingSlash).fileName()
                                              : i18np("1 item", "%1 items", sources.count());
    QUrl dest = job->destination().adjusted(QUrl::StripTrailingSlash);
    if (sources.count() == 1 && dest.fileName() == what)
        dest = dest.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    auto name = [](const QUrl &folder) {
        return folder.fileName().isEmpty() ? shownUrl(folder) : folder.fileName();
    };
    const QString source = from.isEmpty() ? QString() : name(from);
    const QString target = dest.isEmpty() ? QString() : name(dest);
    // the whole folders for the tooltip, as the progress window shows them
    QStringList lines;
    if (!from.isEmpty())
        lines << i18nc("activity tooltip: source folder", "From: %1", shownUrl(from));
    if (!dest.isEmpty() && job->type() != KrJob::Trash && job->type() != KrJob::Delete && job->type() != KrJob::Test)
        lines << i18nc("activity tooltip: destination folder", "To: %1", shownUrl(dest));
    *paths = lines.join(QLatin1Char('\n'));
    if (source.isEmpty())
        return summary(job);
    switch (job->type()) {
    case KrJob::Copy:
        return target.isEmpty() ? summary(job)
                                : i18nc("activity: copying <file(s)> from <folder> to <folder>", "Copying %1 from %2 to %3", what, source, target);
    case KrJob::Move:
        return target.isEmpty() ? summary(job)
                                : i18nc("activity: moving <file(s)> from <folder> to <folder>", "Moving %1 from %2 to %3", what, source, target);
    case KrJob::Trash:
        return PANERO_TEXT(i18nc("activity: moving <file(s)> from <folder> to the trash", "Moving %1 from %2 to the Trash", what, source),
                           i18nc("activity: moving <file(s)> from <folder> to the Windows Recycle Bin", "Moving %1 from %2 to the Recycle Bin", what, source));
    case KrJob::Delete:
        return i18nc("activity: deleting <file(s)> from <folder>", "Deleting %1 from %2", what, source);
    default:
        return summary(job);
    }
}

QString PaneroJobWindow::formatDuration(qint64 seconds)
{
    seconds = qMax<qint64>(0, seconds);
    const qint64 h = seconds / 3600, m = (seconds / 60) % 60, s = seconds % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

void PaneroJobWindow::attach(KJob *job)
{
    if (!job || m_kjob == job)
        return;
    m_kjob = job;
    m_clock.start();
    m_samples.clear();
    const bool packing = m_job && m_job->type() == KrJob::Pack;
    connect(job, &KJob::description, this,
            [this, packing](KJob *, const QString &, const QPair<QString, QString> &field1, const QPair<QString, QString> &field2) {
                if (packing)
                    return; // the packer's "Processed files: 3/5", not a file (the file comes below)
                m_field1 = field1;
                m_field2 = field2;
            });
    // packing names the file it packs now, relative to the packed folder (C3, D-060)
    if (packing) {
        connect(job, &KJob::infoMessage, this, [this](KJob *, const QString &text) {
            if (m_job && !m_job->sources().isEmpty() && !text.isEmpty())
                m_field1 = {QString(), m_job->sources().first().adjusted(QUrl::RemoveFilename).toString() + text};
        });
    }
    connect(job, &KJob::suspended, this, &PaneroJobWindow::tick);
    connect(job, &KJob::resumed, this, &PaneroJobWindow::tick);
    // archive jobs run an external packer: they cannot pause
    const bool archive = m_job && (m_job->type() == KrJob::Pack || m_job->type() == KrJob::Unpack || m_job->type() == KrJob::Test);
    m_pause->setEnabled((job->capabilities() & KJob::Suspendable) && !archive);
    m_timer->start();
    if (!m_background)
        m_showTimer->start();
    tick();
}

void PaneroJobWindow::tick()
{
    const bool paused = m_kjob && m_kjob->isSuspended();
    const int percent = m_kjob ? int(m_kjob->percent()) : 0;
    m_title->setText(m_summary);
    setWindowTitle(m_kjob ? i18nc("progress window title: percent, what", "%1 % - %2", percent, m_summary) : m_summary);

    // from / to: the file being worked on (KIO's description fields), else the job's folders
    // (KIO: field 1 is the source / the file being deleted, field 2 the destination)
    QString from = m_field1.second.isEmpty() ? QString() : shownField(m_field1.second);
    QString to = m_field2.second.isEmpty() ? QString() : shownField(m_field2.second);
    if (from.isEmpty() && m_job && !m_job->sources().isEmpty())
        from = m_job->sources().count() == 1 ? shownUrl(m_job->sources().first())
                                             : shownUrl(m_job->sources().first().adjusted(QUrl::RemoveFilename));
    if (to.isEmpty() && m_job)
        to = shownUrl(m_job->destination());
    static_cast<ElidedLabel *>(m_from)->setFullText(from);
    static_cast<ElidedLabel *>(m_to)->setFullText(to);
    m_to->setVisible(!to.isEmpty());
    m_toCaption->setVisible(!to.isEmpty());

    if (!m_kjob) {
        m_bar->setRange(0, 0);
        m_amount->setText(i18n("Waiting for other jobs to finish"));
        m_speed->clear();
        m_percent->clear();
        m_pause->setEnabled(false);
        return;
    }
    m_bar->setRange(0, 100);
    m_bar->setValue(percent);
    m_percent->setText(i18nc("progress window: percent done", "%1 %", percent));

    const qulonglong bytesTotal = m_kjob->totalAmount(KJob::Bytes);
    const qulonglong bytesDone = m_kjob->processedAmount(KJob::Bytes);
    const qulonglong filesTotal = m_kjob->totalAmount(KJob::Files);
    const qulonglong filesDone = m_kjob->processedAmount(KJob::Files);
    QStringList amount;
    if (bytesTotal > 0)
        amount << i18nc("progress: <size done> of <total size>", "%1 of %2", KIO::convertSize(bytesDone), KIO::convertSize(bytesTotal));
    if (filesTotal > 1)
        amount << i18ncp("progress: <files done> of <total files>", "%2 of 1 file", "%2 of %1 files", filesTotal, filesDone);
    m_amount->setText(amount.join(QStringLiteral("  ·  ")));

    // speed over the last few seconds
    const qint64 now = m_clock.elapsed();
    if (!paused)
        m_samples.append(qMakePair(now, bytesDone));
    while (m_samples.size() > 2 && now - m_samples.first().first > 5000)
        m_samples.removeFirst();
    QString speedText;
    if (paused) {
        speedText = i18nc("progress: job state", "Paused");
    } else if (m_samples.size() >= 2 && m_samples.last().first > m_samples.first().first && bytesTotal > 0) {
        const double seconds = (m_samples.last().first - m_samples.first().first) / 1000.0;
        const double speed = (m_samples.last().second - m_samples.first().second) / seconds;
        if (speed > 0) {
            speedText = i18nc("progress: transfer speed", "%1/s", KIO::convertSize(KIO::filesize_t(speed)));
            if (bytesTotal > bytesDone)
                speedText = i18nc("progress: <speed>, <time> left", "%1  ·  %2 left", speedText,
                                  formatDuration(qint64((bytesTotal - bytesDone) / speed)));
        }
    }
    m_speed->setText(speedText);
    m_pause->setText(paused ? i18n("&Resume") : i18n("&Pause"));
    m_pause->setIcon(Icon(paused ? QStringLiteral("media-playback-start") : QStringLiteral("media-playback-pause")));
}

void PaneroJobWindow::togglePause()
{
    if (!m_job || !m_kjob)
        return;
    if (m_kjob->isSuspended())
        m_job->start(); // resumes
    else
        m_job->pause();
    tick();
}

void PaneroJobWindow::keepInBackground()
{
    m_background = true;
    m_notifyInBackground = true;
    m_showTimer->stop();
    hide();
}

void PaneroJobWindow::reject()
{
    keepInBackground(); // Esc
}

void PaneroJobWindow::closeEvent(QCloseEvent *event)
{
    // the window's close button never cancels the job
    event->ignore();
    keepInBackground();
}

void PaneroJobWindow::showNow()
{
    m_background = false;
    setAttribute(Qt::WA_ShowWithoutActivating, false);
    show();
    raise();
    activateWindow();
}

void PaneroJobWindow::terminated()
{
    m_timer->stop();
    m_showTimer->stop();
    if (m_background && m_notifyInBackground && !m_cancelled) {
        const int error = m_kjob ? m_kjob->error() : 0;
        if (error != KJob::KilledJobError) {
            const bool failed = error != 0;
            const QString title = failed ? i18nc("notice title", "File operation failed")
                                         : i18nc("notice title", "File operation finished");
            QString text = m_summary;
            if (failed && m_kjob && !m_kjob->errorString().isEmpty())
                text += QLatin1Char('\n') + m_kjob->errorString();
            emit finishedInBackground(title, text, failed);
        }
    }
    hide();
    deleteLater();
}

void PaneroJobWindow::notify(const QString &title, const QString &text, bool failed)
{
    if (qEnvironmentVariableIsSet("PANERO_DEBUG_JOBS"))
        qInfo().noquote() << "Panero notice:" << title << "|" << text;
#ifdef Q_OS_WIN
    // a tray message (a Windows notification); the icon leaves again after it
    static QPointer<QSystemTrayIcon> tray;
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;
    if (!tray) {
        tray = new QSystemTrayIcon(QApplication::windowIcon(), qApp);
        tray->setToolTip(QStringLiteral("Panero"));
        QObject::connect(tray, &QSystemTrayIcon::messageClicked, qApp, []() {
            if (QWidget *w = krMainWindow) {
                if (w->isMinimized())
                    w->showNormal();
                w->raise();
                w->activateWindow();
            }
        });
    }
    tray->show();
    tray->showMessage(title, text, failed ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information, 8000);
    QTimer::singleShot(15000, tray, []() {
        if (tray)
            tray->hide();
    });
#else
    auto *notification = new KNotification(QStringLiteral("jobFinished"), KNotification::CloseOnTimeout);
    notification->setTitle(title);
    notification->setText(text.toHtmlEscaped());
    notification->setIconName(failed ? QStringLiteral("dialog-warning") : QStringLiteral("io.github.norbcraft.panero"));
    notification->sendEvent();
#endif
}

// ---------------------------------------------------------------------------

namespace
{
/// The Activity button's look, prototypes for the owner's dev.3 wish ("a bit bigger
/// status"; options with pictures on a page), chosen with PANERO_ACTIVITY_LOOK:
/// a (default): today's ring icon;
/// b: the ring as large as the button, the percentage inside while files are copied;
/// c: the button widens while files are copied: the ring, "42 %" and the time left;
/// d: the button widens to a small card: what runs, a slim bar, "42 % · 0:08".
char activityLook()
{
    static const char look = []() {
        const QByteArray value = qgetenv("PANERO_ACTIVITY_LOOK").trimmed().toLower();
        return (value == "b" || value == "c" || value == "d") ? value.at(0) : 'a';
    }();
    return look;
}

QColor faded(QColor color, qreal alpha)
{
    color.setAlphaF(alpha);
    return color;
}
} // namespace

/// The Activity button on the toolbar; looks b–d draw themselves (activityLook()).
class PaneroJobsButton : public QToolButton
{
public:
    explicit PaneroJobsButton(QWidget *parent)
        : QToolButton(parent)
    {
    }

    void setState(int percent, int jobs, int cloud, bool attention, const QString &what, qint64 secondsLeft)
    {
        const bool wasWide = wide();
        m_percent = qBound(0, percent, 100);
        m_jobs = jobs;
        m_cloud = cloud;
        m_attention = attention;
        m_what = what;
        m_left = secondsLeft;
        if (wide() != wasWide)
            updateGeometry();
        update();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE") && (wide() != wasWide || jobs != m_tracedJobs)) {
            m_tracedJobs = jobs;
            fprintf(stderr, "ui: activity button look=%c jobs=%d wide=%d\n", activityLook(), jobs, wide() ? 1 : 0);
        }
    }

    QSize sizeHint() const override
    {
        const QSize square = QToolButton::sizeHint();
        if (!wide())
            return square;
        const QFontMetrics fm(font());
        if (activityLook() == 'c')
            return QSize(square.height() + fm.horizontalAdvance(QStringLiteral("100 %  ·  00:00 left")) + 10, square.height());
        return QSize(qMax(220, fm.averageCharWidth() * 30), square.height());
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (activityLook() == 'a') {
            QToolButton::paintEvent(event);
            return;
        }
        QStylePainter painter(this);
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.icon = QIcon();
        option.text.clear();
        option.toolButtonStyle = Qt::ToolButtonIconOnly;
        painter.drawComplexControl(QStyle::CC_ToolButton, option); // the hover and pressed look
        QPainter &p = painter;
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette pal = palette();
        const QColor accent = pal.color(QPalette::Highlight);
        const QColor ink = pal.color(QPalette::ButtonText);
        const int side = height();

        if (activityLook() == 'd' && wide()) {
            // a small card: what runs on top, a slim bar and the numbers below
            const QRectF card = QRectF(rect()).adjusted(2.5, 2.5, -2.5, -2.5);
            p.setPen(QPen(faded(ink, 0.16), 1));
            p.setBrush(faded(pal.color(QPalette::Base), 0.9));
            p.drawRoundedRect(card, 7, 7);
            QFont small = font();
            small.setPointSizeF(small.pointSizeF() * 0.86);
            const QFontMetrics fm(small);
            p.setFont(small);
            const int left = int(card.left()) + 9, right = int(card.right()) - 9;
            // the two lines centred in the card
            const int top = int(card.center().y() - (2 * fm.height() + 1) / 2.0);
            QFont bold = small;
            bold.setBold(true);
            p.setFont(bold);
            p.setPen(ink);
            p.drawText(QRect(left, top, right - left, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(bold).elidedText(m_what, Qt::ElideMiddle, right - left));
            QString numbers = i18nc("activity button: percent done", "%1 %", m_percent);
            if (m_left >= 0)
                numbers = i18nc("activity button: percent, time left", "%1  ·  %2", numbers, PaneroJobWindow::formatDuration(m_left));
            p.setFont(small);
            const int numbersWidth = fm.horizontalAdvance(numbers);
            const int lineY = top + fm.height() + 1;
            p.setPen(faded(ink, 0.7));
            p.drawText(QRect(right - numbersWidth, lineY, numbersWidth, fm.height()), Qt::AlignRight | Qt::AlignVCenter, numbers);
            const QRectF bar(left, lineY + fm.height() / 2.0 - 2.5, right - left - numbersWidth - 10, 5);
            p.setPen(Qt::NoPen);
            p.setBrush(faded(ink, 0.14));
            p.drawRoundedRect(bar, 2.5, 2.5);
            p.setBrush(accent);
            p.drawRoundedRect(QRectF(bar.left(), bar.top(), qMax(5.0, bar.width() * m_percent / 100.0), bar.height()), 2.5, 2.5);
            drawAttention(p, QRectF(card.right() - 10, card.top() - 1, 10, 10));
            return;
        }

        // the ring: as large as the button (b, c)
        const qreal pen = qMax<qreal>(3.0, side / 11.0);
        const QRectF square(2, 2, side - 4, side - 4);
        const QRectF ring = square.adjusted(pen / 2 + 1, pen / 2 + 1, -pen / 2 - 1, -pen / 2 - 1);
        p.setPen(QPen(faded(ink, 0.2), pen));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(ring);
        if (m_jobs > 0 || m_cloud > 0) {
            QPen arc(accent, pen);
            arc.setCapStyle(Qt::RoundCap);
            p.setPen(arc);
            const int span = m_jobs > 0 ? -qMax(8, m_percent * 360 / 100) * 16 : -90 * 16;
            p.drawArc(ring, 90 * 16, span);
        }
        if (activityLook() == 'b' && m_jobs > 0) {
            QFont number = font();
            number.setBold(true);
            number.setPixelSize(qMax(8, int(ring.height() * (m_percent >= 100 ? 0.32 : 0.40))));
            p.setFont(number);
            p.setPen(ink);
            p.drawText(ring, Qt::AlignCenter, QString::number(qMin(m_percent, 99)));
        } else {
            const int inner = int(ring.width() - 2 * pen - 2);
            const QRect iconRect(int(ring.center().x() - inner / 2.0), int(ring.center().y() - inner / 2.0), inner, inner);
            Icon(QStringLiteral("edit-copy")).paint(&p, iconRect);
        }
        drawAttention(p, QRectF(square.right() - side * 0.3, square.top(), side * 0.3, side * 0.3));
        if (activityLook() == 'c' && wide()) {
            QFont bold = font();
            bold.setBold(true);
            const QString percent = i18nc("activity button: percent done", "%1 %", m_percent);
            const QString left = m_left >= 0 ? i18nc("activity button: time left", "%1 left", PaneroJobWindow::formatDuration(m_left)) : QString();
            int x = side + 2;
            p.setFont(bold);
            p.setPen(ink);
            p.drawText(QRect(x, 0, width() - x, height()), Qt::AlignLeft | Qt::AlignVCenter, percent);
            x += QFontMetrics(bold).horizontalAdvance(percent);
            if (!left.isEmpty()) {
                p.setFont(font());
                p.setPen(faded(ink, 0.65));
                p.drawText(QRect(x, 0, width() - x, height()), Qt::AlignLeft | Qt::AlignVCenter,
                           QStringLiteral("  ·  ") + left);
            }
        }
    }

private:
    bool wide() const { return (activityLook() == 'c' || activityLook() == 'd') && m_jobs > 0; }
    void drawAttention(QPainter &p, const QRectF &dot) const
    {
        if (!m_attention)
            return;
        p.setPen(QPen(palette().color(QPalette::Window), 1.5));
        p.setBrush(QColor(0xc4, 0x2b, 0x1c));
        p.drawEllipse(dot.adjusted(0.5, 0.5, -0.5, -0.5));
    }

    int m_percent = 0;
    int m_jobs = 0;
    int m_cloud = 0;
    int m_tracedJobs = -1;
    bool m_attention = false;
    QString m_what;
    qint64 m_left = -1;
};

PaneroJobsAction::PaneroJobsAction(QObject *parent)
    : QWidgetAction(parent)
{
    setText(i18n("Activity"));
    setToolTip(i18n("Activity"));
    setProgress(0, 0);
    // cloud transfers and problems show on the button too (D-048 A1)
    connect(PaneroActivity::self(), &PaneroActivity::changed, this, [this]() {
        int cloud = 0;
        for (const PaneroActivityTransfer &t : PaneroActivity::self()->transfers()) {
            if (t.source != QLatin1String("files"))
                ++cloud;
        }
        const PaneroActivitySource all = PaneroActivity::self()->overall();
        const bool attention = all.state == PaneroActivitySource::Error;
        const QString text = attention ? all.detail : QString();
        if (cloud == m_cloud && attention == m_attention && text == m_attentionText && activityLook() == 'a')
            return;
        m_cloud = cloud;
        m_attention = attention;
        m_attentionText = text;
        updateLook();
    });
    // from a menu or a shortcut: the flyout under the toolbar button
    connect(this, &QAction::triggered, this, [this]() {
        if (!PaneroActivityView::isFlyoutVisible())
            popup();
    });
}

void PaneroJobsAction::popup()
{
    showFlyout(false);
}

void PaneroJobsAction::popupForNewJob()
{
    showFlyout(true);
}

void PaneroJobsAction::showFlyout(bool forNewJob)
{
    for (QWidget *widget : createdWidgets()) {
        auto *button = qobject_cast<QToolButton *>(widget);
        if (button && button->isVisible()) {
            PaneroActivityView::showFlyout(button, forNewJob);
            return;
        }
    }
    PaneroActivityView::showFlyout(nullptr, forNewJob);
}

QIcon PaneroJobsAction::ringIcon(int percent, int jobs, int cloud, bool attention)
{
    const QIcon base = Icon(QStringLiteral("edit-copy"));
    const QPalette palette = QApplication::palette();
    QIcon icon;
    for (const int size : {16, 22, 24, 32, 48}) {
        for (const qreal dpr : {1.0, 2.0}) {
            QPixmap pixmap(QSize(size, size) * dpr);
            pixmap.setDevicePixelRatio(dpr);
            pixmap.fill(Qt::transparent);
            QPainter p(&pixmap);
            p.setRenderHint(QPainter::Antialiasing);
            const qreal pen = qMax<qreal>(2.0, size / 9.0);
            const QRectF ring = QRectF(0, 0, size, size).adjusted(pen / 2, pen / 2, -pen / 2, -pen / 2);
            QColor track = palette.color(QPalette::WindowText);
            track.setAlphaF(0.22);
            p.setPen(QPen(track, pen));
            p.drawEllipse(ring);
            if (jobs > 0) {
                QPen arc(palette.color(QPalette::Highlight), pen);
                arc.setCapStyle(Qt::FlatCap);
                p.setPen(arc);
                // at least a sliver, so a starting job is visible
                const int span = -qMax(8, qBound(0, percent, 100) * 360 / 100) * 16;
                p.drawArc(ring, 90 * 16, span);
            } else if (cloud > 0) {
                // cloud transfers only: a quarter in the accent colour (no overall percentage)
                QPen arc(palette.color(QPalette::Highlight), pen);
                arc.setCapStyle(Qt::RoundCap);
                p.setPen(arc);
                p.drawArc(ring, 90 * 16, -90 * 16);
            }
            const int inner = int(size - 4 * pen);
            if (inner >= 8) {
                const QRect r((size - inner) / 2, (size - inner) / 2, inner, inner);
                base.paint(&p, r);
            }
            if (attention) {
                const qreal dot = qMax<qreal>(5.0, size * 0.34);
                p.setPen(QPen(palette.color(QPalette::Window), qMax<qreal>(1.0, size / 16.0)));
                p.setBrush(QColor(0xc4, 0x2b, 0x1c));
                p.drawEllipse(QRectF(size - dot, 0, dot, dot).adjusted(0.5, 0.5, -0.5, -0.5));
            }
            p.end();
            icon.addPixmap(pixmap);
        }
    }
    return icon;
}

void PaneroJobsAction::setProgress(int percent, int jobs)
{
    if (percent == m_percent && jobs == m_jobs)
        return;
    m_percent = percent;
    m_jobs = jobs;
    updateLook();
}

void PaneroJobsAction::updateLook()
{
    const int percent = m_percent, jobs = m_jobs;
    const QIcon icon = ringIcon(percent, jobs, m_cloud, m_attention);
    setIcon(icon);
    QStringList lines;
    if (jobs > 0)
        lines << i18np("1 file operation running - %2 %", "%1 file operations running - %2 %", jobs, percent);
    if (m_cloud > 0)
        lines << i18np("1 cloud transfer running", "%1 cloud transfers running", m_cloud);
    if (m_attention)
        lines << i18nc("cloud drives that report a problem", "Needs attention: %1", m_attentionText);
    const QString tip = lines.isEmpty() ? i18n("Activity: file operations and cloud transfers") : lines.join(QLatin1Char('\n'));
    setToolTip(tip);
    // the wider looks name what runs and the time left (PANERO_ACTIVITY_LOOK c, d)
    QString what;
    qint64 left = -1;
    if (activityLook() != 'a' && jobs > 0) {
        int running = 0;
        qint64 done = 0, total = 0;
        bool paused = false;
        for (const PaneroActivityTransfer &t : PaneroActivity::self()->transfers()) {
            if (t.source != QLatin1String("files") || t.queued)
                continue;
            if (++running == 1)
                what = t.name;
            paused = paused || t.paused;
            if (t.total > 0 && t.done >= 0) {
                done += t.done;
                total += t.total;
            }
        }
        if (running > 1)
            what = i18np("1 file operation", "%1 file operations", running);
        // the speed over the last few seconds (KIO reports none for many small files)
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
                left = qint64(double(total - done) / speed);
        }
    } else {
        m_samples.clear();
    }
    for (QWidget *w : createdWidgets()) {
        if (auto *button = qobject_cast<QToolButton *>(w)) {
            button->setIcon(icon);
            button->setToolTip(tip);
            if (activityLook() != 'a')
                static_cast<PaneroJobsButton *>(button)->setState(percent, jobs, m_cloud, m_attention, what, left);
        }
    }
}

QWidget *PaneroJobsAction::createWidget(QWidget *parent)
{
    auto *bar = qobject_cast<QToolBar *>(parent);
    if (!bar)
        return nullptr; // menus: a normal entry
    auto *button = new PaneroJobsButton(parent);
    button->setObjectName(QStringLiteral("panero_jobs_button"));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QToolButton::clicked, button, [button]() { PaneroActivityView::toggleFlyout(button); });
    button->setIcon(icon());
    button->setToolTip(toolTip());
    button->setText(text());
    button->setIconSize(bar->iconSize());
    button->setToolButtonStyle(bar->toolButtonStyle());
    connect(bar, &QToolBar::iconSizeChanged, button, &QToolButton::setIconSize);
    connect(bar, &QToolBar::toolButtonStyleChanged, button, &QToolButton::setToolButtonStyle);
    return button;
}
