/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophonetree.h"

#include <QSet>

PaneroPhoneTree::PaneroPhoneTree(std::unique_ptr<PaneroPhone> phone)
    : m_phone(std::move(phone))
{
}

QStringList PaneroPhoneTree::parts(const QString &path)
{
    return path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
}

QString PaneroPhoneTree::joined(const QStringList &parts)
{
    return parts.join(QLatin1Char('/'));
}

PaneroPhoneTree::Result PaneroPhoneTree::readFolder(const QStringList &parts, const PaneroPhone::Found &found)
{
    PaneroPhoneEntry folder;
    if (!parts.isEmpty()) {
        const Result there = findParts(parts, &folder);
        if (there != Result::Done)
            return there;
        if (!folder.folder)
            return Result::NotFound;
    }
    Folder read;
    bool stopped = false;
    const Result result = m_phone->list(folder.id, [&read, &found, &stopped](const QVector<PaneroPhoneEntry> &entries) {
        QVector<PaneroPhoneEntry> named = entries;
        for (PaneroPhoneEntry &entry : named) {
            entry.name.replace(QLatin1Char('/'), QChar(0x2044)); // as KIO does
            if (entry.name.isEmpty() || entry.name == QLatin1String(".") || entry.name == QLatin1String(".."))
                entry.name = QLatin1Char('_') + entry.name;
            const QString name = entry.name;
            const int dot = entry.folder ? -1 : name.lastIndexOf(QLatin1Char('.'));
            for (int n = 2; read.entries.contains(entry.name); ++n)
                entry.name = QStringLiteral("%1 (%2)%3").arg(name.left(dot > 0 ? dot : name.size())).arg(n).arg(dot > 0 ? name.mid(dot) : QString());
            read.entries.insert(entry.name, entry);
        }
        stopped = found && !found(named);
        return !stopped;
    });
    if (result != Result::Done || stopped) {
        m_folders.remove(joined(parts));
        return result == Result::Done ? Result::Cancelled : result;
    }
    read.read.start();
    m_folders.insert(joined(parts), read);
    return Result::Done;
}

PaneroPhoneTree::Result PaneroPhoneTree::findParts(const QStringList &parts, PaneroPhoneEntry *entry)
{
    if (parts.isEmpty()) {
        *entry = PaneroPhoneEntry();
        entry->folder = true;
        return Result::Done;
    }
    const QStringList parent = parts.mid(0, parts.size() - 1);
    const QString key = joined(parent);
    for (int turn = 0; turn < 2; ++turn) {
        const auto known = m_folders.constFind(key);
        if (known != m_folders.constEnd()) {
            const auto it = known->entries.constFind(parts.last());
            if (it != known->entries.constEnd()) {
                *entry = *it;
                return Result::Done;
            }
            if (turn == 1 || known->read.elapsed() < BelievedMs)
                return Result::NotFound;
        }
        const Result read = readFolder(parent);
        if (read != Result::Done)
            return read;
    }
    return Result::NotFound;
}

PaneroPhoneTree::Result PaneroPhoneTree::parentOf(const QStringList &parts, PaneroPhoneEntry *folder)
{
    if (parts.size() < 2)
        return Result::Denied; // beside the storages there is nothing
    const Result found = findParts(parts.mid(0, parts.size() - 1), folder);
    if (found == Result::Done && !folder->folder)
        return Result::NotFound;
    return found;
}

void PaneroPhoneTree::remember(const QStringList &parts, const PaneroPhoneEntry &entry)
{
    const auto known = m_folders.find(joined(parts.mid(0, parts.size() - 1)));
    if (known != m_folders.end())
        known->entries.insert(parts.last(), entry);
}

void PaneroPhoneTree::forget(const QStringList &parts)
{
    const auto known = m_folders.find(joined(parts.mid(0, parts.size() - 1)));
    if (known != m_folders.end())
        known->entries.remove(parts.last());
    const QString path = joined(parts);
    for (auto it = m_folders.begin(); it != m_folders.end();)
        it = it.key() == path || it.key().startsWith(path + QLatin1Char('/')) ? m_folders.erase(it) : ++it;
}

PaneroPhoneTree::Result PaneroPhoneTree::find(const QString &path, PaneroPhoneEntry *entry)
{
    return findParts(parts(path), entry);
}

PaneroPhoneTree::Result PaneroPhoneTree::list(const QString &path, const PaneroPhone::Found &found)
{
    const QStringList folder = parts(path);
    Result result = readFolder(folder, found);
    if (result == Result::NotFound && !folder.isEmpty()) {
        // the ids of the way there may be old: a phone gives new ones when it was plugged in again
        m_folders.clear();
        result = readFolder(folder, found);
    }
    return result;
}

PaneroPhoneTree::Result PaneroPhoneTree::read(const QString &path, const PaneroPhone::Take &take)
{
    PaneroPhoneEntry entry;
    const Result found = findParts(parts(path), &entry);
    if (found != Result::Done)
        return found;
    if (entry.folder)
        return Result::Unsupported;
    qint64 got = 0;
    const Result result = m_phone->read(entry.id, [&got, &take](const QByteArray &piece) {
        got += piece.size();
        return take(piece);
    });
    // a phone that is unplugged may just end: a short file is no copy (4 GB: some phones count no further)
    if (result == Result::Done && got < entry.size && entry.size != 0xffffffffLL)
        return Result::Failed;
    return result;
}

PaneroPhoneTree::Result PaneroPhoneTree::write(const QString &path, qint64 size, const QDateTime &modified, bool overwrite, const PaneroPhone::Next &next)
{
    const QStringList target = parts(path);
    PaneroPhoneEntry folder;
    Result result = parentOf(target, &folder);
    if (result != Result::Done)
        return result;
    PaneroPhoneEntry old;
    result = findParts(target, &old);
    const bool replaces = result == Result::Done;
    if (replaces && (old.folder || !overwrite))
        return Result::Exists;
    if (!replaces && result != Result::NotFound)
        return result;

    bool aside = false;
    if (replaces) {
        aside = m_phone->rename(old.id, target.last() + QStringLiteral(".panero-old")) == Result::Done;
        if (!aside) { // (this phone gives no other names: the old one has to go first)
            result = m_phone->remove(old.id);
            if (result != Result::Done)
                return result;
            forget(target);
        }
    }
    QString id;
    result = m_phone->write(folder.id, target.last(), size, modified, next, &id);
    PaneroPhoneEntry written;
    if (result == Result::Done) {
        // what the phone says it has, not what was sent
        result = m_phone->facts(id, &written);
        if (result == Result::Done && written.size != size && written.size != 0xffffffffLL)
            result = Result::Failed;
    }
    if (result != Result::Done) {
        if (!id.isEmpty())
            m_phone->remove(id);
        if (aside)
            m_phone->rename(old.id, target.last());
        // (a phone may keep its own list: ask again)
        m_folders.remove(joined(target.mid(0, target.size() - 1)));
        return result;
    }
    if (aside)
        m_phone->remove(old.id);
    written.name = target.last();
    remember(target, written);
    return Result::Done;
}

PaneroPhoneTree::Result PaneroPhoneTree::makeFolder(const QString &path)
{
    const QStringList target = parts(path);
    PaneroPhoneEntry folder;
    Result result = parentOf(target, &folder);
    if (result != Result::Done)
        return result;
    PaneroPhoneEntry made;
    result = findParts(target, &made);
    if (result == Result::Done)
        return Result::Exists;
    if (result != Result::NotFound)
        return result;
    made = PaneroPhoneEntry();
    result = m_phone->makeFolder(folder.id, target.last(), &made.id);
    if (result != Result::Done)
        return result;
    made.name = target.last();
    made.folder = true;
    made.modified = QDateTime::currentDateTime();
    remember(target, made);
    return Result::Done;
}

PaneroPhoneTree::Result PaneroPhoneTree::remove(const QString &path)
{
    const QStringList target = parts(path);
    if (target.size() < 2)
        return Result::Denied;
    PaneroPhoneEntry entry;
    Result result = findParts(target, &entry);
    if (result != Result::Done)
        return result;
    result = m_phone->remove(entry.id);
    if (result == Result::Done || result == Result::NotFound)
        forget(target);
    return result;
}

PaneroPhoneTree::Result PaneroPhoneTree::rename(const QString &from, const QString &to, bool overwrite)
{
    const QStringList source = parts(from);
    const QStringList target = parts(to);
    if (source.size() < 2 || target.size() < 2)
        return Result::Denied;
    if (source.mid(0, source.size() - 1) != target.mid(0, target.size() - 1))
        return Result::Unsupported;
    PaneroPhoneEntry entry;
    Result result = findParts(source, &entry);
    if (result != Result::Done)
        return result;
    if (source == target)
        return Result::Done;
    PaneroPhoneEntry old;
    result = findParts(target, &old);
    // (another case of the same name is the same file)
    if (result == Result::Done) {
        if (!overwrite || old.folder)
            return Result::Exists;
        result = m_phone->remove(old.id);
        if (result != Result::Done)
            return result;
        forget(target);
    } else if (result != Result::NotFound) {
        return result;
    }
    result = m_phone->rename(entry.id, target.last());
    if (result != Result::Done)
        return result;
    forget(source);
    entry.name = target.last();
    remember(target, entry);
    return Result::Done;
}

PaneroPhoneTree::Result PaneroPhoneTree::storage(const QString &path, PaneroPhoneEntry *entry)
{
    const QStringList all = parts(path);
    if (all.isEmpty())
        return Result::NotFound;
    m_folders.remove(QString()); // (how much is free changes)
    return findParts(all.mid(0, 1), entry);
}
