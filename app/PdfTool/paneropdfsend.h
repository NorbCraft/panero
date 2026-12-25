/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFSEND_H
#define PANEROPDFSEND_H

#include "paneropdfprintjob.h"

#ifdef Q_OS_WIN
#include "../Print/panerowinprinter.h"
#endif

#include <QByteArray>
#include <QEventLoopLocker>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>

class QProcess;
class QTemporaryDir;

/**
 * Hands one PDF to the printer. Windows: a worker draws the pages for the printer
 * (paneropdfwinprint.h). Else CUPS' `lp` gets the file itself. A protected PDF is opened first by
 * qpdf (its password goes to qpdf's standard input, never on a command line) into a
 * private temporary copy, which lives until lp has it.
 *
 * It has no owner: a window that is closed at once does not lose its print (review
 * 6-4). Panero, or the tool, stays until the file is sent, and a refusal that has no
 * window any more to say so gets a message of its own.
 */
class PaneroPdfSend : public QObject
{
    Q_OBJECT
public:
    /// Deletes itself when done.
    PaneroPdfSend(const QString &path, const QByteArray &password, const PaneroPdfPrintJob::Options &options);
#ifdef Q_OS_WIN
    /// What was set in the printer's own window, too.
    void setSettings(const PaneroWinPrinter::Settings &settings) { m_settings = settings; }
#endif
    ~PaneroPdfSend() override;
    void start();
    /// Its window is gone: what goes wrong from now on is said in a message.
    void leaveAlone();
    /// Prints that are under way (the tool is not idle).
    static int running();
    /// @p done is called when the last of them has ended.
    static void whenIdle(const std::function<void()> &done);

Q_SIGNALS:
    /// The printer gets the file now; @p arguments are lp's.
    void sending(const QStringList &arguments);
    /// Windows: @p done of @p total pages are drawn.
    void progress(int done, int total);
    /// @p error is empty when the printer system took it; @p output is lp's.
    void done(const QString &error, const QString &output);

private:
    void open();
    void send(const QString &file);
    void end(const QString &error, const QString &output = QString());
    void giveUp();
    QString m_path;
    QByteArray m_password;
    PaneroPdfPrintJob::Options m_options;
    QProcess *m_process = nullptr;
    QTemporaryDir *m_folder = nullptr; // the opened copy
#ifdef Q_OS_WIN
    PaneroWinPrinter::Settings m_settings;
#endif
    std::shared_ptr<std::atomic<bool>> m_stop; ///< Windows: set to end the drawing
    bool m_alone = false;
    bool m_ended = false;
    QEventLoopLocker m_stay; // the program stays until this is done
};

#endif // PANEROPDFSEND_H
