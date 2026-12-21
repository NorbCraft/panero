/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerogiolisting.h"

#include <QList>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace PaneroGioListing
{
bool parseLine(const QByteArray &line, Entry &entry)
{
    // URI \t size \t (type) \t key=value key=value …  (URIs are escaped: no tabs or spaces)
    const QList<QByteArray> fields = line.split('\t');
    if (fields.size() < 3)
        return false;
    const QByteArray &uri = fields.at(0);
    QByteArray segment = uri;
    while (segment.endsWith('/'))
        segment.chop(1);
    const int slash = segment.lastIndexOf('/');
    if (slash < 0)
        return false;
    entry = Entry();
    entry.name = QUrl::fromPercentEncoding(segment.mid(slash + 1));
    if (entry.name.isEmpty())
        return false;
    bool ok = false;
    entry.size = fields.at(1).toLongLong(&ok);
    if (!ok)
        return false;
    const QByteArray &type = fields.at(2);
    entry.isDir = type == "(directory)";
    entry.isSymlink = type == "(symlink)";
    if (fields.size() > 3) {
        for (const QByteArray &pair : fields.at(3).split(' ')) {
            const int eq = pair.indexOf('=');
            if (eq <= 0)
                continue;
            const QByteArray key = pair.left(eq);
            const QByteArray value = pair.mid(eq + 1);
            if (key == "standard::is-symlink")
                entry.isSymlink = entry.isSymlink || value == "TRUE";
            else if (key == "time::modified")
                entry.mtime = value.toLongLong();
            else if (key == "time::access")
                entry.atime = value.toLongLong();
            else if (key == "time::changed")
                entry.ctime = value.toLongLong();
            else if (key == "unix::mode")
                entry.mode = value.toInt();
            else if (key == "unix::uid")
                entry.uid = value.toInt();
            else if (key == "unix::gid")
                entry.gid = value.toInt();
        }
    }
    return true;
}

bool list(const QString &dir, QVector<Entry> &entries)
{
    static const QString program = QStandardPaths::findExecutable(QStringLiteral("gio"));
    if (program.isEmpty())
        return false;
    QProcess gio;
    // -u: escaped URIs (names may hold tabs), -h: hidden entries too (the panel
    // filters them), -n: links as links (their target is looked at separately)
    gio.start(program, {QStringLiteral("list"), QStringLiteral("-u"), QStringLiteral("-h"), QStringLiteral("-n"), QStringLiteral("-a"),
                        QStringLiteral("standard::name,standard::type,standard::size,standard::is-symlink,"
                                       "time::modified,time::access,time::changed,unix::mode,unix::uid,unix::gid"),
                        dir});
    gio.closeWriteChannel();
    // a device that does not answer holds this worker, as reading the folder would
    if (!gio.waitForFinished(-1) || gio.exitStatus() != QProcess::NormalExit || gio.exitCode() != 0)
        return false;
    entries.clear();
    const QByteArray out = gio.readAllStandardOutput();
    for (const QByteArray &line : out.split('\n')) {
        if (line.isEmpty())
            continue;
        Entry entry;
        if (!parseLine(line, entry))
            return false; // not what this code knows: read the folder the usual way
        entries.append(entry);
    }
    return true;
}
}
