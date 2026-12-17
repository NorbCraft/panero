/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero PDF as a tool plugin (D-055, Phase 26): loaded the first time Panero
// opens a PDF in it (F3, "Open in PDF", `panero --tool pdf`).

#include "paneropdfcombine.h"
#include "paneropdfpreview.h"
#include "paneropdfwindow.h"

#include "../Tools/panerotoolidentity.h"
#include "../Tools/panerotoolplugin.h"

#include <QFileInfo>
#include <QObject>
#include <QPointer>
#include <QUrl>

class PaneroPdfTool : public QObject, public PaneroToolPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PaneroToolPlugin_iid)
    Q_INTERFACES(PaneroToolPlugin)
public:
    /// One window per file; a file already open is brought forward at @p position:
    /// a page (from 1), "print" for Print mode (the file manager's Print…) or
    /// "pages" for the Pages mode (its Extract Pages…).
    bool open(const QStringList &paths, const QString &position) override
    {
        bool ok = false;
        const int page = position.toInt(&ok) - 1;
        const bool print = position == QLatin1String("print");
        const bool pages = position == QLatin1String("pages");
        if (position == QLatin1String("combine")) {
            // Combine into One PDF… (FM-1): no window of its own; the Save popup in Panero's
            QStringList files;
            for (const QString &path : paths)
                files << QFileInfo(QUrl(path).isLocalFile() ? QUrl(path).toLocalFile() : path).absoluteFilePath();
            PaneroPdfCombine::combine(files, m_host);
            return files.size() > 1;
        }
        if (paths.isEmpty()) {
            show(new PaneroPdfWindow);
            return true;
        }
        for (const QString &path : paths) {
            const QString absolute = QFileInfo(path).absoluteFilePath();
            PaneroPdfWindow *window = nullptr;
            for (const QPointer<PaneroPdfWindow> &open : qAsConst(m_windows)) {
                if (open && open->path() == absolute)
                    window = open;
            }
            if (window) {
                if (ok)
                    window->goToPage(page);
                window->show();
                window->raise();
                window->activateWindow();
                if (print)
                    window->beginPrint();
                if (pages)
                    window->beginPages();
                continue;
            }
            window = new PaneroPdfWindow;
            if (pages)
                window->openInPages(absolute);
            else
                window->openFile(absolute, ok ? page : -1, print);
            show(window);
        }
        return true;
    }

    const PaneroPageRenderer *pageRenderer() const override
    {
        return &m_renderer;
    }

    void setHost(PaneroToolHost *host) override
    {
        m_host = host;
        PaneroPdfWindow::setHost(host);
        // a window's "Open" after Extract: the new file in a window of its own
        PaneroPdfWindow::setOpener([this](const QString &path) {
            open({path}, QString());
        });
    }

    int windowCount() const override
    {
        int count = 0;
        for (const QPointer<PaneroPdfWindow> &window : m_windows)
            count += window ? 1 : 0;
        // a combine (no window of its own) keeps a Panero started for the tool alive
        count += PaneroPdfCombine::running();
        return count;
    }

Q_SIGNALS:
    void idle();

private:
    void show(PaneroPdfWindow *window)
    {
        m_windows.append(window);
        // a widget's destroyed() comes before its QPointers are cleared: drop it by address
        connect(window, &QObject::destroyed, this, [this, window]() {
            for (int i = m_windows.size() - 1; i >= 0; --i) {
                if (!m_windows.at(i) || m_windows.at(i).data() == window)
                    m_windows.removeAt(i);
            }
            if (m_windows.isEmpty())
                Q_EMIT idle();
        });
        PaneroToolIdentity::show(window, QStringLiteral("pdf"));
    }

    QList<QPointer<PaneroPdfWindow>> m_windows;
    PaneroToolHost *m_host = nullptr;
    PaneroPdfPreview::Renderer m_renderer; ///< Quick View's PDF pages
};

#include "paneropdftool.moc"
