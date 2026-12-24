/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFILECHOOSER_H
#define PANEROFILECHOOSER_H

#include <QMap>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <functional>

class KUrlNavigator;
class PaneroChooserPlaces;
class PaneroFolderList;
class PaneroFolderTiles;
class PaneroModeBar;
class QAbstractItemView;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMainWindow;
class QMenu;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeView;

/**
 * Panero's file chooser (TOOLS-SPEC §1.5): not the system's dialog but a
 * panel in the tool's own window, as a mode. The mode bar (title · Cancel ·
 * Open) replaces the tool's bars. It looks and works like Panero's main window
 * (D-069): the sidebar's places on the left (Pinned, Recent, Cloud, Devices,
 * the folder tree), the panels' path bar above the files (click a folder of the
 * path, or type a path with Ctrl+L), the panels' columns, Back, Forward, Up,
 * New Folder (F7) and hidden files (Ctrl+H). The files show as the panels' Details or
 * Thumbnails (Alt+Shift+D, Alt+Shift+T, Ctrl and the wheel), with Quick View beside them
 * when it is on (Ctrl+Q); all of this is kept for the next dialog. Only files of the
 * wanted kind are listed. A tool opens it with choose() and gets the chosen paths (none when
 * cancelled).
 *
 * Other programs' Open and Save dialogs (FM-8, `panero-portal`) use it too:
 * Save asks for a name, a choice of filters ("Images", "All Files") shows as a
 * list beside the name, and so do the choices a program adds (an encoding).
 *
 * Nothing here waits for a disk in the GUI thread: folders are read and paths
 * are looked at in workers (PaneroFolderList), so a slow drive never freezes the
 * program's dialog. Cloud drives are connected by the running Panero
 * (PaneroPlacesSource).
 */
class PaneroFileChooser : public QWidget
{
    Q_OBJECT
public:
    enum class Kind {
        Files, ///< one or more files of the kind
        Folder, ///< a folder (Save In)
        Save, ///< a new or existing file's name in a folder (other programs' Save dialog)
    };
    struct Filter {
        QString name; ///< "Images"
        QStringList patterns; ///< "*.png", "*.jpg"; none: every file
    };
    /// Something the program adds to its dialog ("Encoding"): one of @p options, or
    /// without options a check box ("true" or "false").
    struct Choice {
        QString id;
        QString label;
        QList<QPair<QString, QString>> options; ///< id, label
        QString value; ///< at the start
    };
    struct Request {
        Kind kind = Kind::Files;
        QString title; ///< "Open a PDF", "Insert Pages From"
        /// The window is there for the chooser alone (other programs' dialogs): its title bar
        /// has the title, and Cancel and the main button are at the bottom, as in a pop-up.
        bool ownWindow = false;
        QString action; ///< the accent button: "Open", "Insert", "Choose"
        QStringList nameFilters; ///< "*.pdf"
        bool multiple = false;
        bool writes = false; ///< Kind::Folder: files are saved into the folder chosen
        QString startFolder; ///< empty: the folder used last, or Documents
        QString settingsGroup; ///< the tool's settings group, for the folders used last
        QList<Filter> filters; ///< a choice of kinds of file (in place of nameFilters)
        int filter = 0; ///< the filter chosen at the start
        QString name; ///< Save: the name proposed
        QList<Choice> choices;
    };
    struct Result {
        QStringList paths; ///< none when cancelled
        int filter = -1; ///< the filter chosen last (with Request::filters)
        QMap<QString, QString> choices; ///< the value of each of Request::choices
    };

    /// Covers @p window's content; @p done gets the chosen paths, or none when cancelled.
    static void choose(QMainWindow *window, const Request &request, const std::function<void(const QStringList &)> &done);
    /// The same, with the filter chosen.
    static void choose(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done);
    /// A chooser is open in @p window (its keys belong to the chooser).
    static bool isOpen(const QWidget *window);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    PaneroFileChooser(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done);
    ~PaneroFileChooser() override;
    QWidget *buildPathRow();
    QWidget *buildBottomRow();
    void connectParts();
    /// Shows @p folder, with @p select as the current file; a cloud drive that is not
    /// connected is connected first.
    void go(const QString &folder, const QString &select = QString());
    void showFolder(const QString &folder, const QString &select);
    void step(int direction); ///< Back (-1), Forward (1)
    void up();
    void openPlace(const QString &id, const QString &label);
    void cancelOpening();
    void listed();
    void listingFailed(const QString &message);
    /// The folder shown was removed: the next one above that is still there.
    void leaveGoneFolder();
    void editPath(const QString &text = QString());
    void typed(const QString &text);
    void clearPathNote();
    void newFolder();
    void setShowHidden(bool show);
    void activated();
    void accept();
    void acceptName(const QString &name);
    /// A name that is taken as it is: the one proposed, a file of the list.
    void setName(const QString &name);
    void finish(const QStringList &paths);
    void updateState();
    void setNote(const QString &text);
    void applyFilter();
    void setThumbnails(bool on);
    void zoom(int direction);
    void fillSortMenu(QMenu *menu);
    void setQuickView(bool on);
    void showInQuickView(); ///< the file the cursor is on
    /// Alt and an underlined letter in the bottom row.
    bool pressMnemonic(int key);
    void keepSelection();
    void restoreSelection();
    /// A line in the middle of the list: loading, an empty folder, a problem.
    void say(const QString &text, const QString &button = QString());
    void placeMessage();
    QStringList currentPatterns() const;
    bool confirmReplace(const QString &path);
    QStringList selectedNames(bool files) const;
    void trace(const QString &text) const;
    void traceGeometry() const;

    QPointer<QMainWindow> m_window;
    Request m_request;
    std::function<void(const Result &)> m_done;
    PaneroModeBar *m_bar = nullptr; ///< not in a window of its own
    QAction *m_cancel = nullptr;
    QList<QWidget *> m_hiddenBars;
    QAction *m_accept = nullptr;
    QSplitter *m_split = nullptr;
    PaneroChooserPlaces *m_places = nullptr;
    QToolButton *m_back = nullptr;
    QToolButton *m_forward = nullptr;
    QToolButton *m_up = nullptr;
    QToolButton *m_newFolder = nullptr;
    QToolButton *m_hidden = nullptr;
    KUrlNavigator *m_path = nullptr;
    QStackedWidget *m_views = nullptr;
    QTreeView *m_list = nullptr; ///< Details
    PaneroFolderTiles *m_tiles = nullptr; ///< Thumbnails: the same model and selection
    QAbstractItemView *m_view = nullptr; ///< the one that shows
    QToolButton *m_detailsButton = nullptr;
    QToolButton *m_thumbnailsButton = nullptr;
    QToolButton *m_sort = nullptr; ///< with the thumbnails, which have no column headers
    QToolButton *m_quickView = nullptr;
    QWidget *m_pane = nullptr; ///< Quick View (PaneroChooserPreview), made when it is first on
    QTimer *m_follow = nullptr; ///< it follows the cursor after a pause
    QWidget *m_bottom = nullptr;
    PaneroFolderList *m_files = nullptr;
    QWidget *m_message = nullptr;
    QLabel *m_messageText = nullptr;
    QPushButton *m_messageButton = nullptr;
    QLineEdit *m_name = nullptr; ///< Save
    bool m_nameTyped = false; ///< only a name the user typed may be a path
    QLabel *m_pathNote = nullptr; ///< why the path typed cannot be shown
    QLabel *m_note = nullptr; ///< why it is not possible here, or what is not shown
    QComboBox *m_filterBox = nullptr; ///< with Request::filters
    QMap<QString, QWidget *> m_choices;
    QString m_folder;
    QStringList m_history;
    int m_historyAt = -1;
    bool m_stepping = false; ///< Back and Forward do not add to the history
    QString m_opening; ///< the drive or phone being opened
    QStringList m_keptNames; ///< the selection while the list is read again
    QString m_keptCurrent;
    int m_keptScroll = 0;
    QString m_select; ///< the current file once the folder is listed
    int m_question = 0; ///< answers to earlier questions about a path do not count
    bool m_finished = false;
};

#endif // PANEROFILECHOOSER_H
