/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Stands in for Konsole's part in dev/scripts/gui-main-window-test.sh (it is not installed on every
// computer that tests). What Panero types into the terminal goes to the file
// PANERO_FAKE_TERMINAL_LOG; while the file PANERO_FAKE_TERMINAL_BUSY exists, "a program runs in it".

#include <QFile>
#include <QLabel>
#include <QVariant>

#include <KParts/ReadOnlyPart>
#include <KPluginFactory>
#include <kde_terminal_interface.h>

class FakeTerminalPart : public KParts::ReadOnlyPart, public TerminalInterface
{
    Q_OBJECT
    Q_INTERFACES(TerminalInterface)
public:
    FakeTerminalPart(QWidget *parentWidget, QObject *parent, const QVariantList &)
        : KParts::ReadOnlyPart(parent)
    {
        auto *screen = new QLabel(QStringLiteral("$"), parentWidget);
        screen->setFocusPolicy(Qt::StrongFocus);
        screen->setMinimumHeight(60);
        setWidget(screen);
    }

    void startProgram(const QString &, const QStringList &) override {}
    void showShellInDir(const QString &dir) override { write("shell in " + dir.toUtf8() + '\n'); }
    void sendInput(const QString &text) override { write(text.toUtf8()); }
    int terminalProcessId() override { return 0; } // (nobody to send a signal to)
    int foregroundProcessId() override { return QFile::exists(qEnvironmentVariable("PANERO_FAKE_TERMINAL_BUSY")) ? 12345 : -1; }
    QString foregroundProcessName() override { return QString(); }
    QString currentWorkingDirectory() const override { return QString(); }

protected:
    bool openFile() override { return true; }

private:
    static void write(const QByteArray &text)
    {
        QFile log(qEnvironmentVariable("PANERO_FAKE_TERMINAL_LOG"));
        if (log.open(QIODevice::WriteOnly | QIODevice::Append))
            log.write(text);
    }
};

K_PLUGIN_FACTORY(FakeTerminalPartFactory, registerPlugin<FakeTerminalPart>();)

#include "faketerminalpart.moc"
