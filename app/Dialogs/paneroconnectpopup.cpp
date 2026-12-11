/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroconnectpopup.h"

#include "paneropopup.h"
#include "paneropopupparts.h"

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
