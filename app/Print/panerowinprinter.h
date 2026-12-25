/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWINPRINTER_H
#define PANEROWINPRINTER_H

#include <QByteArray>
#include <QImage>
#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

class QWidget;

/**
 * The printers of Windows, for Panero's own print pages (D-077 W8). There is no CUPS that
 * takes a PDF there: Panero draws every page as a picture in the printer's resolution and
 * asks the driver only for its papers and its own settings. Windows' printing is used
 * directly and not through QPrinter, which neither gives the driver's settings away nor
 * says why a printer did not take the pages.
 */
namespace PaneroWinPrinter
{
struct Paper {
    int id = 0; ///< Windows' or the driver's number of it (DEVMODE's dmPaperSize)
    QString name;
    QSizeF mm; ///< as it lies upright in the printer
    QMarginsF margins; ///< mm the printer cannot print, when they were asked for
};

struct Printer {
    QString name;
    bool twoSided = false;
    QVector<Paper> papers;
    int defaultPaper = 0;
};

/// The printer's papers and what it can do; with @p margins each paper's edges, too. Asks
/// the driver, which may ask the network: call from a worker.
Printer read(const QString &name, bool margins);

/// All settings of a printer as its driver keeps them (a DEVMODE): what Panero's print page
/// shows (paper, copies, sides) and what only the driver knows (quality, kind of paper …).
class Settings
{
public:
    enum class Sides { One, LongEdge, ShortEdge };

    Settings() = default;
    /// How the user has set @p printer in Windows. Empty when the printer does not answer.
    static Settings of(const QString &printer);

    bool isEmpty() const { return m_mode.isEmpty(); }
    QString printer() const { return m_printer; }
    int paper() const;
    void setPaper(int id);
    int copies() const;
    void setCopies(int copies);
    Sides sides() const;
    void setSides(Sides sides);

    /// Shows the driver's own window for them. False when it was left without OK, or (with
    /// @p error set) could not be shown.
    bool ask(QWidget *window, QString *error = nullptr);

private:
    friend class Job;
    /// Lets the driver look at what was changed.
    void check();
    QString m_printer;
    QByteArray m_mode;
};

/**
 * One document for a printer; run on a worker. Everything is in millimetres from the corner
 * of the upright paper: what lies outside the area the printer reaches is cut off. When a
 * call fails, error() says why and nothing more is printed.
 */
class Job
{
public:
    /// @p pages: how many the document has, for a printer that makes no copies itself.
    Job(const Settings &settings, const QString &title, int pages);
    ~Job(); ///< a job that was not finished is taken back
    Job(const Job &) = delete;
    Job &operator=(const Job &) = delete;

    /// Copies Panero has to make itself: the document is sent as often.
    int repeats() const { return m_repeats; }
    QSizeF paperMm() const { return m_paper; }
    QRectF printableMm() const { return m_printable; }
    QMarginsF marginsMm() const;
    /// The resolution for the pictures: the printer's own, divided by a whole number so that
    /// it is @p most or less. Each pixel is then a square of printed dots.
    double dpi(double most) const;

    bool start();
    bool startPage();
    void draw(const QImage &image, const QRectF &mm);
    bool endPage();
    /// The printer has everything (it may still be printing).
    bool finish();
    void stop();

    QString error() const { return m_error; }
    /// Not an error: the user closed the window that asks for a file, or removed the job.
    bool wasCancelled() const { return m_cancelled; }

private:
    bool failed();
    void *m_dc = nullptr; ///< the HDC
    QString m_title;
    int m_repeats = 1;
    QSizeF m_paper;
    QRectF m_printable;
    double m_dpiX = 0;
    double m_dpiY = 0;
    int m_offsetX = 0; ///< dots from the paper's corner to the first one that can be printed
    int m_offsetY = 0;
    bool m_started = false;
    bool m_cancelled = false;
    QString m_error;
};
}

#endif // PANEROWINPRINTER_H
