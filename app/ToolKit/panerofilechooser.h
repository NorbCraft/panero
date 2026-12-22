/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFILECHOOSER_H
#define PANEROFILECHOOSER_H

#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <functional>

class PaneroModeBar;
class QComboBox;
class QFileSystemModel;
class QLabel;
class QLineEdit;
class QListWidget;
class QMainWindow;
class QToolButton;
class QTreeView;

/**
 * Panero's file chooser (TOOLS-SPEC §1.5): not the system's dialog but a
 * panel in the tool's own window, as a mode. The mode bar (Cancel · title ·
 * Open) replaces the tool's bars; the places (Home, Documents, Downloads,
 * the file's folder, the folders used last, drives) are on the left and
 * the folder's files, only those of the wanted kind, on the right. Ctrl+L
 * takes a typed path. A tool opens it with choose() and gets the chosen
 * paths (none when cancelled).
 *
 * Other programs' Open and Save dialogs (FM-8, `panero-portal`) use it too:
 * Save asks for a name, and a choice of filters ("Images", "All Files")
 * shows as a list beside the name.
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
    struct Request {
        Kind kind = Kind::Files;
        QString title; ///< "Open a PDF", "Insert Pages From"
        QString action; ///< the accent button: "Open", "Insert", "Choose"
        QStringList nameFilters; ///< "*.pdf"
        bool multiple = false;
        QString startFolder; ///< empty: the folder used last, or Documents
        QString settingsGroup; ///< the tool's settings group, for the folders used last
        QList<Filter> filters; ///< a choice of kinds of file (in place of nameFilters)
        int filter = 0; ///< the filter chosen at the start
        QString name; ///< Save: the name proposed
    };
    struct Result {
        QStringList paths; ///< none when cancelled
        int filter = -1; ///< the filter chosen last (with Request::filters)
    };

    /// Covers @p window's content; @p done gets the chosen paths, or none when cancelled.
    static void choose(QMainWindow *window, const Request &request, const std::function<void(const QStringList &)> &done);
    /// The same, with the filter chosen.
    static void choose(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done);
    /// A chooser is open in @p window (its keys belong to the chooser).
    static bool isOpen(const QWidget *window);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    PaneroFileChooser(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done);
    ~PaneroFileChooser() override;
    void fillPlaces();
    void go(const QString &folder);
    void activated();
    void accept();
    void finish(const QStringList &paths);
    void updateState();
    void applyFilter();
    QStringList currentPatterns() const;
    bool confirmReplace(const QString &path);
    QStringList selectedPaths() const;
    void trace(const QString &text) const;

    QPointer<QMainWindow> m_window;
    Request m_request;
    std::function<void(const Result &)> m_done;
    PaneroModeBar *m_bar = nullptr;
    QList<QWidget *> m_hiddenBars;
    QAction *m_accept = nullptr;
    QListWidget *m_places = nullptr;
    QToolButton *m_up = nullptr;
    QLabel *m_folderLabel = nullptr;
    QLineEdit *m_location = nullptr;
    QTreeView *m_list = nullptr;
    QFileSystemModel *m_model = nullptr;
    QLineEdit *m_name = nullptr; ///< Save
    QComboBox *m_filterBox = nullptr; ///< with Request::filters
    QString m_folder;
    bool m_finished = false;
};

#endif // PANEROFILECHOOSER_H
