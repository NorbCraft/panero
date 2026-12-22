/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The development test tool (never packaged): a plugin that shows the files it was
// asked to open, so the tests can check loading on first use, `panero --tool`, D-Bus
// /Tools and the window identity before the real tools exist.

#include "../panerotoolidentity.h"
#include "../panerotoolplugin.h"

#include <QFileInfo>
#include <QLabel>
#include <QObject>
#include <QShortcut>
#include <QVBoxLayout>
#include <QWidget>

class PaneroToolHost;

class PaneroTestTool : public QObject, public PaneroToolPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PaneroToolPlugin_iid)
    Q_INTERFACES(PaneroToolPlugin)
public:
    bool open(const QStringList &paths, const QString &position) override
    {
        auto *window = new QWidget;
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->setObjectName(QStringLiteral("paneroTestTool"));
        const QString first = paths.isEmpty() ? QStringLiteral("Start page") : QFileInfo(paths.first()).fileName();
        window->setWindowTitle(QStringLiteral("Panero Test Tool — %1").arg(first));
        auto *layout = new QVBoxLayout(window);
        auto *label = new QLabel(window);
        label->setObjectName(QStringLiteral("paneroTestToolFiles"));
        label->setText(QStringLiteral("files: %1\nposition: %2").arg(paths.join(QLatin1Char('\n')), position));
        layout->addWidget(label);
        window->resize(480, 240);
        // Esc closes it (window tests run without a window manager)
        auto *close = new QShortcut(QKeySequence(Qt::Key_Escape), window);
        connect(close, &QShortcut::activated, window, &QWidget::close);
        ++m_windows;
        connect(window, &QObject::destroyed, this, [this]() {
            if (--m_windows == 0)
                Q_EMIT idle();
        });
        PaneroToolIdentity::show(window, QStringLiteral("test"));
        return true;
    }

    int windowCount() const override
    {
        return m_windows;
    }

    void setHost(PaneroToolHost *host) override
    {
        m_host = host;
        setProperty("hasHost", host != nullptr);
    }

Q_SIGNALS:
    void idle();

private:
    int m_windows = 0;
    PaneroToolHost *m_host = nullptr;
};

#include "panerotesttool.moc"
