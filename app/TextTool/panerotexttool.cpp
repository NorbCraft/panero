/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero Text as a tool plugin (Phase 31, TOOLS-SPEC §8.1): loaded the first time Panero
// opens a text file in it (F3 and F4 on any file no other tool shows, Quick View's "Open in Text",
// `panero --tool text`).

#include "panerotextdocument.h"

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

class PaneroTextTool : public QObject, public PaneroToolPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PaneroToolPlugin_iid)
    Q_INTERFACES(PaneroToolPlugin)
public:
    PaneroTextTool()
    {
        PaneroTextDocument::prepareEditor();
        // several files are tabs of a window (X1, as in Panero PDF, D-066)
        PaneroTabbedWindow::Kind kind;
        kind.id = QStringLiteral("text");
        kind.closeHeading = [](int count) {
            return i18np("Close %1 text file?", "Close %1 text files?", count);
        };
        kind.closeText = [](int) {
            return i18n("A file with changes that are not saved asks first.");
        };
        kind.make = [this]() {
            return newWindow();
        };
        kind.show = [](PaneroTabbedWindow *window) {
            PaneroToolIdentity::show(window, QStringLiteral("text"));
        };
        PaneroTabbedWindow::registerKind(kind);
    }

    /// A file already open is shown in its tab, at @p position: a line (from 1; Quick
    /// View's "Open in Text" continues at the line it showed), "bytes" or "text" (as that,
    /// whatever the file is). Another file comes into
    /// the text window used last, as a tab (into its tab without a file, if it shows
    /// one); without a window, into a new one.
    bool open(const QStringList &paths, const QString &position) override
    {
        const int line = position.toInt();
        using As = PaneroTextDocument::As;
        const As as = position == QLatin1String("bytes") ? As::Bytes : position == QLatin1String("text") ? As::Text : As::Suitable;
        if (paths.isEmpty()) {
            PaneroTabbedWindow *window = newWindow();
            window->addDocument(new PaneroTextDocument);
            PaneroToolIdentity::show(window, QStringLiteral("text"));
            return true;
        }
        for (const QString &given : paths) {
            const QString absolute = PaneroTextDocument::resolvedPath(QUrl(given).isLocalFile() ? QUrl(given).toLocalFile() : given);
            if (PaneroTextDocument *document = documentShowing(absolute)) {
                PaneroTabbedWindow *window = PaneroTabbedWindow::windowOf(document);
                if (window)
                    window->setCurrentDocument(document);
                if (line > 0)
                    document->goToLine(line);
                bringForward(window);
                continue;
            }
            const QList<PaneroTabbedWindow *> windows = PaneroTabbedWindow::windows(QStringLiteral("text"));
            PaneroTabbedWindow *window = windows.value(0);
            auto *document = window ? qobject_cast<PaneroTextDocument *>(window->currentDocument()) : nullptr;
            if (!document || !document->isBlank()) {
                document = new PaneroTextDocument;
                if (!window)
                    window = newWindow();
                window->addDocument(document);
            }
            document->openFile(absolute, line, as);
            if (window->isVisible())
                bringForward(window);
            else
                PaneroToolIdentity::show(window, QStringLiteral("text"));
        }
        return true;
    }

    void setHost(PaneroToolHost *host) override
    {
        PaneroTextDocument::setHost(host);
        // a document's Open… and the start page: the file in a tab (or the tab that has it)
        PaneroTextDocument::setOpener([this](const QString &path) {
            open({path}, QString());
        });
    }

    int windowCount() const override
    {
        int count = 0;
        for (const QPointer<PaneroTabbedWindow> &window : m_windows)
            count += window ? 1 : 0;
        return count;
    }

Q_SIGNALS:
    void idle();

private:
    PaneroTabbedWindow *newWindow()
    {
        auto *window = new PaneroTabbedWindow(QStringLiteral("text"));
        window->setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.norbcraft.panero.text")));
        window->setWindowTitle(i18n("Panero Text"));
        window->resize(1100, 800);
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
        return window;
    }

    PaneroTextDocument *documentShowing(const QString &path) const
    {
        for (const QPointer<PaneroTabbedWindow> &window : m_windows) {
            if (!window)
                continue;
            for (QWidget *widget : window->documents()) {
                auto *document = qobject_cast<PaneroTextDocument *>(widget);
                if (document && document->location() == path)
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
};

#include "panerotexttool.moc"
