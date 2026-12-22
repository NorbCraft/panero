/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPRINTMODE_H
#define PANEROPDFPRINTMODE_H

#include "paneropdfprintjob.h"

#include <QObject>
#include <QPointer>
#include <QSizeF>
#include <QStringList>
#include <QVector>

class PaneroChip;
class PaneroModeBar;
class PaneroPanelNotice;
class PaneroSegmented;
class QAction;
class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QMainWindow;
class QProcess;
class QSpinBox;
class QTemporaryDir;
class QToolButton;
class QWidget;

/**
 * Print mode of Panero PDF (Phase 26, TOOLS-SPEC §2.1, D-057 P2): the PDF
 * itself is sent to the printer with CUPS' `lp`, so the printer lays out
 * the pages as they are. The mode bar (Close · title · Print…) replaces the
 * header; the panel on the right chooses the printer, the pages (all, the
 * page being read, a range), copies, both sides if the printer offers it,
 * the paper and the size (fit to the paper or actual size). The pages that
 * are not printed are faded in the view.
 *
 * A protected PDF is opened by qpdf with its password (given on qpdf's
 * standard input, never on a command line) into a private temporary copy,
 * which is sent and then deleted.
 */
class PaneroPdfPrintMode : public QObject
{
    Q_OBJECT
public:
    explicit PaneroPdfPrintMode(QMainWindow *window);
    ~PaneroPdfPrintMode() override;

    /// The panel for the right side of the reader.
    QWidget *panel() const { return m_panel; }
    PaneroModeBar *bar() const { return m_bar; }

    void begin(const QString &path, int pageCount, int currentPage, const QByteArray &password);
    void end();
    bool isActive() const { return m_active; }
    bool isBusy() const { return m_process != nullptr; }
    /// The page being read changed (1-based): "This Page" follows it.
    void setCurrentPage(int page);
    /// Starts printing (the mode bar's Print…; Ctrl+P while in the mode).
    void print();

Q_SIGNALS:
    void leaveRequested();
    /// The pages to fade (false) or keep (true), one per page.
    void printedPagesChanged(const QVector<bool> &printed);

private:
    struct Paper {
        QString key; ///< the printer's keyword, given to lp as media=
        QString label;
        QSizeF mm; ///< portrait
    };
    struct Printer {
        QString name;
        QString label;
        bool twoSided = false;
        QVector<Paper> papers;
        QString defaultPaper;
    };

    void buildBar(QMainWindow *window);
    void buildPanel();
    void loadPrinters();
    void fillPrinters();
    void printerChanged();
    void setPaperChips();
    void choosePaper(const QString &key);
    void refresh();
    PaneroPdfPrintJob::Options options() const;
    void send(const QString &file);
    void sent(int exitCode, const QString &output, const QString &errors);
    void showError(const QString &text);
    void trace(const QString &text) const;
    void traceGeometry();

    static QVector<Printer> readPrinters();
    static QVector<Printer> testPrinters(const QString &spec);

    QPointer<QMainWindow> m_window;
    PaneroModeBar *m_bar = nullptr;
    QLabel *m_title = nullptr;
    QAction *m_printAction = nullptr;
    QWidget *m_panel = nullptr;

    QComboBox *m_printer = nullptr;
    QLabel *m_printerNote = nullptr;
    PaneroSegmented *m_pages = nullptr;
    QLineEdit *m_range = nullptr;
    QLabel *m_rangeNote = nullptr;
    QSpinBox *m_copies = nullptr;
    QWidget *m_sidesBox = nullptr;
    PaneroSegmented *m_sides = nullptr;
    QCheckBox *m_shortEdge = nullptr;
    QWidget *m_paperBox = nullptr;
    QGridLayout *m_paperGrid = nullptr;
    QList<PaneroChip *> m_paperChips;
    PaneroChip *m_morePapers = nullptr;
    PaneroSegmented *m_size = nullptr;
    QLabel *m_summary = nullptr;
    PaneroPanelNotice *m_notice = nullptr;

    QVector<Printer> m_printers;
    bool m_printersLoaded = false;
    bool m_printersLoading = false;
    QString m_paperKey;
    QString m_rememberedPrinter;

    QString m_path;
    QByteArray m_password;
    int m_pageCount = 0;
    int m_currentPage = 1;
    bool m_active = false;
    bool m_updating = false;
    QProcess *m_process = nullptr;
    QTemporaryDir *m_copyFolder = nullptr; ///< the opened copy of a protected PDF while it is sent
    QString m_sendingTo;
    int m_sendingPages = 0;
    int m_sendingCopies = 1;
};

#endif // PANEROPDFPRINTMODE_H
