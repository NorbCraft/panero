/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimportpanel.h"
#include "paneroimportscan.h"
#include "paneroimportview.h"

#include "../ToolKit/panerotoolchrome.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QDir>
#include <QPushButton>
#include <QSet>
#include <QStorageInfo>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// Devices whose notice was answered with "Not Now", for this session.
QSet<QString> &dismissed()
{
    static QSet<QString> devices;
    return devices;
}

QString destination()
{
    const QString chosen = KConfigGroup(KSharedConfig::openConfig(), "Photo Import").readEntry("Destination", QString());
    return chosen.isEmpty() ? PaneroImportScan::defaultDestination() : chosen;
}
}

PaneroImportPanel::PaneroImportPanel(QWidget *area, QVBoxLayout *layout, QWidget *content)
    : QObject(area)
    , m_area(area)
    , m_layout(layout)
    , m_content(content)
{
    m_noticeBox = new QWidget(area);
    auto *box = new QVBoxLayout(m_noticeBox);
    box->setContentsMargins(6, 6, 6, 4);
    m_notice = new PaneroPanelNotice(m_noticeBox);
    m_notice->setObjectName(QStringLiteral("importDeviceNotice"));
    box->addWidget(m_notice);
    m_notice->show();
    m_noticeBox->hide();
    layout->insertWidget(0, m_noticeBox);
}

QStringList PaneroImportPanel::mounts(const QUrl &url) const
{
    QStringList result;
    if (!url.isLocalFile())
        return result;
    // a test names folders that stand for cards
    const QString test = qEnvironmentVariable("PANERO_IMPORT_TEST_DEVICES");
    if (!test.isEmpty())
        result = test.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    const QString path = url.toLocalFile();
    if (!path.startsWith(QLatin1String("/media/")) && !path.startsWith(QLatin1String("/run/media/")) && !path.startsWith(QLatin1String("/mnt/")))
        return result;
    QStringList points;
    const auto volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo &volume : volumes)
        points.append(volume.rootPath());
    return result + PaneroImportRules::removableMounts(points);
}

void PaneroImportPanel::setUrl(const QUrl &url)
{
    const QUrl root = PaneroImportRules::deviceRoot(url, mounts(url));
    if (root == m_device)
        return;
    m_device = root;
    m_noticeBox->hide();
    delete m_scan;
    // the Import view belongs to its device
    if (m_view && m_view->device() != root)
        close();
    if (root.isEmpty() || dismissed().contains(root.toString()))
        return;
    auto *scan = new PaneroImportScan(root, destination(), this);
    m_scan = scan;
    connect(scan, &PaneroImportScan::finished, this, &PaneroImportPanel::scanned);
    scan->start();
}

void PaneroImportPanel::scanned()
{
    if (!m_scan || m_view)
        return;
    int photos = 0;
    int videos = 0;
    for (const PaneroImportItem &item : m_scan->items()) {
        if (item.imported)
            continue;
        (item.kind == PaneroImportRules::Kind::Video ? videos : photos) += 1;
    }
    const QString name = PaneroImportRules::deviceName(m_device);
    if (tracing())
        qInfo("ui: import notice %s photos=%d videos=%d", qPrintable(name), photos, videos);
    if (photos + videos == 0)
        return;
    QString what;
    if (videos == 0)
        what = i18np("1 new photo", "%1 new photos", photos);
    else if (photos == 0)
        what = i18np("1 new video", "%1 new videos", videos);
    else
        what = i18nc("@info 12 new photos and 3 videos", "%1 and %2", i18np("1 new photo", "%1 new photos", photos), i18np("1 video", "%1 videos", videos));
    m_notice->setType(PaneroPanelNotice::Information);
    m_notice->setText(i18nc("@info 12 new photos on Pixel 7", "<b>%1</b> on %2", what, name.toHtmlEscaped()));
    m_notice->clearActions();
    const QString device = m_device.toString();
    m_notice->addButton(i18nc("@action:button", "Not Now"), [this, device]() {
        dismissed().insert(device);
        m_noticeBox->hide();
        if (tracing())
            qInfo("ui: import notice dismissed");
    });
    QPushButton *import = m_notice->addButton(i18nc("@action:button", "Import…"), [this]() {
        open();
    });
    import->setObjectName(QStringLiteral("importOpen"));
    import->setDefault(true);
    m_noticeBox->show();
    if (tracing()) {
        QTimer::singleShot(300, import, [import]() {
            const QPoint at = import->mapToGlobal(import->rect().center());
            qInfo("ui: import notice button=%d,%d", at.x(), at.y());
        });
    }
}

bool PaneroImportPanel::open()
{
    if (m_device.isEmpty())
        return false;
    if (m_view)
        return true;
    m_noticeBox->hide();
    m_view = new PaneroImportView(m_device, m_area);
    connect(m_view, &PaneroImportView::closeRequested, this, &PaneroImportPanel::close);
    connect(m_view, &PaneroImportView::showFolder, this, [this](const QUrl &url) {
        close();
        Q_EMIT showFolder(url);
    });
    if (m_content)
        m_content->hide();
    m_layout->addWidget(m_view, 1);
    m_view->show();
    m_view->useScan(m_scan);
    m_view->setFocus();
    // the panel underneath is hidden, but a refresh gives its view the focus: keep the keys here
    m_focusGuard = connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (m_view && m_content && now && m_content->isAncestorOf(now))
            m_view->setFocus();
    });
    if (tracing())
        qInfo("ui: import view on %s", qPrintable(PaneroImportRules::deviceName(m_device)));
    return true;
}

bool PaneroImportPanel::isOpen() const
{
    return m_view;
}

void PaneroImportPanel::close()
{
    if (!m_view)
        return;
    disconnect(m_focusGuard);
    m_view->hide();
    m_view->deleteLater();
    m_view = nullptr;
    if (m_content)
        m_content->show();
    if (tracing())
        qInfo("ui: import view off");
    Q_EMIT closed();
}
