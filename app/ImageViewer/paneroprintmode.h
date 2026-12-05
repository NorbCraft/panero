/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTMODE_H
#define PANEROPRINTMODE_H

#include "../Print/paneroprintlayout.h"

#include <QAtomicInt>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

class PaneroChip;
class PaneroHeaderButton;
class PaneroPrintCropView;
class PaneroPrintNotice;
class PaneroPrintSheetView;
class PaneroSegmented;
class PaneroSlider;
class QAction;
class QCheckBox;
class QComboBox;
class QDockWidget;
class QDoubleSpinBox;
class QLabel;
class QMainWindow;
class QProgressBar;
class QSpinBox;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QWidget;

/**
 * Print mode of the image viewer (D-052, dev/PRINT-PLAN.md §8): a header
 * with Close, the tabs Crop and Sheet and the main button (Print…, Save
 * PDF…, Export…); the Crop tab shows the current photo large behind the
 * frame of its print size, the Sheet tab the paper with the photos; the
 * panel on the right has the size, frame and copies (Crop) or the printer,
 * paper and arrangement (Sheet). The viewer's strip chooses the photos.
 *
 * Sizes are exact and never changed silently; Panero adds no margin of its
 * own. The originals are only read; the print setup lives as long as the
 * viewer window.
 */
class PaneroPrintMode : public QObject
{
    Q_OBJECT

public:
    enum class Tab { Crop, Sheet };

    /// Adds its header bar and panel to @p window (hidden); page() goes
    /// into the window's central area.
    explicit PaneroPrintMode(QMainWindow *window);
    ~PaneroPrintMode() override;

    QWidget *page() const;
    QToolBar *bar() const
    {
        return m_bar;
    }
    QDockWidget *dock() const
    {
        return m_dock;
    }

    /// Shows the mode with @p include in the print (more can be added) and
    /// @p current shown in the Crop tab.
    void begin(const QStringList &include, const QString &current);
    void end();
    bool active() const
    {
        return m_active;
    }
    /// Printing or saving runs; the window must not close.
    bool busy() const
    {
        return m_busy;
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
    void selectTab(Tab tab);
    /// Ctrl+P while printing: the main button.
    void go();

Q_SIGNALS:
    /// Close or Esc.
    void leaveRequested();
    /// The photos in the print or their copies changed (the strip follows).
    void includedChanged();
    /// The viewer should show @p path (a photo chosen on the sheet).
    void photoRequested(const QString &path);

private:
    struct Target {
        QString printer; ///< empty for PDF and images
        bool pdf = false;
        bool images = false;
    };

    void buildBar(QMainWindow *window);
    QWidget *buildCropPanel();
    QWidget *buildSheetPanel();
    void loadSettings();
    void saveSettings();
    void loadPrinters();

    PaneroPrintItem *currentItem();
    int itemFor(const QString &path) const;
    void requestPreview(const QString &path, bool large);
    void showCurrent();

    void chooseSize(const QString &key);
    void applyCustomSize();
    void useForAll();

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
    void refreshCropPanel();
    void refreshSheetPanel();
    void refreshStatus();

    void runOutput(const QString &what, const std::function<QString(const std::function<bool(int, int)> &)> &work,
                   const std::function<void()> &done);
    void setBusy(bool busy);
    void showResult(const QString &text, const QString &openPath);
    void showProblem(const QString &text);
    void printTestSheet();
    void trace(const QString &what) const;
    void traceGeometry() const;

    QMainWindow *m_window;
    PaneroPrintLayout m_layout;
    bool m_active = false;
    bool m_busy = false;
    bool m_updating = false;
    QAtomicInt m_cancel;
    QString m_currentPath;
    /// Small previews for the sheet (per item) and a large one for the crop.
    QHash<QString, QImage> m_small;
    QHash<QString, QImage> m_large;
    QHash<QString, QSize> m_pixels; ///< full size as printed, of every photo read
    QStringList m_largeOrder;
    QSet<QString> m_loading;
    QString m_defaultSize = QStringLiteral("10x15");
    QString m_rememberedTarget;
    QString m_rememberedPaper;
    bool m_printersLoaded = false;
    QVector<PaneroPrintPaper> m_papers;
    QHash<QString, QVector<PaneroPrintPaper>> m_printerPapers;
    QString m_paperKey;

    QToolBar *m_bar = nullptr;
    PaneroSegmented *m_tabs = nullptr;
    QAction *m_goAction = nullptr;
    PaneroHeaderButton *m_goButton = nullptr;
    QDockWidget *m_dock = nullptr;
    QStackedWidget *m_panels = nullptr;
    QStackedWidget *m_views = nullptr;
    PaneroPrintCropView *m_crop = nullptr;
    PaneroPrintSheetView *m_sheet = nullptr;
    QToolButton *m_previousSheet = nullptr;
    QToolButton *m_nextSheet = nullptr;
    QLabel *m_sheetLabel = nullptr;

    // Crop panel
    QWidget *m_cropControls = nullptr;
    QLabel *m_cropEmpty = nullptr;
    QList<PaneroChip *> m_sizeChips;
    QStringList m_sizeKeys;
    QLabel *m_sizeDetail = nullptr;
    QWidget *m_customRow = nullptr;
    QDoubleSpinBox *m_customWidth = nullptr;
    QDoubleSpinBox *m_customHeight = nullptr;
    QComboBox *m_unit = nullptr;
    PaneroSegmented *m_orientation = nullptr;
    PaneroSegmented *m_fit = nullptr;
    PaneroSlider *m_zoom = nullptr;
    QSpinBox *m_copies = nullptr;
    QLabel *m_quality = nullptr;
    QToolButton *m_forAll = nullptr;
    QToolButton *m_remove = nullptr;

    // Sheet panel
    QComboBox *m_target = nullptr;
    QWidget *m_imagesBox = nullptr;
    PaneroSegmented *m_imagesMode = nullptr;
    QWidget *m_paperBox = nullptr;
    QList<PaneroChip *> m_paperChips;
    QList<QSizeF> m_paperChipSizes;
    PaneroChip *m_morePapers = nullptr;
    PaneroSegmented *m_paperOrientation = nullptr;
    QCheckBox *m_borderless = nullptr;
    QLabel *m_paperNote = nullptr;
    QWidget *m_arrangeBox = nullptr;
    QDoubleSpinBox *m_gap = nullptr;
    QCheckBox *m_guides = nullptr;
    QToolButton *m_arrange = nullptr;
    QToolButton *m_test = nullptr;

    // Under both panels
    PaneroPrintNotice *m_notice = nullptr;
    QLabel *m_status = nullptr;
    QProgressBar *m_progress = nullptr;
    QToolButton *m_cancelButton = nullptr;
};

#endif
