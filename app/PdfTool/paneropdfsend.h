/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFSEND_H
#define PANEROPDFSEND_H

#include <QByteArray>
#include <QEventLoopLocker>
#include <QObject>
#include <QStringList>

#include <functional>

class QProcess;
class QTemporaryDir;

/**
 * Hands one PDF to the printer with CUPS' `lp`. A protected PDF is opened first by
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
    using Arguments = std::function<QStringList(const QString &file)>;

    /// @p arguments: lp's for the file it gets (@p path or the opened copy).
    /// Deletes itself when done.
    PaneroPdfSend(const QString &path, const QByteArray &password, const Arguments &arguments);
    ~PaneroPdfSend() override;
    void start();
    /// Its window is gone: what goes wrong from now on is said in a message.
    void leaveAlone();
    /// Prints that are under way (the tool is not idle).
    static int running();
    /// @p done is called when the last of them has ended.
    static void whenIdle(const std::function<void()> &done);

Q_SIGNALS:
    /// lp gets the file now.
    void sending(const QStringList &arguments);
    /// @p error is empty when the printer system took it; @p output is lp's.
    void done(const QString &error, const QString &output);

private:
    void open();
    void send(const QString &file);
    void end(const QString &error, const QString &output = QString());
    void giveUp();
    QString m_path;
    QByteArray m_password;
    Arguments m_arguments;
    QProcess *m_process = nullptr;
    QTemporaryDir *m_folder = nullptr; // the opened copy
    bool m_alone = false;
    bool m_ended = false;
    QEventLoopLocker m_stay; // the program stays until this is done
};

#endif // PANEROPDFSEND_H
