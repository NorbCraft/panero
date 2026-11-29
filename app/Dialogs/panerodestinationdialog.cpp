/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodestinationdialog.h"

#include "../icon.h"
#include "../krglobal.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>
#include <KCompletion/KLineEdit>
#include <KIOWidgets/KUrlRequester>

namespace
{
constexpr int UrlRole = Qt::UserRole + 1;
constexpr int MaxRecent = 8;
const char *PinGroup = "Panero Pins"; // PaneroNavigationDock's pinned folders

void trace(const QString &line)
{
    static const bool enabled = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    if (enabled) {
        fprintf(stderr, "ui: %s\n", line.toLocal8Bit().constData());
        fflush(stderr);
    }
}

QString displayPath(const QUrl &url)
{
#ifdef Q_OS_WIN
    if (url.isLocalFile())
        return QDir::toNativeSeparators(url.toLocalFile());
#endif
    return url.toDisplayString(QUrl::PreferLocalFile | QUrl::StripTrailingSlash);
}

bool sameFolder(const QUrl &a, const QUrl &b)
{
    return a.matches(b, QUrl::StripTrailingSlash | QUrl::NormalizePathSegments);
}
} // namespace

QUrl PaneroDestinationDialog::getDestination(const QString &text, bool move, const QUrl &current,
                                            const QList<QUrl> &recent, QWidget *parent)
{
    PaneroDestinationDialog dialog(text, move, current, recent, parent);
    trace(QStringLiteral("destination dialog: %1").arg(text));
    if (dialog.exec() != QDialog::Accepted)
        return QUrl();
    const QUrl url = dialog.selectedUrl();
    if (url.isValid())
        rememberDestination(url);
    trace(QStringLiteral("destination=%1").arg(displayPath(url)));
    return url;
}

PaneroDestinationDialog::PaneroDestinationDialog(const QString &text, bool move, const QUrl &current,
                                                 const QList<QUrl> &recent, QWidget *parent)
    : QDialog(parent), m_current(current)
{
    setObjectName(QStringLiteral("PaneroDestinationDialog"));
    setWindowTitle(move ? i18n("Move to Folder") : i18n("Copy to Folder"));
    setWindowModality(Qt::WindowModal);
    auto *layout = new QVBoxLayout(this);

    auto *label = new QLabel(text, this);
    label->setWordWrap(true);
    layout->addWidget(label);

    m_url = new KUrlRequester(this);
    m_url->setMode(KFile::Directory);
    m_url->setStartDir(current);
    m_url->setPlaceholderText(i18n("Folder, e.g. ~/Documents"));
    layout->addWidget(m_url);

    auto *listLabel = new QLabel(i18n("Pinned and recent folders:"), this);
    layout->addSpacing(6);
    layout->addWidget(listLabel);
    m_list = new QListWidget(this);
    m_list->setUniformItemSizes(true);
    m_list->setIconSize(QSize(16, 16));
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setTextElideMode(Qt::ElideMiddle); // long paths: the name stays readable
    listLabel->setBuddy(m_list);
    layout->addWidget(m_list, 1);

    // pinned folders (the sidebar's list; Home until the user changes it)
    const KConfigGroup pins(krConfig, PinGroup);
    QStringList pinUrls = pins.readEntry("Urls", QStringList());
    QStringList pinLabels = pins.readEntry("Labels", QStringList());
    if (!pins.hasKey("Urls")) {
        pinUrls << QUrl::fromLocalFile(QDir::homePath()).toString();
        pinLabels << i18n("Home");
    }
    bool section = false;
    for (int i = 0; i < pinUrls.size(); ++i) {
        const QUrl url(pinUrls.at(i));
        if (!url.isValid() || sameFolder(url, current))
            continue;
        if (!section) {
            addSection(i18n("Pinned"));
            section = true;
        }
        addFolder(url, i < pinLabels.size() && !pinLabels.at(i).isEmpty() ? pinLabels.at(i) : url.fileName());
    }
    // recent: the folders chosen here before, then the given ones (the panel's history)
    QList<QUrl> recentUrls = recentDestinations();
    recentUrls << recent;
    section = false;
    int added = 0;
    for (const QUrl &url : qAsConst(recentUrls)) {
        if (added >= MaxRecent)
            break;
        if (!url.isValid() || sameFolder(url, current))
            continue;
        bool listed = false;
        for (const QUrl &u : qAsConst(m_listed))
            listed = listed || sameFolder(u, url);
        if (listed)
            continue;
        // gone? (local folders only: never wait for a cloud or network drive, D-018)
        if (url.isLocalFile() && !PaneroSlowPaths::isSlowPath(url.toLocalFile()) && !QFileInfo(url.toLocalFile()).isDir())
            continue;
        if (!section) {
            addSection(i18n("Recent"));
            section = true;
        }
        QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
        if (name.isEmpty())
            name = displayPath(url);
        addFolder(url, name);
        ++added;
    }
    // the usual folders of the home folder that are not listed yet
    section = false;
    const QStandardPaths::StandardLocation places[] = {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
                                                       QStandardPaths::DownloadLocation, QStandardPaths::PicturesLocation,
                                                       QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation};
    for (QStandardPaths::StandardLocation place : places) {
        const QString path = QStandardPaths::writableLocation(place);
        if (path.isEmpty() || QDir(path) == QDir::home() || !QFileInfo(path).isDir())
            continue;
        const QUrl url = QUrl::fromLocalFile(path);
        bool listed = sameFolder(url, current);
        for (const QUrl &u : qAsConst(m_listed))
            listed = listed || sameFolder(u, url);
        if (listed)
            continue;
        if (!section) {
            addSection(i18n("Folders"));
            section = true;
        }
        addFolder(url, QStandardPaths::displayName(place));
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(move ? i18n("&Move") : i18n("&Copy"));
    m_ok->setIcon(Icon(move ? QStringLiteral("edit-move") : QStringLiteral("edit-copy")));
    m_ok->setDefault(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_url, &KUrlRequester::textChanged, this, &PaneroDestinationDialog::updateOk);
    connect(m_list, &QListWidget::itemClicked, this, &PaneroDestinationDialog::itemChosen);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) { itemChosen(item); });
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        itemChosen(item);
        if (m_ok->isEnabled())
            accept();
    });

    // the last folder used is the suggestion; the path field has the keyboard
    const QList<QUrl> last = recentDestinations();
    for (const QUrl &url : last) {
        if (!sameFolder(url, current)) {
            m_url->setUrl(url);
            break;
        }
    }
    updateOk();
    m_url->setFocus();
    m_url->lineEdit()->selectAll();
    resize(qMax(520, sizeHint().width()), 420);
}

void PaneroDestinationDialog::addSection(const QString &title)
{
    auto *item = new QListWidgetItem(title, m_list);
    QFont f = item->font();
    f.setBold(true);
    item->setFont(f);
    item->setFlags(Qt::NoItemFlags);
}

void PaneroDestinationDialog::addFolder(const QUrl &url, const QString &label)
{
    auto *item = new QListWidgetItem(Icon(QStringLiteral("folder")), label, m_list);
    item->setData(UrlRole, url);
    item->setToolTip(displayPath(url));
    // the full path after the name, in the secondary colour would need a delegate; the
    // tooltip and the path field show it
    if (label != displayPath(url))
        item->setText(QStringLiteral("%1   —   %2").arg(label, displayPath(url)));
    m_listed << url;
}

void PaneroDestinationDialog::itemChosen(QListWidgetItem *item)
{
    if (!item || !(item->flags() & Qt::ItemIsEnabled))
        return;
    const QUrl url = item->data(UrlRole).toUrl();
    if (url.isValid())
        m_url->setText(displayPath(url));
}

void PaneroDestinationDialog::updateOk()
{
    m_ok->setEnabled(!m_url->text().trimmed().isEmpty());
}

QUrl PaneroDestinationDialog::selectedUrl() const
{
    QString text = m_url->text().trimmed();
    if (text.isEmpty())
        return QUrl();
    if (text == QLatin1String("~") || text.startsWith(QLatin1String("~/")))
        text = QDir::homePath() + text.mid(1);
    const QString workingDir = m_current.isLocalFile() ? m_current.toLocalFile() : QString();
    return QUrl::fromUserInput(text, workingDir, QUrl::AssumeLocalFile);
}

QList<QUrl> PaneroDestinationDialog::recentDestinations()
{
    QList<QUrl> urls;
    for (const QString &s : KConfigGroup(krConfig, "Panero").readEntry("Recent Destinations", QStringList())) {
        const QUrl url(s);
        if (url.isValid())
            urls << url;
    }
    return urls;
}

void PaneroDestinationDialog::rememberDestination(const QUrl &url)
{
    QStringList list;
    list << url.adjusted(QUrl::StripTrailingSlash).toString();
    for (const QUrl &u : recentDestinations()) {
        if (!sameFolder(u, url) && list.size() < MaxRecent)
            list << u.toString();
    }
    KConfigGroup group(krConfig, "Panero");
    group.writeEntry("Recent Destinations", list);
}
