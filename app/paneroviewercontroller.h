/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERCONTROLLER_H
#define PANEROVIEWERCONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QUrl>

class KrJob;
class ListPanel;
class PaneroImageViewer;
class PaneroFileSession;

/**
 * Connects one image viewer window to the file manager: deleting photos,
 * marks, returning to the panel and Show in Panero. The panel (Enter,
 * double-click) and Open With (the D-Bus service) both open windows
 * through it, so these rules exist once.
 *
 * The controller lives as long as its window.
 */
class PaneroViewerController : public QObject
{
    Q_OBJECT

public:
    /// Opens a viewer for @p paths at @p start. With a @p source panel, marks
    /// follow that panel and closing the window returns its cursor to the
    /// last photo. Without one (Open With), the window offers Show in Panero
    /// and Undo of file operations.
    /// Opens a viewer window in front. @p activationToken is the launch's X11
    /// startup id or Wayland activation token when another process asked for
    /// the window (Open With while Panero runs, H8).
    static PaneroViewerController *open(const QStringList &paths, int start, ListPanel *source = nullptr,
                                        const QString &activationToken = QString());

    PaneroImageViewer *window() const { return m_window; }

    enum class Where {
        ActivePanel, ///< the active panel goes to the folder
        NewTab ///< a tab that shows the folder already, or a new one in the left panel
    };
    /// Shows @p path in Panero (its folder, the cursor on it, @p marks selected) and
    /// brings Panero's window forward.
    static void reveal(const QString &path, const QSet<QString> &marks, Where where = Where::ActivePanel);

Q_SIGNALS:
    void showInManager(const QString &path, const QSet<QString> &marks);
    /// A deletion started; the job may outlive the window.
    void jobStarted(KrJob *job);

private:
    PaneroViewerController(const QStringList &paths, int start, ListPanel *source);
    void connectPanel(ListPanel *source);
    void connectStandalone();
    void syncMarksFromPanel();
    void markInPanel(const QString &path, bool marked);
    void deletePhoto(const QString &path);
    /// The marked photos to the Trash in one job, so one Undo brings them back (PH-8).
    void deletePhotos(const QStringList &paths);
    void returnToPanel();

    PaneroFileSession *m_session = nullptr;
    PaneroImageViewer *m_window = nullptr;
    QPointer<ListPanel> m_source;
    QUrl m_folder;
};

#endif // PANEROVIEWERCONTROLLER_H
