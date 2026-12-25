/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroreportproblem.h"
#include "../Dialogs/panerofit.h"

#include "../krservices.h"
#include "krusaderversion.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProxyStyle>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QSysInfo>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KCoreAddons/KCoreAddons>
#include <KCoreAddons/kcoreaddons_version.h>
#include <KI18n/KLocalizedString>

namespace PaneroReportProblem
{
namespace
{
QString env(const char *name)
{
    const QString value = qEnvironmentVariable(name);
    return value.isEmpty() ? QStringLiteral("(not set)") : value;
}

/// PRETTY_NAME of /etc/os-release (with the code name), else Qt's product name
QString distribution()
{
    QString pretty;
    QString codename;
    for (const char *path : {"/etc/os-release", "/usr/lib/os-release"}) {
        QFile file(QString::fromLatin1(path));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QTextStream in(&file);
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0)
                continue;
            const QString key = line.left(eq);
            QString value = line.mid(eq + 1).trimmed();
            if (value.size() >= 2 && (value.startsWith(QLatin1Char('"')) || value.startsWith(QLatin1Char('\''))))
                value = value.mid(1, value.size() - 2);
            if (key == QLatin1String("PRETTY_NAME"))
                pretty = value;
            else if (key == QLatin1String("UBUNTU_CODENAME") || (key == QLatin1String("VERSION_CODENAME") && codename.isEmpty()))
                codename = value;
        }
        break;
    }
    if (pretty.isEmpty())
        pretty = QSysInfo::prettyProductName();
    if (!codename.isEmpty() && !pretty.contains(codename, Qt::CaseInsensitive))
        pretty += QStringLiteral(" (%1)").arg(codename);
    return pretty;
}

QString screens()
{
    QStringList list;
    const QList<QScreen *> all = QGuiApplication::screens();
    for (const QScreen *s : all)
        list << QStringLiteral("%1x%2 at %3x").arg(s->size().width()).arg(s->size().height()).arg(s->devicePixelRatio());
    return list.isEmpty() ? QStringLiteral("(none)") : list.join(QStringLiteral(", "));
}

QString paneroLook()
{
    const KConfigGroup look(KSharedConfig::openConfig(), "Panero Appearance");
    QStringList entries;
    const QMap<QString, QString> map = look.entryMap();
    for (auto it = map.constBegin(); it != map.constEnd(); ++it)
        entries << QStringLiteral("%1=%2").arg(it.key(), it.value());
    return entries.isEmpty() ? QStringLiteral("(defaults)") : entries.join(QStringLiteral(", "));
}

/// "fusion" - also behind a proxy style or the application style sheet
QString styleName()
{
    const QStyle *style = QApplication::style();
    if (!style)
        return QString();
    QString name = style->objectName();
    const auto *proxy = qobject_cast<const QProxyStyle *>(style);
    if (proxy && proxy->baseStyle()) {
        const QString base = proxy->baseStyle()->objectName();
        name = name.isEmpty() ? base : QStringLiteral("%1 (%2)").arg(name, base);
    }
    if (name.isEmpty() && qstrcmp(style->metaObject()->className(), "QStyleSheetStyle") == 0) {
        // QApplication::setStyleSheet() keeps the real style as a child of the style sheet style
        const QStyle *base = style->findChild<const QStyle *>(QString(), Qt::FindDirectChildrenOnly);
        if (base && !base->objectName().isEmpty())
            name = QStringLiteral("%1 with a style sheet").arg(base->objectName());
    }
    if (name.isEmpty())
        name = QString::fromLatin1(style->metaObject()->className());
    return name;
}

QString withoutHome(QString text)
{
    const QString home = QDir::homePath();
    if (home.size() > 1) {
        text.replace(home, QStringLiteral("~"));
        text.replace(QDir::toNativeSeparators(home), QStringLiteral("~"));
    }
    // Panero (RL-6): removable media are mounted below the user name, too
    const QString user = qEnvironmentVariable("USER");
    if (!user.isEmpty()) {
        for (const QString &base : {QStringLiteral("/media/"), QStringLiteral("/run/media/")})
            text.replace(base + user + QLatin1Char('/'), base + QStringLiteral("<user>/"));
    }
    return text;
}
} // namespace

QString issueUrl()
{
    return QStringLiteral(PANERO_HOMEPAGE "/issues/new");
}

QString systemInformation()
{
    const QFont font = QApplication::font();
    QStringList lines;
    lines << QStringLiteral("- Panero: %1 (based on Krusader %2)")
                 .arg(QCoreApplication::applicationVersion(), QStringLiteral(KRUSADER_BASE_VERSION));
    lines << QStringLiteral("- Distribution: %1").arg(distribution());
    lines << QStringLiteral("- Kernel: %1 %2, %3")
                 .arg(QSysInfo::kernelType(), QSysInfo::kernelVersion(), QSysInfo::currentCpuArchitecture());
    lines << QStringLiteral("- Desktop (XDG_CURRENT_DESKTOP): %1").arg(env("XDG_CURRENT_DESKTOP"));
    lines << QStringLiteral("- Session (XDG_SESSION_TYPE): %1, Qt platform: %2")
                 .arg(env("XDG_SESSION_TYPE"), QGuiApplication::platformName());
    lines << QStringLiteral("- QT_QPA_PLATFORMTHEME: %1").arg(env("QT_QPA_PLATFORMTHEME"));
    lines << QStringLiteral("- Qt: %1 (built with %2)").arg(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR));
    lines << QStringLiteral("- KDE Frameworks: %1 (built with %2)")
                 .arg(KCoreAddons::versionString(), QStringLiteral(KCOREADDONS_VERSION_STRING));
    lines << QStringLiteral("- Style: %1").arg(styleName());
    lines << QStringLiteral("- Icon theme: %1 (fallback %2)").arg(QIcon::themeName(), QIcon::fallbackThemeName());
    lines << QStringLiteral("- Font: %1, %2 pt").arg(font.family()).arg(font.pointSizeF());
    lines << QStringLiteral("- Panero look: %1").arg(paneroLook());
    lines << QStringLiteral("- Screens: %1").arg(screens());
    lines << QStringLiteral("- Language: %1").arg(QLocale::system().name());
    lines << QStringLiteral("- Program: %1").arg(QCoreApplication::applicationFilePath());
    return withoutHome(lines.join(QLatin1Char('\n')));
}

QString reportText()
{
    const QStringList log = KrServices::recentLogLines();
    QString text = QStringLiteral("### System\n\n") + systemInformation() + QStringLiteral("\n\n");
    text += log.size() == 1 ? QStringLiteral("### Recent messages of Panero (1 line)\n\n```\n")
                            : QStringLiteral("### Recent messages of Panero (%1 lines)\n\n```\n").arg(log.size());
    text += log.isEmpty() ? QStringLiteral("(no messages)") : withoutHome(log.join(QLatin1Char('\n')));
    text += QStringLiteral("\n```\n");
    return text;
}

void show(QWidget *parent)
{
    auto *dialog = new QDialog(parent);
    dialog->setObjectName(QStringLiteral("PaneroReportProblem"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18n("Report a Problem"));
    auto *layout = new QVBoxLayout(dialog);

    auto *intro = new QLabel(i18n("<p><b>Thank you for reporting a problem.</b></p>"
                                  "<p>On the issue page, describe what you did and what happened. The text below "
                                  "helps to find the cause: your system and Panero's latest messages. Copy it and "
                                  "paste it into the report.</p>"
                                  "<p>Nothing is sent automatically. Please check the text and remove anything you do "
                                  "not want to share (your home folder is already written as ~).</p>"),
                             dialog);
    intro->setWordWrap(true);
    intro->setTextFormat(Qt::RichText);
    layout->addWidget(intro);

    const QString text = reportText();
    auto *view = new QPlainTextEdit(dialog);
    view->setObjectName(QStringLiteral("PaneroReportText"));
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    view->setPlainText(text);
    layout->addWidget(view, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    QPushButton *copy = buttons->addButton(i18n("Co&py"), QDialogButtonBox::ActionRole);
    copy->setObjectName(QStringLiteral("PaneroReportCopy"));
    copy->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
    QPushButton *open = buttons->addButton(i18n("&Open the Issue Page"), QDialogButtonBox::ActionRole);
    open->setObjectName(QStringLiteral("PaneroReportOpen"));
    open->setIcon(QIcon::fromTheme(QStringLiteral("internet-web-browser")));
    open->setToolTip(issueUrl());
    copy->setDefault(true);
    layout->addWidget(buttons);

    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    QObject::connect(copy, &QPushButton::clicked, dialog, [copy, text]() {
        QApplication::clipboard()->setText(text, QClipboard::Clipboard);
        copy->setText(i18n("Copied"));
        QTimer::singleShot(2500, copy, [copy]() { copy->setText(i18n("Co&py")); });
    });
    QObject::connect(open, &QPushButton::clicked, dialog, []() {
        QDesktopServices::openUrl(QUrl(issueUrl()));
    });

    dialog->resize(PaneroFit::onScreen(dialog, QSize(760, 620)));
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}
} // namespace PaneroReportProblem
