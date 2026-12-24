/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORENAMEBATCH_H
#define PANERORENAMEBATCH_H

#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QUrl>

#include <functional>

/**
 * Renames files of one folder one after another as KIO jobs (PaneroMultiRename::plan gives
 * the order). All or nothing: on an error, or when it is cancelled, those renamed so far get
 * their old names back. Used by Multi-Rename and by its undo step (Ctrl+Z), which also
 * works when the window is closed. Deletes itself.
 */
class PaneroRenameBatch : public QObject
{
    Q_OBJECT
public:
    using Steps = QList<QPair<QString, QString>>;
    /// @p done gets why it stopped; empty: every file has its new name.
    PaneroRenameBatch(const QUrl &folder, const Steps &steps, const std::function<void(const QString &error)> &done, QObject *parent = nullptr);
    void start();
    /// Stops after the rename that runs and gives the old names back.
    void cancel() { m_cancel = true; }

Q_SIGNALS:
    void progress(int next, int count, bool rollingBack);

private:
    void next();

    QUrl m_folder;
    Steps m_steps;
    Steps m_done;
    int m_next = 0;
    bool m_cancel = false;
    bool m_rollingBack = false;
    QString m_error;
    std::function<void(const QString &)> m_finished;
};

#endif // PANERORENAMEBATCH_H
