/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTWINDOW_H
#define PANEROPRINTWINDOW_H

#include "paneroprintlayout.h"

#include <QAtomicInt>
#include <QHash>
#include <QIcon>
#include <QWidget>

#include <functional>

class PaneroPrintNotice;
class PaneroPrintSheetView;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QToolButton;

/// Print Photos (Phase 23, dev/PRINT-PLAN.md): photos at exact sizes on
/// sheets of paper, for a printer, a PDF or a photo service. The originals
/// are only read; the crop and sizes live in this window.
class PaneroPrintWindow : public QWidget
{
    Q_OBJECT

public:
    /// Opens a window with the photos among @p paths (others are left out).
    static PaneroPrintWindow *open(const QStringList &paths, QWidget *parent = nullptr);
    /// True when @p path is a photo the window can print.
    static bool canPrint(const QString &path);

    void addPhotos(const QStringList &paths);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    explicit PaneroPrintWindow(QWidget *parent);

    struct Target {
        QString printer; ///< empty for PDF and images
        bool pdf = false;
        bool images = false;
    };

    void buildPhotoColumn(QWidget *column);
    void buildOutputColumn(QWidget *column);
    void loadSettings();
    void saveSettings();

    Target target() const;
    void targetChanged();
    void setPapers(const QVector<PaneroPrintPaper> &papers, const QString &defaultKey);
    void paperChanged();
    PaneroPrintPaper selectedPaper() const;
    QString borderlessTwin() const;

    /// The layout changed: arrange (unless manual), then refresh.
    void relayout();
    void refresh();
    void refreshList();
    void refreshPhotoControls();
    void refreshStatus();
    void selectItem(int item);
    PaneroPrintItem *current();

    void sizeChosen();
    void customSizeChanged();
    void shrinkToFit();
    void useForAll();
    void removeSelected();

    void go();
    void printTestSheet();
    void runOutput(const QString &what, const std::function<QString(const std::function<bool(int, int)> &)> &work,
                   const std::function<void()> &done);
    void setBusy(bool busy);
    void showResult(const QString &text, const QString &openPath);
    void trace(const QString &what) const;
    void traceGeometry() const;

    PaneroPrintLayout m_layout;
    QVector<PaneroPrintPaper> m_papers;
    QHash<QString, QVector<PaneroPrintPaper>> m_printerPapers;
    QHash<int, QIcon> m_thumbnails;
    int m_loading = 0;
    QAtomicInt m_cancel;
    bool m_busy = false;
    bool m_updating = false;
    QString m_rememberedPaper;
    QString m_rememberedTarget;

    QListWidget *m_list;
    QPushButton *m_remove;
    QComboBox *m_size;
    QWidget *m_customBox;
    QDoubleSpinBox *m_customWidth;
    QDoubleSpinBox *m_customHeight;
    QComboBox *m_unit;
    QSpinBox *m_copies;
    QToolButton *m_turn;
    QComboBox *m_fill;
    QPushButton *m_crop;
    QPushButton *m_forAll;
    QLabel *m_quality;
    QWidget *m_photoBox;

    PaneroPrintSheetView *m_view;
    QToolButton *m_previousSheet;
    QToolButton *m_nextSheet;
    QLabel *m_sheetLabel;

    QComboBox *m_target;
    QComboBox *m_paper;
    QComboBox *m_orientation;
    QCheckBox *m_borderless;
    QDoubleSpinBox *m_margin;
    QLabel *m_marginNote;
    QDoubleSpinBox *m_spacing;
    QCheckBox *m_guides;
    QComboBox *m_imagesMode;
    QWidget *m_imagesBox;
    QPushButton *m_arrange;

    PaneroPrintNotice *m_notice;
    QLabel *m_status;
    QProgressBar *m_progress;
    QPushButton *m_cancelButton;
    QPushButton *m_go;
};

#endif
