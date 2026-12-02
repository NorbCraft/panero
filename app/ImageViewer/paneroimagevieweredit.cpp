/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewer.h"
#include "paneroeditorpanel.h"
#include "panerorenderengine.h"
#include "paneroimagecanvas.h"
#include "panerothumbstrip.h"
#include "paneroviewerchrome.h"
#include "paneroviewertoolbar.h"

#include <KIO/CopyJob>
#include <KLocalizedString>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QImageWriter>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace
{
bool saveOptions(QWidget *parent, const QString &path, const PaneroImageSave::Source &source,
                 const QSize &pixels, PaneroImageSave::Options &options)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(i18n("Save Edited Photo"));
    auto *form = new QFormLayout(&dialog);
    auto *mode = new QComboBox(&dialog);
    if (source.raw)
        mode->addItem(i18n("Save RAW Edit"), QStringLiteral("recipe"));
    mode->addItem(source.raw ? i18n("Export JPEG") : i18n("Save a Copy"), QStringLiteral("copy"));
    if (source.canReplace)
        mode->addItem(i18n("Replace Original (Move Original to Trash)"), QStringLiteral("replace"));
    form->addRow(i18n("Save as"), mode);

    auto *name = new QLineEdit(&dialog);
    name->setMinimumWidth(310);
    auto *browse = new QPushButton(i18n("Browse…"), &dialog);
    auto *location = new QWidget(&dialog);
    auto *row = new QHBoxLayout(location);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(name, 1);
    row->addWidget(browse);
    form->addRow(i18n("File"), location);
    auto *format = new QComboBox(&dialog);
    const auto supported = QImageWriter::supportedImageFormats();
    format->addItem(QStringLiteral("JPEG"), QByteArray("jpeg"));
    if (!source.raw) {
        if (supported.contains("png"))
            format->addItem(QStringLiteral("PNG"), QByteArray("png"));
        if (supported.contains("tiff"))
            format->addItem(QStringLiteral("TIFF"), QByteArray("tiff"));
        if (source.heic && supported.contains("heic"))
            format->addItem(i18n("HEIC (without metadata)"), QByteArray("heic"));
    }
    form->addRow(i18n("Format"), format);
    auto *quality = new QSpinBox(&dialog);
    quality->setRange(1, 100);
    quality->setValue(92);
    quality->setSuffix(QStringLiteral("%"));
    form->addRow(i18n("Quality"), quality);
    auto *metadata = new QCheckBox(i18n("Keep EXIF, IPTC and XMP metadata"), &dialog);
    metadata->setChecked(true);
    form->addRow(metadata);
    auto *resize = new QCheckBox(i18n("Resize output"), &dialog);
    form->addRow(resize);
    auto *width = new QSpinBox(&dialog);
    auto *height = new QSpinBox(&dialog);
    auto *sizeRow = new QHBoxLayout;
    for (auto *spin : {width, height}) {
        spin->setRange(1, 32768);
        spin->setSuffix(i18n(" px"));
        sizeRow->addWidget(spin);
    }
    width->setAccessibleName(i18n("Width"));
    height->setAccessibleName(i18n("Height"));
    width->setValue(pixels.width());
    height->setValue(pixels.height());
    form->addRow(sizeRow);

    const QFileInfo original(path);
    auto extension = [format]() {
        const auto selected = format->currentData().toByteArray();
        return selected == "jpeg" ? QStringLiteral("jpg") : QString::fromLatin1(selected);
    };
    QString copy = original.absolutePath() + QLatin1Char('/') + original.completeBaseName() + QStringLiteral("-edited.jpg");
    auto refresh = [&]() {
        const QString selected = mode->currentData().toString();
        const bool exporting = selected == QStringLiteral("copy");
        const bool replacing = selected == QStringLiteral("replace");
        const bool writingImage = exporting || replacing;
        const QByteArray outputFormat = replacing ? source.replaceFormat : format->currentData().toByteArray();
        name->setText(exporting ? copy : replacing ? source.path : path + QStringLiteral(".xmp"));
        name->setReadOnly(!exporting);
        browse->setEnabled(exporting);
        format->setEnabled(exporting && !source.raw);
        quality->setEnabled(writingImage && (outputFormat == "jpeg" || outputFormat == "heic"));
        metadata->setEnabled(writingImage && outputFormat != "heic");
        resize->setEnabled(writingImage);
        width->setEnabled(writingImage && resize->isChecked());
        height->setEnabled(writingImage && resize->isChecked());
    };
    QObject::connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, refresh);
    QObject::connect(format, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, [&]() {
        const QFileInfo chosen(copy);
        copy = chosen.absolutePath() + QLatin1Char('/') + chosen.completeBaseName() + QLatin1Char('.') + extension();
        refresh();
    });
    QObject::connect(resize, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(name, &QLineEdit::textEdited, &dialog, [&](const QString &text) { copy = text; });
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&]() {
        const auto selected = QFileDialog::getSaveFileName(&dialog, i18n("Save Edited Photo"), copy, QString(),
                                                           nullptr, QFileDialog::DontConfirmOverwrite);
        if (!selected.isEmpty()) {
            copy = selected;
            refresh();
        }
    });
    refresh();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
        const QString selected = mode->currentData().toString();
        options.sidecar = selected == QStringLiteral("recipe");
        options.replace = selected == QStringLiteral("replace");
        options.path = name->text().trimmed();
        options.format = options.replace ? source.replaceFormat : format->currentData().toByteArray();
        options.quality = quality->value();
        options.keepMetadata = metadata->isChecked() && options.format != "heic";
        options.resize = resize->isChecked() && !options.sidecar ? QSize(width->value(), height->value()) : QSize();
        if (options.path.isEmpty() || !QFileInfo(options.path).isAbsolute() ||
            (!options.resize.isEmpty() && !PaneroImageOps::validSize(options.resize))) {
            QMessageBox::warning(&dialog, i18n("Save Edited Photo"), i18n("Choose a full file path and a supported output size."));
            return;
        }
        if (!options.sidecar && !options.replace && QFileInfo(options.path).suffix().isEmpty())
            options.path += QLatin1Char('.') + extension();
        dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}
}

void PaneroImageViewer::setupEditor(QVBoxLayout *layout)
{
    m_editorDock = new QDockWidget(i18n("Edit Photo"), this);
    m_editorDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_editorDock->setTitleBarWidget(new QWidget(m_editorDock));
    m_editor = new PaneroEditorPanel(new PaneroEditSession(this), m_editorDock);
    m_editorDock->setWidget(m_editor);
    addDockWidget(Qt::LeftDockWidgetArea, m_editorDock);
    m_editorDock->hide();

    m_editBar = new QToolBar(i18n("Photo Editing"), this);
    m_editBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    layout->insertWidget(0, m_editBar);
    m_editBar->hide();
    m_pasteEdit = m_editBar->addAction(QIcon::fromTheme(QStringLiteral("edit-paste")), i18n("Paste Previous Edit"));
    m_pasteEdit->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    m_pasteEdit->setEnabled(false);
    addAction(m_pasteEdit);
    m_beforeButton = new QToolButton(m_editBar);
    m_beforeButton->setText(i18n("Before"));
    m_beforeButton->setToolTip(i18n("Hold to see the original image (\\)"));
    m_editBar->addWidget(m_beforeButton);
    m_undoEdit = m_editBar->addAction(QIcon::fromTheme(QStringLiteral("edit-undo")), i18n("Undo"));
    m_redoEdit = m_editBar->addAction(QIcon::fromTheme(QStringLiteral("edit-redo")), i18n("Redo"));
    m_saveEdit = m_editBar->addAction(QIcon::fromTheme(QStringLiteral("document-save-as")), i18n("Save…"));

    using Group = PaneroViewerToolbar::Group;
    m_rotateLeft = m_toolbar->addCommand(QStringLiteral("rotate-left"), Group::Changing, QIcon::fromTheme(QStringLiteral("object-rotate-left")),
                                         i18n("Rotate Left"));
    m_rotateRight = m_toolbar->addCommand(QStringLiteral("rotate-right"), Group::Changing,
                                          QIcon::fromTheme(QStringLiteral("object-rotate-right")), i18n("Rotate Right"));
    m_rotateLeft->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
    m_rotateRight->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
    // Edit is the bar's main button; while editing it reads Done.
    m_edit = new QAction(QIcon::fromTheme(QStringLiteral("document-edit")), i18n("Edit"), this);
    m_edit->setShortcut(QKeySequence(Qt::Key_E));
    addAction(m_edit);
    auto *editButton = new QToolButton(m_toolbar);
    editButton->setDefaultAction(m_edit);
    editButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    editButton->setStyleSheet(QStringLiteral(
        "QToolButton { background: palette(highlight); color: palette(highlighted-text); border: none;"
        " border-radius: 6px; padding: 4px 14px; margin: 0 2px; }"
        " QToolButton:hover { background: palette(highlight); border: 1px solid palette(highlighted-text); }"
        " QToolButton:disabled { background: palette(mid); color: palette(window); }"));
    m_toolbar->addWidgetCommand(QStringLiteral("edit"), Group::Changing, m_edit->icon(), i18n("Edit"), editButton);
    // Crop is part of Edit mode (5.11); C stays its shortcut.
    m_crop = new QAction(QIcon::fromTheme(QStringLiteral("transform-crop")), i18n("Crop"), this);
    m_crop->setShortcut(QKeySequence(Qt::Key_C));
    addAction(m_crop);

    connect(m_edit, &QAction::triggered, this, [this]() {
        if (!m_editing) {
            beginEdit(false);
            return;
        }
        if (confirmLeave([this]() { endEdit(); }))
            endEdit();
    });
    connect(m_crop, &QAction::triggered, this, [this]() { beginEdit(true); });
    connect(m_rotateLeft, &QAction::triggered, this, [this]() { rotatePhoto(-1); });
    connect(m_rotateRight, &QAction::triggered, this, [this]() { rotatePhoto(1); });
    connect(m_editor, &PaneroEditorPanel::changed, this, &PaneroImageViewer::refreshEditor);
    connect(m_canvas, &PaneroImageCanvas::cropMoved, m_editor, &PaneroEditorPanel::setCrop);
    connect(m_beforeButton, &QToolButton::pressed, this, [this]() { setBefore(true); });
    connect(m_beforeButton, &QToolButton::released, this, [this]() { setBefore(false); });
    m_beforeButton->installEventFilter(this);
    connect(m_undoEdit, &QAction::triggered, m_editor, &PaneroEditorPanel::undo);
    connect(m_redoEdit, &QAction::triggered, m_editor, &PaneroEditorPanel::redo);
    connect(m_saveEdit, &QAction::triggered, this, [this]() { saveEdit(); });
    connect(m_pasteEdit, &QAction::triggered, this, [this]() {
        m_editor->paste(PaneroImageOps::adapt(m_previousEdit, m_previousEditSize, m_originalSize));
        m_notice->showMessage(i18n("Edits pasted from %1", m_previousEditName));
    });

    connect(&m_sourceWatcher, &QFutureWatcher<PaneroImageSave::Source>::finished, this, [this]() {
        m_inspecting = false;
        if (m_inspectionRevision != m_photoRevision) {
            if (m_canEdit && (m_editing || PaneroImageSave::isRaw(m_session->currentPath())))
                inspectSource();
            return;
        }
        m_editSource = m_sourceWatcher.result();
        m_haveSource = !m_editSource.path.isEmpty();
        updateFileActions();
        // Turns pressed while the photo was being inspected.
        int waiting = 0;
        for (int i = m_rotations.size() - 1; i >= 0; --i) {
            if (m_rotations.at(i).source.path.isEmpty()) {
                waiting += m_rotations.at(i).turns;
                m_rotations.removeAt(i);
            }
        }
        if (waiting % 4 && m_haveSource) {
            rotatePhoto(waiting % 4);
        } else if (waiting % 4) {
            beginEdit(true);
            m_editor->rotate(waiting % 4);
        }
        if (m_editSource.hasSidecar && !m_editing) {
            ++m_previewRevision;
            startPreview();
        }
        if (m_editing)
            refreshEditor();
    });
    connect(&m_previewWatcher, &QFutureWatcher<QImage>::finished, this, [this]() {
        m_previewRunning = false;
        if (m_renderingRevision != m_previewRevision) {
            startPreview();
            return;
        }
        auto rendered = m_previewWatcher.result();
        if (rendered.isNull())
            return;
        const auto recipe = m_editing ? m_editor->recipe() : m_editSource.sidecar;
        const auto geometry = PaneroImageOps::geometrySize(m_originalSize, recipe);
        const QSize logicalSize = m_editing && m_editor->showingCrop() ? geometry
            : recipe.fixedPixels.isEmpty() ? PaneroImageOps::cropPixels(geometry, recipe.crop).size() : recipe.fixedPixels;
        m_editedPreview = rendered;
        if (!m_before) {
            if (m_editing)
                m_editor->setHistogramImage(rendered);
            if (m_editDisplaySize == logicalSize)
                m_canvas->replaceFrame(rendered);
            else
                m_canvas->setImage(rendered, logicalSize);
        }
        m_editDisplaySize = logicalSize;
    });
    connect(&m_saveWatcher, &QFutureWatcher<PaneroImageSave::Result>::finished, this, [this]() {
        const auto outcome = m_saveWatcher.result();
        if (!m_replaceFinishing && !outcome.staged.isNull()) {
            // Replace original (7.5): a copy of the original goes to the Trash
            // first; the original's path never disappears.
            auto *job = KIO::copy(QUrl::fromLocalFile(outcome.path), QUrl(QStringLiteral("trash:/")), KIO::HideProgressInfo);
            connect(job, &KJob::result, this, [this, outcome](KJob *job) {
                if (job->error()) {
                    auto failed = outcome;
                    failed.staged.clear();
                    failed.error = i18n("The original photo could not be copied to the Trash, so it was not replaced.")
                        + QLatin1Char('\n') + job->errorString();
                    finishSave(failed);
                    return;
                }
                m_replaceFinishing = true;
                const auto source = m_editSource;
                m_saveWatcher.setFuture(QtConcurrent::run([outcome, source]() { return PaneroImageSave::finishReplace(outcome, source); }));
            });
            return;
        }
        if (outcome.sourceChanged) {
            if (outcome.currentSource.canReplace &&
                QMessageBox::question(this, i18n("Original Changed"),
                    i18n("The original photo changed on disk since you opened it. Replace the current file?"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                m_editSource = outcome.currentSource;
                runSave(m_saveOptions);
                return;
            }
            setSaving(false);
            m_afterSave = {};
            return;
        }
        finishSave(outcome);
    });
}

void PaneroImageViewer::inspectSource()
{
    if (m_inspecting || m_haveSource)
        return;
    m_inspecting = true;
    m_inspectionRevision = m_photoRevision;
    const auto path = m_session->currentPath();
    const bool allowSlowRead = m_allowSlowRead;
    m_sourceWatcher.setFuture(QtConcurrent::run([path, allowSlowRead]() { return PaneroImageSave::inspect(path, allowSlowRead); }));
}

void PaneroImageViewer::beginEdit(bool crop)
{
    if (!m_canEdit || m_saving)
        return;
    // Edit needs its panel and bar: it leaves full screen first.
    if (!m_editing && isFullScreen())
        toggleFullScreen();
    if (!m_editing) {
        m_editor->start(m_originalSize, m_editSource.sidecar);
        m_editor->setHistogramImage(m_baseImage);
        m_editing = true;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image edit started");
        m_edit->setText(i18n("Done"));
        m_edit->setToolTip(i18n("Leave Edit (Esc)"));
        // Edit shortcuts must win over focused sliders and spin boxes, which
        // consume Ctrl+Z; filter application events only while editing (M9).
        qApp->installEventFilter(this);
        m_canvas->setWheelMode(PaneroImageCanvas::WheelMode::Scroll);
        m_editorDock->setVisible(!isFullScreen());
        m_editBar->setVisible(!isFullScreen());
        inspectSource();
    }
    m_editor->selectCrop(crop);
    updateFileActions();
    refreshEditor();
}

void PaneroImageViewer::endEdit()
{
    if (!m_editing)
        return;
    m_editing = false;
    m_edit->setText(i18n("Edit"));
    m_edit->setToolTip(i18n("Edit this photo (E)"));
    qApp->removeEventFilter(this);
    m_pasteEdit->setEnabled(false);
    m_editDisplaySize = QSize();
    m_before = false;
    ++m_previewRevision;
    m_editorDock->hide();
    m_editBar->hide();
    m_canvas->setCrop({}, false, 0);
    m_canvas->setWheelMode(PaneroImageCanvas::WheelMode::Browse);
    m_canvas->setImage(m_baseImage, m_originalSize);
    if (m_editSource.hasSidecar)
        startPreview();
    updateFileActions();
}

bool PaneroImageViewer::confirmLeave(const std::function<void()> &afterSave)
{
    if (m_saving)
        return false;
    if (!m_editing || !m_editor->dirty())
        return true;
    QMessageBox prompt(QMessageBox::Question, i18n("Unsaved Edits"), i18n("Save the changes to this photo?"), QMessageBox::NoButton, this);
    auto *save = prompt.addButton(QMessageBox::Save);
    auto *discard = prompt.addButton(QMessageBox::Discard);
    auto *stay = prompt.addButton(i18n("Stay"), QMessageBox::RejectRole);
    prompt.setDefaultButton(stay);
    prompt.setEscapeButton(stay);
    prompt.exec();
    if (prompt.clickedButton() == discard)
        return true;
    if (prompt.clickedButton() == save)
        saveEdit(afterSave);
    return false;
}

bool PaneroImageViewer::editorKeyEvent(QEvent *event)
{
    if (!m_editing || !isActiveWindow() ||
        (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease))
        return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    const bool before = key->key() == Qt::Key_Backslash && !(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier));
    const bool undo = key->matches(QKeySequence::Undo);
    const bool redo = key->matches(QKeySequence::Redo);
    const bool save = key->matches(QKeySequence::Save);
    if (!before && !undo && !redo && !save)
        return false;
    if (event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    if (!key->isAutoRepeat() && !m_saving) {
        if (before)
            setBefore(event->type() == QEvent::KeyPress);
        else if (event->type() == QEvent::KeyPress) {
            if (undo)
                m_editor->undo();
            else if (redo)
                m_editor->redo();
            else
                saveEdit();
        }
    }
    return true;
}

void PaneroImageViewer::setBefore(bool before)
{
    if (!m_editing || m_before == before)
        return;
    m_before = before;
    if (before) {
        m_canvas->setCrop({}, false, 0);
        m_canvas->setImage(m_baseImage, m_originalSize);
    } else {
        if (!m_editedPreview.isNull())
            m_canvas->setImage(m_editedPreview, m_editDisplaySize);
        refreshEditor();
    }
}

void PaneroImageViewer::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && m_titleDetail)
        updateTitleColours();
    if (event->type() == QEvent::ActivationChange && !isActiveWindow())
        setBefore(false);
}

void PaneroImageViewer::refreshEditor()
{
    if (!m_editing)
        return;
    const auto recipe = m_editor->recipe();
    const auto geometry = PaneroImageOps::geometrySize(m_originalSize, recipe);
    const auto pixels = recipe.fixedPixels.isEmpty() ? PaneroImageOps::cropPixels(geometry, recipe.crop).size() : recipe.fixedPixels;
    const bool crop = m_editor->showingCrop() && !m_before && !m_saving;
    m_canvas->setCrop(crop ? recipe.crop : QRectF(), m_editor->grid(),
                      geometry.isEmpty() ? 0 : m_editor->ratio() * geometry.height() / geometry.width());
    m_pasteEdit->setEnabled(!m_saving && m_previousEditSize.isValid());
    m_undoEdit->setEnabled(!m_saving && m_editor->canUndo());
    m_redoEdit->setEnabled(!m_saving && m_editor->canRedo());
    m_saveEdit->setEnabled(!m_saving && m_haveSource && PaneroImageOps::validSize(pixels));
    ++m_previewRevision;
    startPreview();
}

void PaneroImageViewer::startPreview()
{
    if (m_previewRunning || m_baseImage.isNull() || (!m_editing && !m_editSource.hasSidecar))
        return;
    m_previewRunning = true;
    m_renderingRevision = m_previewRevision;
    const auto image = m_baseImage;
    const auto recipe = m_editing ? m_editor->recipe() : m_editSource.sidecar;
    const bool crop = m_editing && m_editor->showingCrop();
    m_previewWatcher.setFuture(PaneroRenderEngine::instance().run([image, recipe, crop]() {
        // Panero: View mode now decodes up to 4096 px; the per-event edit
        // pipeline keeps its former 2048 px base until the render engine
        // replaces it (dev/REVIEW-2026-12.md C2, phase V4).
        const QImage base = image.width() > 2048 || image.height() > 2048
            ? image.scaled(QSize(2048, 2048), Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
        return PaneroImageOps::apply(base, recipe, crop, QSize(1600, 1600));
    }));
}

void PaneroImageViewer::setSaving(bool saving)
{
    m_saving = saving;
    m_editor->setEnabled(!saving);
    m_editBar->setEnabled(!saving);
    if (saving)
        m_canvas->setCrop({}, false, 0);
    updateFileActions();
    refreshEditor();
}

void PaneroImageViewer::saveEdit(const std::function<void()> &afterSave)
{
    if (!m_editing || !m_saveEdit->isEnabled())
        return;
    setBefore(false);
    const auto &recipe = m_editor->recipe();
    const auto geometry = PaneroImageOps::geometrySize(m_originalSize, recipe);
    const auto output = recipe.fixedPixels.isEmpty() ? PaneroImageOps::cropPixels(geometry, recipe.crop).size() : recipe.fixedPixels;
    PaneroImageSave::Options options;
    if (!saveOptions(this, m_session->currentPath(), m_editSource, output, options))
        return;
    m_afterSave = afterSave;
    if (options.replace) {
        m_editSource.size = m_openedBytes;
        m_editSource.modified = m_openedModified;
    }
    setSaving(true);
    runSave(options);
}

void PaneroImageViewer::runSave(const PaneroImageSave::Options &options)
{
    m_saveOptions = options;
    m_replaceFinishing = false;
    const auto recipe = m_editor->recipe();
    const auto source = m_editSource;
    const bool allow = m_allowSlowRead;
    m_notice->showBusy(i18n("Saving photo…"));
    m_saveWatcher.setFuture(QtConcurrent::run([source, options, recipe, allow]() {
        return PaneroImageSave::save(source, options, recipe, allow);
    }));
}

void PaneroImageViewer::finishSave(const PaneroImageSave::Result &result)
{
    setSaving(false);
    auto next = std::move(m_afterSave);
    m_afterSave = {};
    if (!result.error.isEmpty()) {
        m_notice->dismiss();
        QMessageBox::warning(this, i18n("Could Not Save Photo"), result.error);
        return;
    }

    m_previousEdit = m_editor->recipe();
    m_previousEditSize = m_originalSize;
    m_previousEditName = QFileInfo(m_session->currentPath()).fileName();
    if (m_saveOptions.sidecar) {
        m_editSource.hasSidecar = true;
        m_editSource.sidecar = m_previousEdit;
    }
    m_editor->markSaved();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: image edit saved %s", qPrintable(QFileInfo(result.path).fileName()));
    if (m_saveOptions.replace) {
        endEdit();
        m_decoder.forget(m_session->currentPath());
        m_strip->refreshPhoto(m_session->currentPath());
        openPhoto(m_session->current(), m_allowSlowRead);
    }
    if (next)
        next();
    m_notice->showMessage(i18n("Saved %1", QFileInfo(result.path).fileName()));
}
