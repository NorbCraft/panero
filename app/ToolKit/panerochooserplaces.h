/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCHOOSERPLACES_H
#define PANEROCHOOSERPLACES_H

#include <QList>
#include <QStringList>
#include <QWidget>

#include <functional>

class PaneroFolderTree;
class PaneroPlacesSource;
struct PaneroPlace;
class QListWidget;
class QListWidgetItem;
class QSplitter;

/**
 * The left side of Panero's file chooser: the same places as the main window's
 * sidebar, in the same order and look. Pinned folders, Recent (first the folders the
 * chooser was used in), Cloud drives, Devices (disks, USB sticks, phones) and the
 * folder tree. A cloud drive that is not connected, a disk that is not mounted and a
 * phone are opened by the program (PaneroPlacesSource) when they are clicked.
 */
class PaneroChooserPlaces : public QWidget
{
    Q_OBJECT
public:
    /// @p folders: the folders to list first in Recent. @p fileShown: a recent file is
    /// listed when it returns true (null: no files, only folders).
    PaneroChooserPlaces(const QStringList &folders, const std::function<bool(const QString &)> &fileShown, QWidget *parent);

    void setCurrentFolder(const QString &path);
    void setShowHidden(bool show);
    /// Another filter: which recent files are offered.
    void refreshRecent();
    /// The drive or phone being opened (its row says so); empty when done.
    void setOpening(const QString &id);

    /// The sections' heights the user made, to keep them for the next time; empty: none.
    QList<int> sectionSizes() const;
    void setSectionSizes(const QList<int> &sizes);
    /// For the window tests: each list's rows with their place on the screen.
    QString traceRows() const;

signals:
    void folderChosen(const QString &path);
    /// A recent file: it is shown in its folder.
    void fileChosen(const QString &path);
    /// A drive or phone that has to be opened first.
    void openRequested(const QString &id, const QString &label);

private:
    QListWidget *addSection(const QString &title, const QString &name, int iconSize);
    void fillPinned();
    void fill(QListWidget *list, const QList<PaneroPlace> &places);
    void refresh();
    void clicked(QListWidgetItem *item);
    void highlight();
    void trace(const QString &section, const QListWidget *list) const;

    QStringList m_folders;
    std::function<bool(const QString &)> m_fileShown;
    QSplitter *m_splitter;
    QListWidget *m_pinned = nullptr;
    QListWidget *m_recent = nullptr;
    QListWidget *m_cloud = nullptr;
    QListWidget *m_devices = nullptr;
    PaneroFolderTree *m_tree = nullptr;
    QString m_current;
    QString m_opening;
    QList<int> m_keptSizes;
};

#endif // PANEROCHOOSERPLACES_H
