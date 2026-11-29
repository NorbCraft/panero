/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODESTINATIONDIALOG_H
#define PANERODESTINATIONDIALOG_H

#include <QDialog>
#include <QList>
#include <QUrl>

class KUrlRequester;
class QListWidget;
class QListWidgetItem;
class QPushButton;

/**
 * One-panel mode (D-024): F5/F6 have no other panel to copy or move to, so this
 * dialog asks for the folder: an editable path (with completion and a folder
 * browser) and a list of the pinned folders and the folders used recently.
 * A click puts a folder into the path, a double click (or Enter) takes it.
 */
class PaneroDestinationDialog : public QDialog
{
    Q_OBJECT
public:
    /**
     * @param text      "Copy photo.jpg to:"
     * @param move      move (button text "Move") or copy
     * @param current   the panel's folder (completion of partial paths; not offered)
     * @param recent    more folders to offer under "Recent" (e.g. the panel's history)
     * @return the folder, or an empty URL when cancelled. Remembers it as recent.
     */
    static QUrl getDestination(const QString &text, bool move, const QUrl &current, const QList<QUrl> &recent,
                               QWidget *parent);

    PaneroDestinationDialog(const QString &text, bool move, const QUrl &current, const QList<QUrl> &recent,
                            QWidget *parent = nullptr);

    QUrl selectedUrl() const;

    /// The folders chosen before (newest first), from "Panero" / "Recent Destinations".
    static QList<QUrl> recentDestinations();
    static void rememberDestination(const QUrl &url);

private:
    void addSection(const QString &title);
    void addFolder(const QUrl &url, const QString &label);
    void itemChosen(QListWidgetItem *item);
    void updateOk();

    KUrlRequester *m_url;
    QListWidget *m_list;
    QPushButton *m_ok;
    QUrl m_current;
    QList<QUrl> m_listed;
};

#endif // PANERODESTINATIONDIALOG_H
