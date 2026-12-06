/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTSAVEDIALOG_H
#define PANEROPRINTSAVEDIALOG_H

#include <QDialog>
#include <QStringList>

class QComboBox;
class QLabel;
class QLineEdit;

/**
 * The Save popup of Print and Photo Sheet (D-054 S2): a name, filled in
 * and selected, and the folder (the photos' folder, Pictures, Desktop, the
 * folder used last, Other folder…). A line says which files are written;
 * several get numbers after the name. Existing files are replaced only
 * after asking. On slow drives (phones, cloud) Panero does not look at the
 * folder in the GUI thread (D-018): existing files there stay, and the new
 * ones get a free name.
 */
class PaneroPrintSaveDialog : public QDialog
{
    Q_OBJECT
public:
    struct Request {
        QString title; ///< "Save the Photo Sheet as JPEG"
        QString name; ///< suggested name, without the suffix
        QString suffix; ///< "jpg" or "pdf"
        int count = 1; ///< files written
        QString what; ///< "2 sheets", "1 PDF, 3 pages"
        QString photoFolder; ///< empty when it cannot be written
        QString startFolder; ///< chosen at first
    };

    PaneroPrintSaveDialog(QWidget *parent, const Request &request);

    /// The files to write, in order.
    QStringList files() const;
    /// Existing files are to be kept (a slow drive; see the class text).
    bool keepExisting() const
    {
        return m_keepExisting;
    }
    QString folder() const;

    /// The folder chosen last, from Panero's settings.
    static QString lastFolder();

    void accept() override;

private:
    void addFolder(const QString &path, const QString &label);
    void chooseOther();
    void refresh();
    QString cleanName() const;

    Request m_request;
    QLineEdit *m_name = nullptr;
    QComboBox *m_folder = nullptr;
    QLabel *m_files = nullptr;
    int m_lastIndex = 0;
    bool m_keepExisting = false;
};

#endif
