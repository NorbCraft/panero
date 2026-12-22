/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotools.h"

#include "panerotoolplugin.h"
#include "panerowindowfront.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPluginLoader>
#include <QRegularExpression>
#include <QUrl>

#include <KI18n/KLocalizedString>
#include <KWindowSystem/KStartupInfo>
#include <KWindowSystem/KWindowSystem>

#include <cstdio>

namespace
{
QString pluginName(const QString &tool)
{
    return QStringLiteral("panero_") + tool;
}

QStringList localPaths(const QStringList &urls)
{
    QStringList paths;
    const QDir base = QDir::current();
    static const QRegularExpression remote(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:/"));
    for (const QString &text : urls) {
        if (text.startsWith(QLatin1String("file:")))
            paths.append(QUrl(text).toLocalFile());
        else if (remote.match(text).hasMatch())
            paths.append(text); // a file on a server or a phone, for Panero Text
        else
            paths.append(QDir::cleanPath(base.absoluteFilePath(text)));
    }
    return paths;
}
} // namespace

PaneroTools *PaneroTools::self()
{
    static PaneroTools *tools = new PaneroTools(QCoreApplication::instance());
    return tools;
}

PaneroTools::PaneroTools(QObject *parent)
    : QObject(parent)
{
}

QStringList PaneroTools::known()
{
    return {QStringLiteral("photos"), QStringLiteral("pdf"), QStringLiteral("player"), QStringLiteral("text"), QStringLiteral("test")};
}

QString PaneroTools::displayName(const QString &tool)
{
    if (tool == QLatin1String("photos"))
        return i18n("Panero Photos");
    if (tool == QLatin1String("pdf"))
        return i18n("Panero PDF");
    if (tool == QLatin1String("player"))
        return i18n("Panero Player");
    if (tool == QLatin1String("text"))
        return i18n("Panero Text");
    return tool;
}

void PaneroTools::setBuiltin(const QString &tool, const Handler &handler)
{
    m_builtins.insert(tool, handler);
}

QString PaneroTools::pluginFile(const QString &tool) const
{
    if (!known().contains(tool) || m_builtins.contains(tool))
        return QString();
    const QString base = pluginName(tool);
    const QStringList names{base + QStringLiteral(".so"), QStringLiteral("lib") + base + QStringLiteral(".so"), base + QStringLiteral(".dll"),
                            QStringLiteral("lib") + base + QStringLiteral(".dll")};
    for (const QString &dir : QCoreApplication::libraryPaths()) {
        for (const QString &name : names) {
            const QFileInfo file(dir + QStringLiteral("/tools/") + name);
            if (file.isFile())
                return file.absoluteFilePath();
        }
    }
    return QString();
}

QStringList PaneroTools::available() const
{
    QStringList tools;
    for (const QString &tool : known()) {
        if (m_builtins.contains(tool) || !pluginFile(tool).isEmpty())
            tools.append(tool);
    }
    return tools;
}

QStringList PaneroTools::loaded() const
{
    QStringList tools;
    for (auto it = m_loaders.constBegin(); it != m_loaders.constEnd(); ++it) {
        if (it.value()->isLoaded())
            tools.append(it.key());
    }
    tools.sort();
    return tools;
}

bool PaneroTools::isIdle() const
{
    for (QPluginLoader *loader : m_loaders) {
        auto *tool = qobject_cast<PaneroToolPlugin *>(loader->instance());
        if (tool && tool->windowCount() > 0)
            return false;
    }
    return true;
}

PaneroToolPlugin *PaneroTools::plugin(const QString &tool)
{
    if (QPluginLoader *loader = m_loaders.value(tool))
        return qobject_cast<PaneroToolPlugin *>(loader->instance());
    const QString file = pluginFile(tool);
    if (file.isEmpty()) {
        m_lastError = i18n("%1 is not part of this installation.", displayName(tool));
        return nullptr;
    }
    QElapsedTimer timer;
    timer.start();
    auto *loader = new QPluginLoader(file, this);
    QObject *root = loader->instance();
    auto *tool_ = qobject_cast<PaneroToolPlugin *>(root);
    if (!tool_) {
        m_lastError = i18n("%1 could not be loaded: %2", displayName(tool), loader->errorString());
        qWarning().noquote() << m_lastError;
        loader->unload();
        delete loader;
        return nullptr;
    }
    m_loaders.insert(tool, loader);
    tool_->setHost(m_host);
    // a plugin announces its last closed window with idle()
    if (root->metaObject()->indexOfSignal("idle()") >= 0)
        connect(root, SIGNAL(idle()), this, SIGNAL(idle()));
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: tool %s loaded in %lld ms\n", qPrintable(tool), static_cast<long long>(timer.elapsed()));
    return tool_;
}

const PaneroPageRenderer *PaneroTools::pageRenderer(const QString &tool)
{
    if (m_builtins.contains(tool) || !known().contains(tool))
        return nullptr;
    PaneroToolPlugin *instance = plugin(tool);
    return instance ? instance->pageRenderer() : nullptr;
}

const PaneroMediaProvider *PaneroTools::mediaProvider(const QString &tool)
{
    if (m_builtins.contains(tool) || !known().contains(tool))
        return nullptr;
    PaneroToolPlugin *instance = plugin(tool);
    return instance ? instance->mediaProvider() : nullptr;
}

bool PaneroTools::open(const QString &tool, const QStringList &urls, const QString &position, const QString &activationToken)
{
    m_lastError.clear();
    const QStringList paths = localPaths(urls);
    if (m_builtins.contains(tool))
        return m_builtins.value(tool)(paths, position, activationToken);
    if (!known().contains(tool)) {
        m_lastError = i18n("Panero has no tool named “%1”. Tools: %2.", tool, available().join(QStringLiteral(", ")));
        return false;
    }
    PaneroToolPlugin *instance = plugin(tool);
    if (!instance)
        return false;
    // the window the tool opens may come to the front
    const PaneroWindowFront::Launch launch(activationToken);
    const bool opened = instance->open(paths, position);
    if (!activationToken.isEmpty() && QGuiApplication::platformName() != QLatin1String("wayland"))
        KStartupInfo::appStarted(activationToken.toUtf8()); // ends the launch feedback
    if (!opened && m_lastError.isEmpty())
        m_lastError = i18n("%1 could not open the files.", displayName(tool));
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: tool %s open %d file(s): %s\n", qPrintable(tool), int(paths.size()), opened ? "ok" : "failed");
    return opened;
}
