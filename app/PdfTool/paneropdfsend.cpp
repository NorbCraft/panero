/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfsend.h"

#include "../Dialogs/paneropopup.h"
#include "../ToolKit/panerolp.h"
#include "../ToolKit/paneroprogram.h"

#include <KLocalizedString>
#include <QCoreApplication>
#ifdef Q_OS_WIN
#include "paneropdfwinprint.h"

#include <QFutureWatcher>
#include <QtConcurrentRun>
#endif
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

namespace
{
int s_running = 0;
std::function<void()> s_idle;
// a printer system that does not answer: after this time a print without a window is given up
const int AloneMs = 120000;
}

PaneroPdfSend::PaneroPdfSend(const QString &path, const QByteArray &password, const PaneroPdfPrintJob::Options &options)
    : m_path(path)
    , m_password(password)
    , m_options(options)
    , m_stop(std::make_shared<std::atomic<bool>>(false))
{
    ++s_running;
    // Panero ends (the end of the session): lp gets a moment more, and the copy goes in any case
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        *m_stop = true; // (Windows: QThreadPool waits for the page that is drawn)
        if (m_process && m_process->program() == PaneroLp::program())
            m_process->waitForFinished(3000);
        s_idle = nullptr;
        delete this;
    });
}

PaneroPdfSend::~PaneroPdfSend()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(500);
        delete m_process;
    }
    delete m_folder;
    m_password.fill('\0');
    if (--s_running == 0 && s_idle)
        s_idle();
}

int PaneroPdfSend::running()
{
    return s_running;
}

void PaneroPdfSend::whenIdle(const std::function<void()> &done)
{
    s_idle = done;
}

void PaneroPdfSend::leaveAlone()
{
    disconnect(this, &PaneroPdfSend::sending, nullptr, nullptr);
    disconnect(this, &PaneroPdfSend::done, nullptr, nullptr);
    m_alone = true;
#ifndef Q_OS_WIN // (the pages of a long PDF take their time there; Windows' queue shows them)
    QTimer::singleShot(AloneMs, this, &PaneroPdfSend::giveUp);
#endif
}

void PaneroPdfSend::giveUp()
{
    end(i18n("The printer system did not answer."));
}

#ifdef Q_OS_WIN
void PaneroPdfSend::start()
{
    Q_EMIT sending(QStringList());
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher]() { end(watcher->result()); });
    const QPointer<PaneroPdfSend> self(this);
    const auto stop = m_stop;
    const auto drawn = [self, stop](int done, int total) {
        QMetaObject::invokeMethod(qApp, [self, done, total]() {
            if (self)
                Q_EMIT self->progress(done, total);
        }, Qt::QueuedConnection);
        return !*stop;
    };
    const QString path = m_path;
    const QByteArray password = m_password;
    const PaneroPdfPrintJob::Options options = m_options;
    const PaneroWinPrinter::Settings settings = m_settings;
    watcher->setFuture(QtConcurrent::run([path, password, options, settings, drawn]() { return PaneroPdfWinPrint::print(path, password, options, settings, drawn); }));
}
#else
void PaneroPdfSend::start()
{
    if (m_password.isEmpty())
        send(m_path);
    else
        open();
}

#endif

void PaneroPdfSend::open()
{
    // CUPS cannot open a protected PDF
    const QString qpdf = PaneroProgram::find(QStringLiteral("qpdf"));
    if (qpdf.isEmpty()) {
        end(i18n("Printing a protected PDF needs the qpdf program.") + QLatin1Char(' ') + PaneroProgram::missing(QStringLiteral("qpdf")));
        return;
    }
    m_folder = new QTemporaryDir(QDir::tempPath() + QStringLiteral("/panero-print-XXXXXX"));
    if (!m_folder->isValid()) {
        end(i18n("Could not make a temporary folder for printing."));
        return;
    }
    QFile::setPermissions(m_folder->path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString copy = m_folder->filePath(QFileInfo(m_path).fileName());
    m_process = new QProcess(this);
    m_process->setProgram(qpdf);
    m_process->setArguments({QStringLiteral("--password-file=-"), QStringLiteral("--decrypt"), QStringLiteral("--"), m_path, copy});
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, copy](int code, QProcess::ExitStatus status) {
        const QString errors = QString::fromLocal8Bit(m_process->readAllStandardError()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        // 3: qpdf finished with warnings, the copy is written
        if (status == QProcess::NormalExit && (code == 0 || code == 3) && QFileInfo::exists(copy))
            send(copy);
        else
            end(i18n("The protected PDF could not be prepared for printing.") + (errors.isEmpty() ? QString() : QStringLiteral("\n") + errors));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(i18n("qpdf could not be started."));
    });
    m_process->start();
    m_process->write(m_password + '\n');
    m_process->closeWriteChannel();
}

void PaneroPdfSend::send(const QString &file)
{
    const QStringList arguments = PaneroPdfPrintJob::lpArguments(m_options, file);
    Q_EMIT sending(arguments);
    m_process = new QProcess(this);
    m_process->setProgram(PaneroLp::program());
    m_process->setArguments(arguments);
    m_process->setStandardInputFile(QProcess::nullDevice());
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromLocal8Bit(m_process->readAllStandardOutput());
        const QString errors = QString::fromLocal8Bit(m_process->readAllStandardError());
        end(status == QProcess::NormalExit && code == 0 ? QString() : PaneroLp::refusal(status == QProcess::NormalExit ? code : -1, errors), output);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(i18n("lp could not be started."));
    });
    m_process->start();
}

void PaneroPdfSend::end(const QString &error, const QString &output)
{
    if (m_ended)
        return;
    m_ended = true;
    if (m_process)
        m_process->disconnect(this);
    // lp has handed the file to CUPS when it ends: the opened copy can go
    delete m_folder;
    m_folder = nullptr;
    if (m_alone && !error.isEmpty()) {
        PaneroPopup popup(nullptr, PaneroPopup::Error, i18n("“%1” was not printed", QFileInfo(m_path).fileName()), error);
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
    }
    Q_EMIT done(error, output);
    deleteLater();
}
