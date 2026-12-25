/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTMODE_H
#define PANEROPRINTMODE_H

#include "../Print/paneroprintlayout.h"
#ifdef Q_OS_WIN
#include "../Print/panerowinprinter.h"
#endif
#include "panerosavepopup.h"

#include <QAtomicInt>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

class PaneroChip;
class PaneroCropTools;
class PaneroHeaderButton;
class PaneroImageCanvas;
class PaneroModeBar;
class PaneroPanelNotice;
class PaneroPrintSheetView;
class PaneroSegmented;
class QAction;
class QCheckBox;
class QComboBox;
class QDockWidget;
class QDoubleSpinBox;
class QEvent;
class QGridLayout;
class QLabel;
class QMainWindow;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QVBoxLayout;
class QWidget;

/**
 * Print and Photo Sheet, modes of the image viewer (D-053, dev/PRINT-PLAN.md).
 *
 * Print… prints the photo shown (or the marked ones), each on its own
 * paper, with one size, frame and number of copies for all. Photo Sheet…
 * arranges photos of any sizes on sheets (paper, or JPEG files for a
 * photo kiosk) and arranges them again whenever photos or sizes change.
 *
 * Both show the sheets in the middle and their settings in the panel on the
 * right; the viewer's strip adds photos (+) and shows which are in the print
 * (✓) and which the user cropped (green ✓). Crop… is Edit's Crop as a step
 * with Cancel and Done, only for the print; the photo itself is never
 * changed. Sizes are exact; Panero adds no margin of its own. The print
 * setup and the crops live as long as the viewer window.
 */
class PaneroPrintMode : public QObject
{
    Q_OBJECT

public:
    enum class Kind { Print, Sheet };

    /// Adds its header bars and panel to @p window (hidden); page() goes
    /// into the window's central area.
    explicit PaneroPrintMode(QMainWindow *window);
    ~PaneroPrintMode() override;

    QWidget *page() const;

    /// Shows the mode with @p include in the print (more can be added);
    /// @p current is the photo the viewer shows. Print starts again with
    /// @p include; Photo Sheet keeps the photos it had and adds them.
    /// @p pdf: Create PDF… (DOC-4): Print with "Save as PDF" chosen, one photo
    /// per page; the printer chosen before stays remembered for Print.
    void begin(Kind kind, const QStringList &include, const QString &current, bool pdf = false);
    void end();
    /// Shown again with the work left as it was (closing the window asks
    /// about it, D-054 C1).
    void resume();
    bool active() const
    {
        return m_active;
    }
    Kind kind() const
    {
        return m_kind;
    }
    /// Printing or saving runs; the window must not close.
    bool busy() const
    {
        return m_busy;
    }
    /// The crop step is open.
    bool cropping() const
    {
        return m_cropItem != 0;
    }
    void cancelWork();
    /// The viewer shows @p path now (strip, arrow keys).
    void showPhoto(const QString &path);
    /// Adds @p path to the print, or takes it out (the strip's badge).
    void toggle(const QString &path);
    void include(const QStringList &paths);
    bool isIncluded(const QString &path) const;
    QSet<QString> included() const;
    QHash<QString, int> copies() const;
    /// The photos the user cropped for the print (green badges).
    QSet<QString> cropped() const;
    /// Ctrl+P while printing: the main button.
    void go();
    /// Print work that would be lost on leaving (D-054 C1): in Photo Sheet a
    /// sheet with photos, in Print a change by the user; not after a save
    /// or print until the next change.
    bool unsaved() const;
    /// Asks before unsaved work is lost (the window closes): true to go on.
    /// Save… (only while the mode is shown) runs the output and calls
    /// @p afterSave once it succeeded; Cancel stays.
    bool confirmLeave(const std::function<void()> &afterSave);
    /// Opens the crop step for the photo shown (adds it to the print).
    void beginCrop();
    /// Done: keeps the crop. Cancel: the crop as it was before the step.
    void finishCrop();
    void cancelCrop();
    /// Keys the mode handles before the window's shortcuts (Enter in the
    /// crop step, C). Returns true when used.
    bool keyEvent(QEvent *event);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    /// Close or Esc.
    void leaveRequested();
    /// The photos in the print, their copies or crops changed (the strip follows).
    void includedChanged();
    /// The viewer should show @p path (a photo chosen on the sheet).
    void photoRequested(const QString &path);
    /// Show what was saved in Panero: @p path under the cursor, @p files selected.
    void showFilesRequested(const QString &path, const QSet<QString> &files);

private:
    struct Target {
        QString printer; ///< empty for PDF and images
        bool pdf = false;
        bool images = false; ///< each photo as a JPEG (Print)
        bool sheets = false; ///< each sheet as a JPEG (Photo Sheet)
    };

    /// Saves or prints; @p afterSave runs once that succeeded.
    void output(const std::function<void()> &afterSave);
    /// The PDF's margins into the layout (none for a printer); true when they changed.
    bool applyPdfMargins();
    /// Writes the PDF or the JPEG files to the places the Save popup gave.
    void saveFiles(const PaneroPrintLayout &layout, const PaneroSavePopup::Result &chosen, bool pdf, bool sheets, double ppi,
                   const std::function<void()> &succeeded);
    QString suggestedName() const;
    void markChanged();
    void moveSizeBox(bool toCrop);
    void buildBars(QMainWindow *window);
    QWidget *buildPanel();
    QWidget *buildCropPanel();
    void arrangeSections();
    void setPaperChips();
    void loadSettings();
    void saveSettings();
    /// Reads the printers on a worker, each time Print or Photo Sheet opens: one may have been added.
    void loadPrinters();
    void fillTargets();

    PaneroPrintItem *currentItem();
    /// The item the photo section shows: the current photo's, or in Print
    /// the first one.
    PaneroPrintItem *shownItem();
    int itemFor(const QString &path) const;
    void addItems(const QStringList &paths);
    void removeItem(int id);
    void remember(const PaneroPrintItem &item);
    void requestPreview(const QString &path, bool large);
    void refreshPreviews();

    void chooseSize(const QString &key);
    void applyCustomSize();
    void setSize(PaneroPrintItem &item, const QString &key, const QSizeF &customMm = QSizeF());
    void setFit(bool fit);
    void setCopies(int copies);

    Target target() const;
    void targetChanged();
    void setPapers(const QVector<PaneroPrintPaper> &papers, const QString &defaultKey);
    void choosePaper(const QString &key);
    PaneroPrintPaper selectedPaper() const;
    QString borderlessTwin(const PaneroPrintPaper &paper) const;
    /// Uses the Borderless paper when a photo should fill the paper (D-052 R5).
    void applyPaper();
    /// The layout changed: sizes, arrangement (unless moved by hand), views.
    void relayout();
    void refresh();
    void refreshPanel();
    void refreshStatus();

    void openCrop(int id);
    void closeCrop();
    void showCropImage();
    void updateCropFrame();
    void refreshCropPanel();

    void runOutput(const QString &what, const std::function<QString(const std::function<bool(int, int)> &)> &work,
                   const std::function<void()> &done);
    void setBusy(bool busy);
    void showResult(const QString &text, const QStringList &saved, bool openFile = false);
    void showProblem(const QString &text);
    /// Printing or saving did not work (@p stopped: the user stopped it).
    void showError(const QString &error, bool stopped = false);
    /// The photo at @p path cannot be read: it is not printed, and the notice names it.
    void leftOut(const QString &path, const QString &reason);
    void trace(const QString &what) const;
    void traceGeometry() const;

    QMainWindow *m_window;
    PaneroPrintLayout m_layout;
    Kind m_kind = Kind::Print;
    /// Started as Create PDF… (DOC-4): the title says so while the target is a PDF.
    bool m_pdfStart = false;
    /// DOC-4: the PDF's photos at 300 ppi (original) or 150 ppi (smaller, for e-mail).
    PaneroSegmented *m_pdfQuality = nullptr;
    PaneroSegmented *m_pdfMargins = nullptr; ///< Create PDF's margins: None, Small (C1)
    QWidget *m_pdfMarginsTitle = nullptr;
    static constexpr double pdfSmallMarginMm = 10;
    QWidget *m_pdfQualityBox = nullptr;
    bool m_begun = false;
    bool m_active = false;
    bool m_busy = false;
    bool m_updating = false;
    /// Print with one photo and nothing added by hand: the print follows the
    /// photo shown.
    bool m_follow = false;
    bool m_unsaved = false;
    QAtomicInt m_cancel;
    QString m_currentPath;
    /// Previews: small ones for the sheets (every photo), large ones for the crop.
    QHash<QString, QImage> m_small;
    QStringList m_leftOut; ///< the names of photos that could not be read
    QHash<QString, QImage> m_large;
    QHash<QString, QSize> m_pixels; ///< full size as printed, of every photo read
    QStringList m_largeOrder;
    QSet<QString> m_loading;
    /// What the sheet shows of each item, so it is cut again only on changes.
    QHash<int, QString> m_previewKeys;
    /// Photos taken out of the print (or left by switching the mode): their
    /// crop and settings come back when they are added again.
    QHash<QString, PaneroPrintItem> m_memory;

    // Settings of each kind
    QString m_printSize = QStringLiteral("page");
    QSizeF m_printCustomMm = QSizeF(100, 150);
    bool m_printFit = false;
    int m_printCopies = 1;
    QString m_sheetSize = QStringLiteral("10x15");
    QString m_rememberedTarget;
    QString m_rememberedPaper;
    bool m_printersLoading = false;
    QStringList m_printers; ///< "printer:NAME" data
    QStringList m_printerLabels;
    QVector<PaneroPrintPaper> m_papers;
    QHash<QString, QVector<PaneroPrintPaper>> m_printerPapers;
#ifdef Q_OS_WIN
    /// The driver's own window with its settings (D-077 W8); they are kept until Panero ends.
    void askPrinter();
    /// Copies set there are said in the panel: it has no field for them.
    void showPrinterCopies();
    QHash<QString, PaneroWinPrinter::Settings> m_printerSettings;
    QToolButton *m_printerButton = nullptr;
#endif
    QString m_paperKey;

    QStackedWidget *m_views = nullptr;
    PaneroPrintSheetView *m_sheet = nullptr;
    PaneroImageCanvas *m_cropCanvas = nullptr;

    PaneroModeBar *m_bar = nullptr;
    QLabel *m_title = nullptr;
    QAction *m_goAction = nullptr;
    PaneroHeaderButton *m_goButton = nullptr;
    PaneroModeBar *m_cropBar = nullptr;
    QLabel *m_cropTitle = nullptr;
    QToolButton *m_zoomOut = nullptr;
    QToolButton *m_zoomLabel = nullptr;
    QToolButton *m_zoomIn = nullptr;
    PaneroHeaderButton *m_doneButton = nullptr;

    QDockWidget *m_dock = nullptr;
    QStackedWidget *m_panels = nullptr;
    QVBoxLayout *m_sections = nullptr;

    // Print to / Save to
    QWidget *m_targetBox = nullptr;
    QLabel *m_targetTitle = nullptr;
    QComboBox *m_target = nullptr;
    QLabel *m_targetNote = nullptr;

    // Paper / Sheet
    QWidget *m_paperBox = nullptr;
    QLabel *m_paperTitle = nullptr;
    QGridLayout *m_paperGrid = nullptr;
    QList<PaneroChip *> m_paperChips;
    QList<QSizeF> m_paperChipSizes;
    PaneroChip *m_morePapers = nullptr;
    PaneroSegmented *m_paperOrientation = nullptr;
    QCheckBox *m_borderless = nullptr;
    QLabel *m_paperNote = nullptr;

    // Arrange (Photo Sheet)
    QWidget *m_arrangeBox = nullptr;
    QDoubleSpinBox *m_gap = nullptr;
    QCheckBox *m_guides = nullptr;
    QPushButton *m_arrange = nullptr;

    // The photo (Print: all photos; Photo Sheet: the selected one)
    QWidget *m_photoBox = nullptr;
    QLabel *m_photoTitle = nullptr;
    QLabel *m_photoName = nullptr;
    QWidget *m_photoControls = nullptr;
    QLabel *m_notOnSheet = nullptr;
    QPushButton *m_addButton = nullptr;
    QList<PaneroChip *> m_sizeChips;
    QStringList m_sizeKeys;
    QLabel *m_sizeDetail = nullptr;
    QWidget *m_sizeBox = nullptr; ///< chips, detail, Custom; borrowed by the crop step
    QVBoxLayout *m_photoLayout = nullptr;
    QWidget *m_customRow = nullptr;
    QLabel *m_customTimes = nullptr;
    QDoubleSpinBox *m_customWidth = nullptr;
    QDoubleSpinBox *m_customHeight = nullptr;
    QComboBox *m_unit = nullptr;
    PaneroSegmented *m_fit = nullptr;
    QPushButton *m_cropButton = nullptr;
    QLabel *m_cropState = nullptr;
    QSpinBox *m_copies = nullptr;
    QLabel *m_copiesLabel = nullptr;
    QLabel *m_quality = nullptr;
    QToolButton *m_remove = nullptr;
    QToolButton *m_sheetLink = nullptr;

    // The crop step
    int m_cropItem = 0;
    PaneroPrintItem m_cropBackup;
    /// The sizes before the crop step, which can change them (Cancel).
    struct SizeState {
        QString key;
        QSizeF mm;
        bool landscape;
    };
    QHash<int, SizeState> m_cropSizes;
    QString m_cropPrintSize;
    QString m_cropSheetSize;
    QSizeF m_cropPrintCustomMm;
    QVBoxLayout *m_cropLayout = nullptr;
    bool m_cropWasIncluded = true;
    QRectF m_straightenBase;
    bool m_straightening = false;
    QLabel *m_cropFrameInfo = nullptr;
    PaneroSegmented *m_cropOrientation = nullptr;
    PaneroCropTools *m_cropTools = nullptr;
    QLabel *m_cropQuality = nullptr;
    QLabel *m_cropNote = nullptr;

    // Under the panel
    PaneroPanelNotice *m_notice = nullptr;
    QLabel *m_status = nullptr;
    QProgressBar *m_progress = nullptr;
    QToolButton *m_cancelButton = nullptr;
};

#endif
