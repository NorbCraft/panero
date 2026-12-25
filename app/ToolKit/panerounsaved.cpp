/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerounsaved.h"

#include "paneroinhibit.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QStandardPaths>
#include <QVariantMap>

namespace
{
/// Seldom enough for a slider that is moved, soon enough for a power cut.
constexpr int SoonMs = 800;
/// Work nobody asked for again is thrown away after this many days.
constexpr int KeepDays = 60;
constexpr int Version = 1;
/// On the application object: every tool plugin has a copy of this code, but there is one application.
const char *const unsavedProperty = "paneroUnsaved";

QString folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/unsaved");
}

void trace(const char *what, const QString &tool, const QString &path)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: unsaved %s %s %s", what, qPrintable(tool), qPrintable(QFileInfo(path).fileName()));
}

QString timeOf(const PaneroSafeWriter::Original &original)
{
    return QString::number(original.modified.toMSecsSinceEpoch());
}

/// Notes in the application that @p owner has unsaved work on @p name; empty: no more.
void note(const void *owner, const QString &name)
{
    if (!qApp)
        return;
    QVariantMap all = qApp->property(unsavedProperty).toMap();
    const QString key = QString::number(quintptr(owner), 16);
    if (name.isEmpty())
        all.remove(key);
    else
        all.insert(key, name);
    qApp->setProperty(unsavedProperty, all);
}
}

PaneroUnsaved::PaneroUnsaved(const QString &tool, QObject *parent)
    : QObject(parent)
    , m_tool(tool)
    , m_logout(new PaneroInhibit(PaneroInhibit::Logout, this))
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(SoonMs);
    connect(&m_soon, &QTimer::timeout, this, &PaneroUnsaved::write);
    // ended by a signal: the last change is kept too
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        if (m_soon.isActive())
            write();
    });
}

PaneroUnsaved::~PaneroUnsaved()
{
    // (not written here: the tool, whose child this is, is already half gone)
    note(this, QString());
}

QString PaneroUnsaved::fileFor(const QString &tool, const QString &path)
{
    return folder() + QLatin1Char('/') + tool + QLatin1Char('-')
        + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(24)) + QStringLiteral(".json");
}

QStringList PaneroUnsaved::names()
{
    QStringList names;
    const QVariantMap all = qApp ? qApp->property(unsavedProperty).toMap() : QVariantMap();
    for (const QVariant &name : all) {
        if (!names.contains(name.toString()))
            names << name.toString();
    }
    names.sort();
    return names;
}

void PaneroUnsaved::keep(const PaneroSafeWriter::Original &original, const std::function<QJsonObject()> &state)
{
    if (!m_file.isEmpty() && original.path != m_original.path)
        clear(); // the work is on another file now
    m_original = original;
    m_state = state;
    const QString name = QFileInfo(original.path).fileName();
    note(this, name);
    m_logout->hold(i18n("“%1” has unsaved changes", name));
    if (!state)
        return;
    if (m_file.isEmpty()) {
        const QString all = folder();
        QDir().mkpath(all);
        QFile::setPermissions(all, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QDateTime old = QDateTime::currentDateTime().addDays(-KeepDays);
        for (const QFileInfo &file : QDir(all).entryInfoList(QDir::Files)) {
            if (file.lastModified() < old)
                QFile::remove(file.filePath());
        }
        m_file = fileFor(m_tool, original.path);
        m_lock.reset(new QLockFile(m_file + QStringLiteral(".lock")));
        m_lock->setStaleLockTime(0); // (only the end of its process makes it stale)
        if (!m_lock->tryLock(0))
            m_lock.reset(); // another window has unsaved work on the same file: the last change wins
    }
    if (!m_soon.isActive())
        m_soon.start();
}

void PaneroUnsaved::clear()
{
    note(this, QString());
    m_logout->release();
    m_soon.stop();
    m_state = {};
    if (m_file.isEmpty())
        return;
    QFile::remove(m_file);
    m_lock.reset();
    trace("cleared", m_tool, m_original.path);
    m_file.clear();
}

void PaneroUnsaved::write()
{
    m_soon.stop();
    if (!m_state || m_file.isEmpty())
        return;
    QJsonObject object;
    object.insert(QStringLiteral("version"), Version);
    object.insert(QStringLiteral("path"), m_original.path);
    object.insert(QStringLiteral("size"), QString::number(m_original.size));
    object.insert(QStringLiteral("modified"), timeOf(m_original));
    object.insert(QStringLiteral("state"), m_state());
    // Renamed into place without a flush to the disk: this is the GUI thread, and a slow disk
    // would be felt with every change.
    const QString fresh = m_file + QStringLiteral(".new");
    QFile file(fresh);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    const QByteArray bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    const bool written = file.write(bytes) == bytes.size() && file.flush();
    file.close();
    if (!written) {
        QFile::remove(fresh);
        return;
    }
    QFile::remove(m_file);
    if (QFile::rename(fresh, m_file))
        trace("kept", m_tool, m_original.path);
}

QJsonObject PaneroUnsaved::find(const QString &tool, const PaneroSafeWriter::Original &original)
{
    if (original.path.isEmpty())
        return QJsonObject();
    const QString name = fileFor(tool, original.path);
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly))
        return QJsonObject();
    QLockFile lock(name + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        return QJsonObject(); // a Panero that runs has it
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    if (object.value(QStringLiteral("version")).toInt() != Version || object.value(QStringLiteral("path")).toString() != original.path
        || object.value(QStringLiteral("size")).toString() != QString::number(original.size)
        || object.value(QStringLiteral("modified")).toString() != timeOf(original))
        return QJsonObject(); // the file was changed since: the work does not belong to it any more
    trace("found", tool, original.path);
    return object.value(QStringLiteral("state")).toObject();
}
