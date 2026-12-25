/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroconnectpopup.h"

#include "paneromessage.h"
#include "paneropopup.h"
#include "paneropopupparts.h"

#include "../FileSystem/paneropaths.h"
#include "../krglobal.h"

#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KCoreAddons/KUser>
#include <KI18n/KLocalizedString>
#include <KIOCore/KProtocolInfo>

#include <cstdio>

#ifdef Q_OS_WIN
#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <system_error>
#include <windows.h>
#include <winnetwk.h>
#endif

namespace
{
constexpr int MaxRecent = 8;
const char *Group = "Panero Popups";

struct Kind {
    QString scheme;
    QString label;
};

QList<Kind> kinds()
{
    const QList<Kind> all{{QStringLiteral("sftp"), QStringLiteral("SFTP")},
                          {QStringLiteral("ftp"), QStringLiteral("FTP")},
                          {QStringLiteral("smb"), QStringLiteral("SMB")},
                          {QStringLiteral("webdav"), QStringLiteral("WebDAV")}};
    const QStringList available = KProtocolInfo::protocols();
    QList<Kind> list;
    for (const Kind &kind : all) {
        if (available.contains(kind.scheme))
            list << kind;
    }
    return list;
}
} // namespace

QUrl PaneroConnectPopup::urlFor(const QString &address, const QString &scheme, const QString &user, int port)
{
    QString text = address.trimmed();
    if (text.isEmpty())
        return QUrl();
    // a full URL keeps its own kind; otherwise the chosen one
    QUrl url = text.contains(QLatin1String("://")) ? QUrl(text) : QUrl(scheme + QStringLiteral("://") + text);
    if (!url.isValid() || url.host().isEmpty())
        return QUrl();
    if (!user.trimmed().isEmpty() && url.userName().isEmpty())
        url.setUserName(user.trimmed());
    if (port > 0 && url.port() < 0)
        url.setPort(port);
    url.setPassword(QString()); // never kept: the sign-in asks
    if (url.path().isEmpty())
        url.setPath(QStringLiteral("/"));
    return url;
}

#ifdef Q_OS_WIN
namespace
{
/// Signs in to the share of @p folder where that is needed; what Windows says when it cannot.
QString connectShare(QWidget *window, const QUrl &folder, bool *cancelled)
{
    // the connection is to "\\\\server\\share", not to a folder in it
    const std::wstring share = QDir::toNativeSeparators(folder.toLocalFile().section(QLatin1Char('/'), 0, 3)).toStdWString();
    const HWND owner = reinterpret_cast<HWND>(window->window()->winId());
    // (a server that is not there is waited for: not in the GUI thread)
    QFutureWatcher<DWORD> watcher;
    QEventLoop loop;
    QObject::connect(&watcher, &QFutureWatcher<DWORD>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([share, owner]() {
        NETRESOURCEW resource = {};
        resource.dwType = RESOURCETYPE_DISK;
        resource.lpRemoteName = const_cast<wchar_t *>(share.c_str());
        return WNetAddConnection3W(owner, &resource, nullptr, nullptr, CONNECT_INTERACTIVE);
    }));
    QApplication::setOverrideCursor(Qt::BusyCursor);
    if (!watcher.isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    QApplication::restoreOverrideCursor();
    const DWORD result = watcher.result();
    *cancelled = result == ERROR_CANCELLED;
    // (signed in already, perhaps with another name: Windows uses that one)
    if (result == NO_ERROR || result == ERROR_SESSION_CREDENTIAL_CONFLICT || result == ERROR_ALREADY_ASSIGNED)
        return QString();
    return QString::fromStdString(std::system_category().message(int(result)));
}
}
#endif

QUrl PaneroConnectPopup::askShare(QWidget *parent)
{
    KConfigGroup config(krConfig, Group);
    QStringList recent = config.readEntry("Recent Shares", QStringList());
    QString text;
    for (;;) {
        PaneroPopup popup(parent, PaneroPopup::Question, i18n("Open a shared folder"),
                          i18n("The computer and the folder it shares, as in Explorer."));
        popup.setObjectName(QStringLiteral("paneroShare"));
        popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("network-connect"), QIcon::fromTheme(QStringLiteral("network-server"))));
        auto *address = new QLineEdit(text, &popup);
        address->setObjectName(QStringLiteral("paneroShareAddress"));
        address->setPlaceholderText(QStringLiteral("\\\\server\\folder"));
        PaneroPopupParts::styleField(address);
        popup.addContent(PaneroPopupParts::form(&popup, {{i18n("Folder"), address}}));
        if (!recent.isEmpty()) {
            QList<QPair<QString, QString>> chips;
            for (const QString &place : qAsConst(recent))
                chips << qMakePair(QString(place).remove(0, 2), place);
            auto *row = new PaneroChips(&popup);
            row->setChips(chips, QIcon::fromTheme(QStringLiteral("folder-network")));
            QObject::connect(row, &PaneroChips::chosen, address, [address](const QString &value) {
                address->setText(value);
                address->setFocus();
            });
            popup.addContent(PaneroPopupParts::note(i18n("Recent"), &popup));
            popup.addContent(row);
        }
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        QPushButton *go = popup.addButton(i18n("Open"), QIcon(), 1, PaneroPopup::Primary);
        const auto update = [address, go]() { go->setEnabled(!PaneroPaths::share(address->text()).isEmpty()); };
        QObject::connect(address, &QLineEdit::textChanged, &popup, update);
        popup.setInitialFocus(address);
        update();
        const int answer = popup.run();
        text = address->text();
        const QUrl url = answer == 1 ? PaneroPaths::share(text) : QUrl();
        if (url.isEmpty())
            return QUrl();
#ifdef Q_OS_WIN
        bool cancelled = false;
        const QString problem = connectShare(parent, url, &cancelled);
        if (cancelled)
            continue;
        if (!problem.isEmpty()) {
            PaneroMessage::error(parent, i18n("Panero cannot open “%1”.", QDir::toNativeSeparators(url.toLocalFile())) + QStringLiteral("\n\n") + problem.trimmed());
            continue;
        }
#endif
        const QString place = QString(url.toLocalFile()).replace(QLatin1Char('/'), QLatin1Char('\\'));
        recent.removeAll(place);
        recent.prepend(place);
        config.writeEntry("Recent Shares", recent.mid(0, MaxRecent));
        return url;
    }
}

QUrl PaneroConnectPopup::ask(QWidget *parent)
{
    const QList<Kind> list = kinds();
    KConfigGroup config(krConfig, Group);
    const QString lastScheme = config.readEntry("Server Kind", QStringLiteral("sftp"));
    QStringList recent = config.readEntry("Recent Servers", QStringList());

    PaneroPopup popup(parent, PaneroPopup::Question, i18n("Connect to a server"),
                      i18n("Its address, or a whole URL."));
    popup.setObjectName(QStringLiteral("paneroConnect"));
    popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("network-connect"), QIcon::fromTheme(QStringLiteral("network-server"))));

    QStringList labels;
    int current = 0;
    for (int i = 0; i < list.size(); ++i) {
        labels << list[i].label;
        if (list[i].scheme == lastScheme)
            current = i;
    }
    auto *kind = new PaneroSegments(labels, current, &popup);
    auto *address = new QLineEdit(&popup);
    address->setObjectName(QStringLiteral("paneroConnectAddress"));
    address->setPlaceholderText(i18n("server.example.com/folder or ftps://…"));
    address->setClearButtonEnabled(true);
    PaneroPopupParts::styleField(address);
    popup.addContent(PaneroPopupParts::form(&popup, {{i18n("Kind"), kind}, {i18n("Address"), address}}));
    QLabel *hint = PaneroPopupParts::note(QString(), &popup);
    hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    popup.addContent(hint);

    if (!recent.isEmpty()) {
        QList<QPair<QString, QString>> chips;
        for (const QString &s : qAsConst(recent)) {
            const QUrl url(s);
            QString label = url.host();
            if (url.path().size() > 1)
                label += url.path();
            chips << qMakePair(label, s);
        }
        auto *row = new PaneroChips(&popup);
        row->setObjectName(QStringLiteral("paneroConnectChips"));
        row->setChips(chips, QIcon::fromTheme(QStringLiteral("folder-network")));
        QObject::connect(row, &PaneroChips::chosen, address, [address](const QString &value) {
            address->setText(value);
            address->setFocus();
        });
        popup.addContent(PaneroPopupParts::note(i18n("Recent"), &popup));
        popup.addContent(row);
    }

    auto *more = new PaneroMoreOptions(QStringLiteral("Connect"), &popup);
    auto *user = new QLineEdit(&popup);
    user->setObjectName(QStringLiteral("paneroConnectUser"));
    user->setPlaceholderText(KUser().loginName());
    PaneroPopupParts::styleField(user);
    // a port is typed, not stepped: a plain field (empty: the kind's usual port, D-060)
    auto *port = new QLineEdit(&popup);
    port->setObjectName(QStringLiteral("paneroConnectPort"));
    port->setValidator(new QIntValidator(1, 65535, port));
    port->setPlaceholderText(i18nc("network port", "Usual"));
    port->setMaximumWidth(port->fontMetrics().horizontalAdvance(QStringLiteral("0000000000")) + 24);
    PaneroPopupParts::styleField(port);
    more->setContent(PaneroPopupParts::form(&popup, {{i18n("User name"), user}, {i18n("Port"), port}}));
    popup.addContent(more);

    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *go = popup.addButton(i18n("Connect"), QIcon(), 1, PaneroPopup::Primary);

    auto scheme = [&]() {
        const int i = kind->current();
        return i >= 0 && i < list.size() ? list[i].scheme : QStringLiteral("sftp");
    };
    auto update = [&]() {
        const QUrl url = urlFor(address->text(), scheme(), user->text(), port->text().toInt());
        go->setEnabled(url.isValid() && !url.isEmpty());
        hint->setText(url.isEmpty() ? QString() : i18n("Opens %1", url.toDisplayString()));
        hint->setVisible(!url.isEmpty());
        popup.updateSize();
    };
    QObject::connect(address, &QLineEdit::textChanged, &popup, update);
    QObject::connect(user, &QLineEdit::textChanged, &popup, update);
    QObject::connect(port, &QLineEdit::textChanged, &popup, update);
    QObject::connect(kind, &PaneroSegments::currentChanged, &popup, update);
    popup.setInitialFocus(address);
    update();

    const int answer = popup.run();
    const QUrl url = answer == 1 ? urlFor(address->text(), scheme(), user->text(), port->text().toInt()) : QUrl();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: connect popup answer=%d url=%s\n", answer, qPrintable(url.toDisplayString()));
    if (url.isEmpty())
        return url;

    const QString remembered = url.toString(QUrl::RemovePassword);
    recent.removeAll(remembered);
    recent.prepend(remembered);
    config.writeEntry("Recent Servers", recent.mid(0, MaxRecent));
    config.writeEntry("Server Kind", url.scheme());
    return url;
}
