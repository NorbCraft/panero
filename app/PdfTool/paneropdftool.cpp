/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero PDF as a tool plugin (D-055, Phase 26): loaded the first time Panero
// opens a PDF in it (F3, "Open in PDF", `panero --tool pdf`).

#include "paneropdfcombine.h"
#include "paneropdfpreview.h"
#include "paneropdfsend.h"
#include "paneropdfwindow.h"

#include "../ToolKit/panerotabbedwindow.h"
#include "../Tools/panerotoolidentity.h"
#include "../Tools/panerotoolplugin.h"
#include "../Tools/panerowindowfront.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QIcon>
#include <QObject>
#include <QPointer>
#include <QUrl>

class PaneroPdfTool : public QObject, public PaneroToolPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PaneroToolPlugin_iid)
    Q_INTERFACES(PaneroToolPlugin)
public:
    PaneroPdfTool()
    {
        // Several PDFs are tabs of a window (the owner's wish on 0.10.0~dev.1, D-066)
        PaneroTabbedWindow::Kind kind;
        kind.id = QStringLiteral("pdf");
        kind.closeHeading = [](int count) {
            return i18np("Close %1 PDF?", "Close %1 PDFs?", count);
        };
        kind.closeText = [](int) {
            return i18n("Each one opens again at the page where you left it.");
        };
        kind.make = [this]() {
            return newWindow();
        };
        kind.show = [](PaneroTabbedWindow *window) {
            PaneroToolIdentity::show(window, QStringLiteral("pdf"));
        };
        PaneroTabbedWindow::registerKind(kind);
        PaneroPdfSend::whenIdle([this]() {
            if (windowCount() == 0)
                Q_EMIT idle();
        });
    }
    ~PaneroPdfTool() override
    {
        PaneroPdfSend::whenIdle(nullptr);
    }

    /// A file already open is shown in its tab at @p position: a page (from 1),
    /// "print" for Print mode (the file manager's Print…) or "pages" for the Pages
    /// mode (its Extract Pages…). Another file comes into the
    /// PDF window used last, as a tab (into its tab without a file, if it shows one);
    /// without a PDF window, into a new one.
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
            PaneroTabbedWindow *window = newWindow();
            window->addDocument(new PaneroPdfWindow);
            PaneroToolIdentity::show(window, QStringLiteral("pdf"));
            return true;
        }
        for (const QString &path : paths) {
            const QString absolute = QFileInfo(path).absoluteFilePath();
            if (PaneroPdfWindow *document = documentShowing(absolute)) {
                PaneroTabbedWindow *window = PaneroTabbedWindow::windowOf(document);
                if (window)
                    window->setCurrentDocument(document);
                if (ok)
                    document->goToPage(page);
                bringForward(window);
                if (print)
                    document->beginPrint();
                if (pages)
                    document->beginPages();
                continue;
            }
            const QList<PaneroTabbedWindow *> windows = PaneroTabbedWindow::windows(QStringLiteral("pdf"));
            PaneroTabbedWindow *window = windows.value(0);
            PaneroPdfWindow *document = window ? qobject_cast<PaneroPdfWindow *>(window->currentDocument()) : nullptr;
            if (!document || !document->isBlank()) {
                document = new PaneroPdfWindow;
                if (!window)
                    window = newWindow();
                window->addDocument(document);
            }
            if (pages)
                document->openInPages(absolute);
            else
                document->openFile(absolute, ok ? page : -1, print);
            if (window->isVisible())
                bringForward(window);
            else
                PaneroToolIdentity::show(window, QStringLiteral("pdf"));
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
        // a document's Open… and "Open" after Extract: the file in a tab (or the tab that has it)
        PaneroPdfWindow::setOpener([this](const QString &path) {
            open({path}, QString());
        });
    }

    int windowCount() const override
    {
        int count = 0;
        for (const QPointer<PaneroTabbedWindow> &window : m_windows)
            count += window ? 1 : 0;
        // a combine (no window of its own) keeps a Panero started for the tool alive;
        // so does a print whose window was closed at once
        count += PaneroPdfCombine::running() + PaneroPdfSend::running();
        return count;
    }

Q_SIGNALS:
    void idle();

private:
    PaneroTabbedWindow *newWindow()
    {
        auto *window = new PaneroTabbedWindow(QStringLiteral("pdf"));
        window->setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.norbcraft.panero.pdf")));
        window->setWindowTitle(i18n("Panero PDF"));
        window->resize(1160, 820); // the header's commands fit (Pages and Fill & Sign are named buttons)
        m_windows.append(window);
        // a widget's destroyed() comes before its QPointers are cleared: drop it by address
        connect(window, &QObject::destroyed, this, [this, window]() {
            for (int i = m_windows.size() - 1; i >= 0; --i) {
                if (!m_windows.at(i) || m_windows.at(i).data() == window)
                    m_windows.removeAt(i);
            }
            if (windowCount() == 0)
                Q_EMIT idle();
        });
        return window;
    }

    PaneroPdfWindow *documentShowing(const QString &path) const
    {
        for (const QPointer<PaneroTabbedWindow> &window : m_windows) {
            if (!window)
                continue;
            for (QWidget *widget : window->documents()) {
                auto *document = qobject_cast<PaneroPdfWindow *>(widget);
                if (document && document->path() == path)
                    return document;
            }
        }
        return nullptr;
    }

    static void bringForward(QWidget *window)
    {
        if (!window)
            return;
        PaneroWindowFront::bring(window);
    }

    QList<QPointer<PaneroTabbedWindow>> m_windows;
    PaneroToolHost *m_host = nullptr;
    PaneroPdfPreview::Renderer m_renderer; ///< Quick View's PDF pages
};

#include "paneropdftool.moc"
