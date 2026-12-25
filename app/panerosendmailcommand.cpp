/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosendmailcommand.h"

#include <KShell>

#include <QUrl>

namespace
{
/// A file as a URL in a list Thunderbird splits at commas, inside '…'
QString attachmentUrl(const QString &path)
{
    QString url = QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded());
    url.replace(QLatin1Char(','), QLatin1String("%2C"));
    url.replace(QLatin1Char('\''), QLatin1String("%27"));
    return url;
}

bool isFieldCode(const QString &argument)
{
    return argument.size() == 2 && argument.at(0) == QLatin1Char('%');
}
}

namespace PaneroSendMailCommand
{
Kind kindOf(const QString &desktopId, const QString &exec)
{
    const QString name = (desktopId + QLatin1Char(' ') + exec).toLower();
    for (const char *known : {"thunderbird", "betterbird", "icedove", "seamonkey"}) {
        if (name.contains(QLatin1String(known)))
            return Kind::Thunderbird;
    }
    if (name.contains(QLatin1String("evolution")))
        return Kind::Evolution;
    if (name.contains(QLatin1String("kmail")))
        return Kind::KMail;
    if (name.contains(QLatin1String("claws-mail")) || name.contains(QLatin1String("sylpheed")))
        return Kind::Claws;
    return Kind::None;
}

Mailer mailer(const QString &name, const QString &desktopId, const QString &exec, const QString &flatpakId)
{
    Mailer m;
    m.name = name;
    m.desktopId = desktopId;
    m.flatpak = flatpakId;
    KShell::Errors errors = KShell::NoError;
    const QStringList arguments = KShell::splitArgs(exec, KShell::AbortOnMeta | KShell::TildeExpand, &errors);
    if (errors != KShell::NoError || arguments.isEmpty())
        return m;
    if (!flatpakId.isEmpty()) {
        // "flatpak run --branch=… --command=thunderbird --file-forwarding org.mozilla.thunderbird @@u %u @@":
        // everything up to the Flatpak's id, without the file forwarding (Panero hands
        // the files over through the document portal itself)
        const int id = arguments.indexOf(flatpakId);
        if (id < 0)
            return m;
        for (int i = 0; i <= id; ++i) {
            if (arguments.at(i) != QLatin1String("--file-forwarding"))
                m.command << arguments.at(i);
        }
    } else {
        // the program (after "env NAME=value …") and its own options; the field codes
        // and an option they belong to ("-caption %c") are left out
        for (int i = 0; i < arguments.size(); ++i) {
            const QString &argument = arguments.at(i);
            if (isFieldCode(argument) || argument.startsWith(QLatin1String("@@")))
                continue;
            if ((argument == QLatin1String("-caption") || argument == QLatin1String("--caption") || argument == QLatin1String("--icon"))
                && i + 1 < arguments.size() && isFieldCode(arguments.at(i + 1))) {
                ++i;
                continue;
            }
            m.command << argument;
        }
    }
    if (m.command.isEmpty())
        return m;
    m.kind = kindOf(desktopId, exec);
    return m;
}

QStringList compose(const Mailer &mailer, const QString &subject, const QStringList &attachments)
{
    QStringList command = mailer.command;
    switch (mailer.kind) {
    case Kind::Thunderbird: {
        // values in '…': a quote in the subject would end it
        QString title = subject;
        title.replace(QLatin1Char('\''), QChar(0x2019));
        QStringList urls;
        for (const QString &file : attachments)
            urls << attachmentUrl(file);
        QString spec = QStringLiteral("subject='%1'").arg(title);
        if (!urls.isEmpty())
            spec += QStringLiteral(",attachment='%1'").arg(urls.join(QLatin1Char(',')));
        command << QStringLiteral("-compose") << spec;
        break;
    }
    case Kind::Evolution: {
        QString link = QStringLiteral("mailto:?subject=") + QString::fromLatin1(QUrl::toPercentEncoding(subject));
        for (const QString &file : attachments)
            link += QStringLiteral("&attach=") + QString::fromLatin1(QUrl::toPercentEncoding(QString::fromLatin1(QUrl::fromLocalFile(file).toEncoded())));
        command << link;
        break;
    }
    case Kind::KMail:
        command << QStringLiteral("--subject") << subject;
        for (const QString &file : attachments)
            command << QStringLiteral("--attach") << file;
        break;
    case Kind::Claws:
        command << QStringLiteral("--compose") << (QStringLiteral("mailto:?subject=") + QString::fromLatin1(QUrl::toPercentEncoding(subject)));
        if (!attachments.isEmpty())
            command << QStringLiteral("--attach") << attachments;
        break;
    case Kind::Mapi: // (not a command)
    case Kind::None:
        return {};
    }
    return command;
}
}
