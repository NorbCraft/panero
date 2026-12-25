/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewer.h"
#include "../panerowording.h"
#include "paneroimagemetadata.h"
#include "paneroeditorpanel.h"
#include "paneroeditwidgets.h"
#include "panerorenderengine.h"
#include "paneroimagecanvas.h"
#include "paneromarkuplayer.h"
#include "paneromodebar.h"
#include "panerotoolicons.h"
#include "panerostrip.h"
#include "panerotoolchrome.h"
#include "panerotoolheader.h"
#include "panerosavepopup.h"
#include "paneroclosing.h"
#include "paneronewfiles.h"
#include "panerotrashcopy.h"
#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"

#include <KAcceleratorManager>
#include <KLocalizedString>
#include <KSharedConfig>
#include <KConfigGroup>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDockWidget>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTemporaryFile>
#include <QToolBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <QPointer>

namespace
{
enum SaveAnswer { Save = 1, Copy = 2, Discard = 3, Cancel = 4 };

KConfigGroup viewerSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), "Image Viewer");
}

QByteArray formatForSuffix(const QString &suffix)
{
    const QString lower = suffix.toLower();
    if (lower == QLatin1String("jpg") || lower == QLatin1String("jpeg"))
        return "jpeg";
    if (lower == QLatin1String("png"))
        return "png";
    if (lower == QLatin1String("tif") || lower == QLatin1String("tiff"))
        return "tiff";
    if (lower == QLatin1String("heic") || lower == QLatin1String("heif"))
        return "heic";
    return {};
}

/// Save a Copy: the kit's Save popup (the owner's note on 0.6.0~dev.4: saving
/// in Photos in Panero's look) with the formats Panero writes for this photo;
/// the format sets the extension. A file of the same name is replaced only
/// after asking, and goes to the Trash first.
PaneroSavePopup::Request copyRequest(const QString &path, const PaneroImageSave::Source &source)
{
    const auto supported = QImageWriter::supportedImageFormats();
    PaneroSavePopup::Request request;
    request.formats.append({i18n("JPEG image"), QStringLiteral("jpg")});
    if (!source.raw) {
        if (supported.contains("png"))
            request.formats.append({i18n("PNG image"), QStringLiteral("png")});
        if (supported.contains("tiff"))
            request.formats.append({i18n("TIFF image"), QStringLiteral("tif")});
        if (source.heic && supported.contains("heic"))
            request.formats.append({i18n("HEIC image, without metadata"), QStringLiteral("heic")});
    }
    // The copy keeps the photo's own format where Panero writes it, else JPEG.
    const QByteArray own = source.raw ? QByteArray() : formatForSuffix(QString::fromLatin1(source.replaceFormat));
    request.suffix = QStringLiteral("jpg");
    for (const auto &format : qAsConst(request.formats)) {
        if (!own.isEmpty() && formatForSuffix(format.suffix) == own)
            request.suffix = format.suffix;
    }
    const QFileInfo original(path);
    request.title = source.raw ? i18n("Export a Copy") : i18n("Save a Copy");
    request.name = original.completeBaseName() + QStringLiteral("-edited");
    request.fileFolder = original.absolutePath();
    request.startFolder = original.absolutePath();
    request.settingsGroup = QStringLiteral("Image Viewer");
    request.pictures = true;
    return request;
}

/// The one save window of Edit (owner, V3 test), in Panero's pop-up look:
/// Replace Original, Save a Copy, Cancel and, when leaving Edit, Discard
/// (Don't Save). Quality 100% and the metadata are kept unless changed under
/// Advanced. The default button is the choice made last time (N5).
SaveAnswer askSave(QWidget *parent, const QString &path, const PaneroImageSave::Source &source, bool leaving, bool canSave,
                   const QString &blocked, PaneroImageSave::Options &options)
{
    const QString fileName = QFileInfo(path).fileName();
    QString explanation;
    if (source.raw)
        explanation = i18n("RAW files are never changed. Save Edit keeps the changes in a small file next to the photo "
                           "(%1.xmp); Export a Copy saves the edited photo as a JPEG.", fileName);
    else if (source.canReplace)
        explanation = PANERO_TEXT(i18n("Replace Original keeps the file name and moves the original to the Trash. "
                           "Save a Copy asks for a folder and a name."), i18n("Replace Original keeps the file name and moves the original to the Recycle Bin. "
                           "Save a Copy asks for a folder and a name."));
    else
        explanation = source.replaceReason + QLatin1Char(' ') + i18n("Save a Copy asks for a folder and a name.");
    if (!canSave)
        explanation = blocked.isEmpty() ? i18n("The photo is not ready to be saved yet.") : blocked;
    PaneroPopup popup(parent, PaneroPopup::Question, i18n("Save the changes to %1?", fileName), explanation);
    popup.setObjectName(QStringLiteral("paneroSaveEditPopup"));
    popup.setWindowTitle(i18n("Save Edited Photo"));
    popup.setBadgeIcon(PaneroToolIcons::icon(QStringLiteral("document-save")));

    // Advanced: quality and metadata, for this save only.
    auto *box = new QWidget(&popup);
    auto *boxLayout = new QVBoxLayout(box);
    boxLayout->setContentsMargins(0, 0, 0, 0);
    auto *more = new QToolButton(box);
    more->setText(i18n("Advanced"));
    more->setCheckable(true);
    more->setAutoRaise(true);
    more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more->setArrowType(Qt::RightArrow);
    boxLayout->addWidget(more, 0, Qt::AlignLeft);
    auto *advanced = new QWidget(box);
    auto *form = new QFormLayout(advanced);
    form->setContentsMargins(24, 0, 0, 0);
    auto *quality = new QSpinBox(advanced);
    quality->setRange(1, 100);
    quality->setValue(100);
    quality->setSuffix(QStringLiteral("%"));
    quality->setToolTip(i18n("For JPEG and HEIC. 100% keeps the most detail; lower values make smaller files."));
    form->addRow(i18n("Quality:"), quality);
    auto *metadata = new QCheckBox(i18n("Keep EXIF, IPTC and XMP metadata"), advanced);
    metadata->setChecked(true);
    form->addRow(QString(), metadata);
    // For photos to share (owner, D-040 S1): off for every save.
    auto *location = new QCheckBox(i18n("Remove the location (GPS)"), advanced);
    location->setToolTip(i18n("The saved photo keeps its other metadata but not where it was taken."));
    form->addRow(QString(), location);
    QObject::connect(metadata, &QCheckBox::toggled, location, &QWidget::setEnabled);
    // The file's date (owner, D-040 S2): remembered.
    auto *fileDate = new QCheckBox(i18n("Keep the original file date"), advanced);
    fileDate->setToolTip(i18n("The saved file gets the original's modification date instead of today's. "
                              "The date the photo was taken is kept either way."));
    fileDate->setChecked(viewerSettings().readEntry("Save Keep File Date", false));
    form->addRow(QString(), fileDate);
    advanced->hide();
    boxLayout->addWidget(advanced);
    popup.addContent(box);
    QPointer<PaneroPopup> guard(&popup);
    QObject::connect(more, &QToolButton::toggled, &popup, [guard, more, advanced](bool shown) {
        more->setArrowType(shown ? Qt::DownArrow : Qt::RightArrow);
        advanced->setVisible(shown);
        if (guard)
            guard->updateSize();
    });

    // (the order and the words of every question on closing: Cancel, Don't Save, Save)
    popup.addButton(i18n("Cancel"), QIcon(), Cancel, PaneroPopup::Cancel);
    if (leaving)
        popup.addButton(i18n("&Don't Save"), QIcon(), Discard, PaneroPopup::Secondary);
    // the filled button is the one Enter presses: what was chosen last (review 5-19)
    const bool canReplace = canSave && (source.raw || source.canReplace);
    const bool preferReplace = canReplace && viewerSettings().readEntry("Save Choice", QString()) == QLatin1String("replace");
    QPushButton *copy = popup.addButton(source.raw ? i18n("E&xport a Copy…") : i18n("Save a &Copy…"), QIcon(), Copy,
                                        preferReplace ? PaneroPopup::Secondary : PaneroPopup::Primary);
    QPushButton *replace = popup.addButton(source.raw ? i18n("&Save Edit") : i18n("&Replace Original"), QIcon(), Save,
                                           preferReplace ? PaneroPopup::Primary : PaneroPopup::Secondary);
    copy->setEnabled(canSave);
    replace->setEnabled(canReplace);
    if (!source.raw && !source.canReplace)
        replace->setToolTip(source.replaceReason);
    popup.setDefaultResult(preferReplace ? Save : copy->isEnabled() ? Copy : Cancel);

    const int answer = popup.run();
    if (answer != Save && answer != Copy)
        return answer == Discard ? Discard : Cancel;
    options.quality = quality->value();
    options.removeLocation = location->isChecked();
    auto config = viewerSettings();
    config.writeEntry("Save Keep File Date", fileDate->isChecked());
    config.writeEntry("Save Choice", answer == Save ? QStringLiteral("replace") : QStringLiteral("copy"));
    config.sync();
    if (answer == Save) {
        options.sidecar = source.raw;
        options.replace = !source.raw;
        options.path = source.raw ? path + QStringLiteral(".xmp") : source.path;
        options.format = source.raw ? QByteArray() : source.replaceFormat;
    } else {
        options.sidecar = false;
        options.replace = false;
    }
    // (for a copy the format is known after the Save popup: keepMetadata is set there)
    options.keepMetadata = metadata->isChecked() && options.format != "heic";
    options.keepFileDate = fileDate->isChecked() && !options.sidecar;
    return SaveAnswer(answer);
}
}

void PaneroImageViewer::setupEditor()
{
    m_editorDock = new QDockWidget(i18n("Edit Photo"), this);
    m_editorDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_editorDock->setTitleBarWidget(new QWidget(m_editorDock));
    m_editor = new PaneroEditorPanel(new PaneroEditSession(this), m_editorDock);
    m_editorDock->setWidget(m_editor);
    KAcceleratorManager::setNoAccel(m_editor);
    // The panel sits on the right, like in most photo editors (D-036).
    addDockWidget(Qt::RightDockWidgetArea, m_editorDock);
    m_editorDock->hide();

    m_cancelEdit = new QAction(PaneroToolIcons::icon(QStringLiteral("dialog-cancel")),
                               i18n("Cancel"), this);
    m_cancelEdit->setToolTip(i18n("Leave Edit; asks first when there are changes (Esc)"));
    m_pasteEdit = new QAction(PaneroToolIcons::icon(QStringLiteral("edit-paste")), i18n("Paste Previous Edit"), this);
    m_pasteEdit->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    m_pasteEdit->setToolTip(i18n("Paste the last saved edit onto this photo (Ctrl+Shift+V)"));
    m_pasteEdit->setEnabled(false);
    addAction(m_pasteEdit);
    // PH-9: the same edit onto the marked photos, asked once (the program
    // does the work: PaneroPhotoEditPaste)
    m_pasteMarked = new QAction(PaneroToolIcons::icon(QStringLiteral("edit-paste")), i18n("Paste Edit to Marked Photos…"), this);
    m_pasteMarked->setToolTip(i18n("Paste the last saved edit onto the marked photos, as copies or in place of the originals"));
    m_pasteMarked->setEnabled(false);
    m_undoEdit = new QAction(PaneroToolIcons::icon(QStringLiteral("edit-undo")), i18n("Undo"), this);
    m_undoEdit->setToolTip(i18n("Undo (Ctrl+Z)"));
    m_redoEdit = new QAction(PaneroToolIcons::icon(QStringLiteral("edit-redo")), i18n("Redo"), this);
    m_redoEdit->setToolTip(i18n("Redo (Ctrl+Shift+Z)"));
    m_saveEdit = new QAction(PaneroToolIcons::icon(QStringLiteral("document-save-as")), i18n("Save…"), this);
    m_saveEdit->setToolTip(i18n("Save the edited photo (Ctrl+S)"));
    // Compare (owner, V4 test: "Before" was unclear): the original shows
    // while the button is held (D-041), with a label on the photo.
    auto *compare = new PaneroBarButton(this);
    m_beforeButton = compare;
    compare->setText(i18n("Compare"));
    compare->setAccessibleName(i18n("Compare"));
    compare->setIcon(PaneroToolIcons::icon(QStringLiteral("view-split-left-right")));
    compare->applyStyle(Qt::ToolButtonTextBesideIcon);
    m_beforeButton->setToolTip(i18n("Hold to see the original photo (\\)"));

    // The edit header (layout B, D-040) replaces the window's header while
    // editing: compare and history on the left, the tools in the middle,
    // Cancel and Save on the right, where Edit was (owner, V4 test).
    m_editBar = new PaneroModeBar(i18n("Photo Editing"), QStringLiteral("imageEditBar"), this);
    m_beforeButton->setParent(m_editBar);
    m_editBar->addWidget(m_beforeButton);
    for (QAction *action : {m_undoEdit, m_redoEdit})
        m_editBar->addButton(action);
    // Paste Previous Edit, with Paste Edit to Marked Photos… in its menu (PH-9)
    QToolButton *paste = m_editBar->addButton(m_pasteEdit);
    auto *pasteMenu = new QMenu(paste);
    KAcceleratorManager::setNoAccel(pasteMenu);
    pasteMenu->addActions({m_pasteEdit, m_pasteMarked});
    paste->setMenu(pasteMenu);
    paste->setPopupMode(QToolButton::MenuButtonPopup);
    paste->setObjectName(QStringLiteral("pasteEditButton"));
    connect(pasteMenu, &QMenu::aboutToShow, this, [this]() {
        updatePasteMarked();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: paste menu shown marked=%s", m_pasteMarked->isEnabled() ? "on" : "off");
    });
    // Zoom while editing (owner, 0.3.0~dev.4; K-4): −, the zoom level (Fit
    // or 100% on a click, more in its menu), + in one control.
    m_editBar->addGap();
    PaneroHeaderButton *zoom = createZoomButton(m_editBar);
    zoom->applyStyle(Qt::ToolButtonTextOnly);
    m_editBar->addWidget(new PaneroZoomGroup(m_zoomOut, zoom, m_zoomIn, m_editBar));
    m_editBar->addStretch();
    m_editTools = new PaneroSegmented(m_editBar);
    m_editTools->addOption(i18n("Adjust"), i18n("Light and color"));
    m_editTools->addOption(i18n("Crop"), i18n("Crop, straighten, rotate and flip (C)"));
    m_editTools->addOption(i18n("Resize"), i18n("The size of the saved photo"));
    m_editTools->addOption(i18n("Markup"), i18n("Arrows, shapes, text, highlighter, blur and pixelate"));
    m_editTools->setPreferredWidth(340);
    m_editBar->addWidget(m_editTools);
    connect(m_editTools, &PaneroSegmented::currentChanged, this, [this](int index) {
        m_editor->selectTool(PaneroEditorPanel::Tool(index));
    });
    connect(m_editor, &PaneroEditorPanel::toolChanged, m_editTools, [this](PaneroEditorPanel::Tool tool) {
        m_editTools->setCurrent(int(tool));
        if (tool != PaneroEditorPanel::Tool::Crop)
            m_cropOnly = false;
        if (tool == PaneroEditorPanel::Tool::Markup && qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
            // where the Markup page's controls are, for the window tests
            QTimer::singleShot(400, this, [this]() {
                QStringList places;
                const auto buttons = m_editor->findChildren<QAbstractButton *>();
                for (QAbstractButton *button : buttons) {
                    if (button->isVisible() && button->objectName().startsWith(QLatin1String("markup"))) {
                        const QPoint at = button->mapToGlobal(button->rect().center());
                        places << QStringLiteral("%1=%2,%3").arg(button->objectName()).arg(at.x()).arg(at.y());
                    }
                }
                if (auto *size = m_editor->findChild<QWidget *>(QStringLiteral("markupSize"))) {
                    const QPoint at = size->mapToGlobal(QPoint(size->width() * 5 / 6, size->height() / 2));
                    places << QStringLiteral("markupLarge=%1,%2").arg(at.x()).arg(at.y());
                }
                places.sort();
                qInfo("ui: markup panel %s", qPrintable(places.join(QLatin1Char(' '))));
            });
        }
    });
    // Markup (PH-5): the layer over the photo draws; the panel chooses
    m_markupLayer = new PaneroMarkupLayer(m_canvas);
    connect(m_markupLayer, &PaneroMarkupLayer::edited, m_editor, &PaneroEditorPanel::setMarkup);
    connect(m_markupLayer, &PaneroMarkupLayer::styleShown, m_editor, &PaneroEditorPanel::showMarkupStyle);
    connect(m_editor, &PaneroEditorPanel::markupStyleChanged, this, [this]() {
        m_markupLayer->setTool(m_editor->markupTool());
        m_markupLayer->setStyle(m_editor->markupColour(), m_editor->markupWidth());
        if (m_markupLayer->isActive())
            m_markupLayer->setFocus(Qt::OtherFocusReason);
    });
    m_editBar->addStretch();
    m_editBar->addFixed(m_cancelEdit);
    m_editBar->addPrimary(m_saveEdit);
    connect(m_cancelEdit, &QAction::triggered, this, [this]() {
        if (confirmLeave([this]() { endEdit(); }))
            endEdit();
    });

    using Group = PaneroToolHeader::Group;
    m_rotateLeft = m_toolbar->addCommand(QStringLiteral("rotate-left"), Group::Change, PaneroToolIcons::icon(QStringLiteral("object-rotate-left")),
                                         i18n("Rotate Left"));
    m_rotateRight = m_toolbar->addCommand(QStringLiteral("rotate-right"), Group::Change,
                                          PaneroToolIcons::icon(QStringLiteral("object-rotate-right")), i18n("Rotate Right"));
    // Letters exist on every keyboard layout; brackets need AltGr on many
    // (German, Hungarian…). Ctrl+L and Ctrl+R as in Gwenview (owner, V3 test).
    m_rotateLeft->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_rotateRight->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    // Edit is the bar's main button; while editing it reads Done.
    m_edit = new QAction(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("document-edit"))), i18n("Edit"), this);
    m_edit->setShortcut(QKeySequence(Qt::Key_E));
    addAction(m_edit);
    // The accent button follows the bar's text position like its neighbours.
    auto *editButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_toolbar);
    editButton->setDefaultAction(m_edit);
    editButton->follow(m_toolbar);
    m_toolbar->addWidgetCommand(QStringLiteral("edit"), Group::Change, m_edit->icon(), i18n("Edit"), editButton);
    // Crop is part of Edit mode (5.11); C stays its shortcut.
    m_crop = new QAction(PaneroToolIcons::icon(QStringLiteral("transform-crop")), i18n("Crop"), this);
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
    connect(m_canvas, &PaneroImageCanvas::cropApplied, m_editor, &PaneroEditorPanel::applyCrop);
    // Zoomed in, the edit preview is rendered in full detail (startPreview).
    connect(m_canvas, &PaneroImageCanvas::zoomChanged, this, [this]() {
        if (m_editing && !m_before) {
            ++m_previewRevision;
            startPreview();
        }
    });
    connect(m_beforeButton, &QToolButton::pressed, this, [this]() { setBefore(true); });
    connect(m_beforeButton, &QToolButton::released, this, [this]() { setBefore(false); });
    m_beforeButton->installEventFilter(this);
    connect(m_undoEdit, &QAction::triggered, m_editor, &PaneroEditorPanel::undo);
    connect(m_redoEdit, &QAction::triggered, m_editor, &PaneroEditorPanel::redo);
    connect(m_saveEdit, &QAction::triggered, this, [this]() { saveEdit(); });
    connect(m_pasteEdit, &QAction::triggered, this, [this]() {
        // the markup belongs to its photo: this photo keeps its own (PH-5), on what it was drawn on
        auto pasted = PaneroImageOps::adapt(m_previousEdit, m_previousEditSize, m_originalSize);
        pasted.markup = PaneroImageOps::withGeometryOf(m_editor->recipe(), pasted, m_originalSize).markup;
        m_editor->paste(pasted);
        m_notice->showMessage(i18n("Edits pasted from %1", m_previousEditName));
    });
    connect(m_pasteMarked, &QAction::triggered, this, &PaneroImageViewer::pasteToMarked);

    connect(&m_sourceWatcher, &QFutureWatcher<PaneroImageSave::Source>::finished, this, [this]() {
        m_inspecting = false;
        if (m_inspectionRevision != m_photoRevision) {
            if (m_canEdit && (m_editing || PaneroImageSave::isRaw(m_session->currentPath())))
                inspectSource();
            startNextRating();
            return;
        }
        m_editSource = m_sourceWatcher.result();
        m_haveSource = !m_editSource.path.isEmpty();
        updateFileActions();
        startNextRating(); // a rating waited for the inspection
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
            if (m_editing)
                m_editor->rotate(waiting % 4);
        }
        if (m_haveSource)
            resumeEdit(); // Edit waited for a RAW photo's saved edit
        else
            m_resumeTool = -1;
        if (m_editSource.hasSidecar && !m_editing) {
            ++m_previewRevision;
            startPreview();
        }
        if (m_editing)
            refreshEditor();
    });
    connect(&m_previewWatcher, &QFutureWatcher<PaneroEditPreview>::finished, this, [this]() {
        m_previewRunning = false;
        const PaneroEditPreview preview = m_previewWatcher.result();
        // The geometry stage is kept for the next tone change.
        if (!preview.geometry.isNull())
            m_previewCache = preview;
        if (m_renderingRevision != m_previewRevision) {
            startPreview();
            return;
        }
        const QImage &rendered = preview.image;
        if (rendered.isNull())
            return;
        const auto &recipe = preview.recipe;
        // The crop tool shows the whole turned photo, level.
        const QSize logicalSize = preview.crop ? PaneroImageOps::orientedSize(m_originalSize, recipe)
                                               : PaneroImageOps::outputSize(m_originalSize, recipe);
        m_editedPreview = rendered;
        if (!m_before) {
            if (m_editing)
                m_editor->setHistogramImage(rendered);
            if (m_editDisplaySize == logicalSize)
                m_canvas->replaceFrame(rendered);
            else
                m_canvas->setImage(rendered, logicalSize);
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                qInfo("ui: edit preview shown %s", preview.crop ? "level for the crop tool" : "edited");
            m_haveShown = true;
            m_shownRecipe = recipe;
            m_shownCrop = preview.crop;
            m_shownLimit = preview.limit;
            m_shownBase = preview.baseKey;
            if (m_editing)
                updateCropFrame();
        }
        m_editDisplaySize = logicalSize;
    });
    connect(&m_saveWatcher, &QFutureWatcher<PaneroImageSave::Result>::finished, this, [this]() {
        const auto outcome = m_saveWatcher.result();
        if (m_saveOptions.stageOnly && !outcome.staged.isNull()) {
            // Save a Copy (3-6): the copy is written and checked; only now a file of the same name
            // goes to the Trash and the copy takes its name.
            outcome.staged->setAutoRemove(false);
            PaneroNewFiles::place({{outcome.staged->fileName(), outcome.path}}, m_copyChoice.keepExisting, m_copyChoice.replaced, this,
                                  [this, outcome](const PaneroNewFiles::Placed &placed) {
                auto done = outcome;
                done.staged.clear();
                done.error = placed.error;
                if (!placed.files.isEmpty())
                    done.path = placed.files.first().path;
                finishSave(done);
            });
            return;
        }
        if (!m_replaceFinishing && !outcome.staged.isNull()) {
            // Replace original (7.5): a copy of the original goes to the Trash
            // first; the original's path never disappears.
            const QPointer<PaneroImageViewer> self(this);
            PaneroTrashCopy::keep({outcome.path}, [self, outcome](const QString &error) {
                if (!self)
                    return;
                if (!error.isEmpty()) {
                    auto failed = outcome;
                    failed.staged.clear();
                    failed.error = PANERO_TEXT(i18n("The original photo could not be copied to the Trash, so it was not replaced."),
                                               i18n("The original photo could not be copied to the Recycle Bin, so it was not replaced."))
                        + QLatin1Char('\n') + error;
                    self->finishSave(failed);
                    return;
                }
                self->m_replaceFinishing = true;
                const auto source = self->m_editSource;
                self->m_saveWatcher.setFuture(QtConcurrent::run([outcome, source]() { return PaneroImageSave::finishReplace(outcome, source); }));
            });
            return;
        }
        if (outcome.sourceChanged) {
            sourceChangedWhileEditing(outcome);
            return;
        }
        finishSave(outcome);
    });
}

void PaneroImageViewer::sourceChangedWhileEditing(const PaneroImageSave::Result &outcome)
{
    setSaving(false);
    m_notice->dismiss();
    m_afterSave = {};
    const QString path = m_session->currentPath();
    const QString name = QFileInfo(path).fileName();
    const bool there = QFileInfo(path).isFile();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: edit original %s", there ? "changed" : "gone");
    if (!there) {
        PaneroPopup popup(this, PaneroPopup::Error, i18n("“%1” is no longer there", name),
                          i18n("It was moved, renamed or deleted while you edited it, so nothing was saved. Your changes are still here: "
                               "put the photo back and save again."));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
        return;
    }
    // The changes were made on the old picture; on the new one they may cut or cover another part
    // (5-17): the user sees them on it before anything is saved.
    PaneroPopup popup(this, PaneroPopup::Question, i18n("“%1” was changed by another program", name),
                      i18n("Nothing was saved. Panero can show the photo as it is now with your changes on it. Look at it, then save again.")
                          + (outcome.error.isEmpty() ? QString() : QLatin1Char('\n') + outcome.error));
    popup.addButton(i18n("Show the New Photo"), QIcon(), 1, PaneroPopup::Primary);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    if (popup.run() != 1 || !m_editing || m_saving || m_session->currentPath() != path)
        return;
    m_keptEdit = m_editor->recipe();
    m_keptEditSize = m_originalSize;
    m_keptEditPath = path;
    m_keptFromLastTime = false;
    const int tool = int(m_editor->tool());
    endEdit();
    m_decoder.forget(path);
    m_strip->refreshKey(path);
    m_resumeTool = tool;
    openPhoto(m_session->current(), m_allowSlowRead);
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

void PaneroImageViewer::beginEditWhenReady()
{
    if (m_editing)
        return;
    if (m_canEdit)
        beginEdit(false);
    else
        m_resumeTool = int(PaneroEditorPanel::Tool::Adjust); // when the photo is shown
}

void PaneroImageViewer::resumeEdit()
{
    if (m_resumeTool < 0 || !m_canEdit)
        return;
    const auto tool = PaneroEditorPanel::Tool(m_resumeTool);
    m_resumeTool = -1;
    beginEdit(tool == PaneroEditorPanel::Tool::Crop);
    if (!m_editing) {
        if (m_resumeTool >= 0)
            m_resumeTool = int(tool); // it waits for the saved edit
        return;
    }
    if (tool == PaneroEditorPanel::Tool::Resize)
        m_editor->selectTool(tool);
}

void PaneroImageViewer::applyKeptEdit()
{
    if (!m_editing || !m_keptEditSize.isValid() || m_keptEditPath != m_session->currentPath())
        return;
    auto kept = PaneroImageOps::adapt(m_keptEdit, m_keptEditSize, m_originalSize);
    kept.markup = m_keptEdit.markup;
    m_keptEditSize = QSize();
    m_editor->paste(kept);
    if (m_keptFromLastTime)
        m_notice->showMessage(i18n("Your changes from last time are back. Undo (Ctrl+Z) takes them off."));
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: edit kept %s", m_keptFromLastTime ? "from last time" : "on the new photo");
}

PaneroSafeWriter::Original PaneroImageViewer::openedFile() const
{
    PaneroSafeWriter::Original file;
    file.path = QFileInfo(m_session->currentPath()).canonicalFilePath();
    file.size = m_openedBytes;
    file.modified = m_openedModified;
    return file;
}

void PaneroImageViewer::findUnsavedEdit()
{
    const QString path = m_session->currentPath();
    if (m_keptEditPath != path)
        m_keptEditSize = QSize();
    if (m_keptEditSize.isValid() || m_editing || !m_canEdit)
        return;
    const QJsonObject state = PaneroUnsaved::find(QStringLiteral("photos"), openedFile());
    PaneroEditRecipe recipe;
    if (state.isEmpty() || !PaneroImageMetadata::recipeFromText(state.value(QStringLiteral("recipe")).toString().toUtf8(), recipe))
        return;
    m_keptEdit = recipe;
    m_keptEditSize = m_originalSize;
    m_keptEditPath = path;
    m_keptFromLastTime = true;
}

void PaneroImageViewer::beginEdit(bool crop)
{
    if (!m_canEdit || m_saving)
        return;
    // A RAW photo starts with its saved edit, which is read on another thread; without it, the
    // next save would write over it (5-18).
    if (!m_editing && !m_haveSource && PaneroImageSave::isRaw(m_session->currentPath())) {
        m_resumeTool = int(crop ? PaneroEditorPanel::Tool::Crop : PaneroEditorPanel::Tool::Adjust);
        inspectSource();
        return;
    }
    stopSlideshow();
    endSimilar();
    // Edit keeps full screen but needs its panel and bars (owner, V3 test).
    setImmersive(false);
    if (!m_editing) {
        m_cropOnly = crop;
        m_editor->start(m_originalSize, m_editSource.sidecar);
        m_editor->setHistogramImage(m_baseImage);
        // Auto measures a small copy; the photo's proportions are kept.
        m_editor->setAutoSource(m_baseImage.width() > 512 || m_baseImage.height() > 512
                                    ? m_baseImage.scaled(512, 512, Qt::KeepAspectRatio, Qt::FastTransformation)
                                    : m_baseImage);
        m_editing = true;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
            qInfo("ui: image edit started");
            // where the paste button's menu arrow is, for the window tests
            QTimer::singleShot(400, this, [this]() {
                if (auto *paste = m_editBar->findChild<QToolButton *>(QStringLiteral("pasteEditButton"))) {
                    const QPoint arrow = paste->mapToGlobal(QPoint(paste->width() - 5, paste->height() / 2));
                    qInfo("ui: edit paste button=%d,%d %s", arrow.x(), arrow.y(), paste->isEnabled() ? "on" : "off");
                }
                // the tools' segments, left to right
                QStringList tools;
                const auto segments = m_editTools->findChildren<QAbstractButton *>();
                const QStringList names{QStringLiteral("adjust"), QStringLiteral("crop"), QStringLiteral("resize"), QStringLiteral("markup")};
                for (int i = 0; i < segments.size() && i < names.size(); ++i) {
                    const QPoint at = segments.at(i)->mapToGlobal(segments.at(i)->rect().center());
                    tools << QStringLiteral("%1=%2,%3").arg(names.at(i)).arg(at.x()).arg(at.y());
                }
                qInfo("ui: edit tools %s", qPrintable(tools.join(QLatin1Char(' '))));
            });
        }
        m_edit->setText(i18n("Done"));
        m_edit->setToolTip(i18n("Leave Edit (Esc)"));
        // Edit shortcuts must win over focused sliders and spin boxes, which
        // consume Ctrl+Z; filter application events only while editing (M9).
        qApp->installEventFilter(this);
        m_canvas->setWheelMode(PaneroImageCanvas::WheelMode::Scroll);
        m_editorDock->show();
        m_toolbar->hide();
        m_editBar->show();
        m_previewCache = PaneroEditPreview();
        inspectSource();
    }
    m_editor->selectCrop(crop);
    updateFileActions();
    refreshEditor();
    applyKeptEdit();
}

void PaneroImageViewer::endEdit()
{
    if (!m_editing)
        return;
    m_editing = false;
    m_unsaved->clear(); // saved, or given up
    m_edit->setText(i18n("Edit"));
    m_edit->setToolTip(i18n("Edit this photo (E)"));
    qApp->removeEventFilter(this);
    m_pasteEdit->setEnabled(false);
    m_editDisplaySize = QSize();
    m_before = false;
    m_haveShown = false;
    m_shownCrop = false;
    ++m_previewRevision;
    m_editorDock->hide();
    m_editBar->hide();
    m_toolbar->show();
    m_previewCache = PaneroEditPreview();
    m_canvas->setCropFrame({});
    m_markupLayer->setActive(false);
    m_canvas->setFitMargin(0);
    m_canvas->setWheelMode(PaneroImageCanvas::WheelMode::Browse);
    m_canvas->setImage(m_baseImage, m_originalSize);
    if (m_editSource.hasSidecar)
        startPreview();
    updateFileActions();
    if (isFullScreen())
        setImmersive(true);
}

bool PaneroImageViewer::confirmLeave(const std::function<void()> &afterSave)
{
    if (m_saving)
        return false;
    if (m_editing)
        m_markupLayer->finishTyping();
    if (!m_editing || !m_editor->dirty())
        return true;
    return saveEdit(afterSave, true);
}

bool PaneroImageViewer::editorKeyEvent(QEvent *event)
{
    if (!m_editing || !isActiveWindow() ||
        (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease))
        return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    // Enter applies the crop, unless a value is being typed.
    if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && m_editor->showingCrop() && !m_saving
        && !qobject_cast<QLineEdit *>(QApplication::focusWidget()) && !qobject_cast<QAbstractSpinBox *>(QApplication::focusWidget())) {
        if (event->type() == QEvent::KeyPress)
            m_editor->applyCrop();
        event->accept();
        return true;
    }
    // text typed into the photo (Markup) keeps its own keys, Ctrl+S saves
    const bool typing = qobject_cast<QLineEdit *>(QApplication::focusWidget())
        && QApplication::focusWidget()->objectName() == QLatin1String("markupText");
    const bool before = key->key() == Qt::Key_Backslash && !(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier))
        && !qobject_cast<QLineEdit *>(QApplication::focusWidget());
    const bool undo = key->matches(QKeySequence::Undo) && !typing;
    const bool redo = key->matches(QKeySequence::Redo) && !typing;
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
    showBeforeBadge(before);
    if (before) {
        m_haveShown = false;
        m_shownCrop = false;
        m_canvas->setCropFrame({});
        m_markupLayer->setActive(false);
        m_canvas->setFitMargin(0);
        m_canvas->setImage(m_baseImage, m_originalSize);
    } else {
        if (!m_editedPreview.isNull())
            m_canvas->setImage(m_editedPreview, m_editDisplaySize);
        refreshEditor();
    }
}

void PaneroImageViewer::showBeforeBadge(bool shown)
{
    if (!shown) {
        if (m_beforeBadge)
            m_beforeBadge->hide();
        return;
    }
    if (!m_beforeBadge) {
        m_beforeBadge = new QLabel(m_canvas);
        m_beforeBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_beforeBadge->setStyleSheet(QStringLiteral("QLabel { background: rgba(0, 0, 0, 175); color: white; border-radius: 13px;"
                                                    " padding: 5px 14px; }"));
    }
    m_beforeBadge->setText(i18n("Original photo"));
    m_beforeBadge->adjustSize();
    m_beforeBadge->move((m_canvas->width() - m_beforeBadge->width()) / 2, 14);
    m_beforeBadge->show();
    m_beforeBadge->raise();
}

void PaneroImageViewer::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        setBefore(false);
        if (m_closingBehind) { // another window has the focus
            m_closingBehind = false;
            QTimer::singleShot(0, this, [this]() { close(); });
        }
    }
}

void PaneroImageViewer::refreshEditor()
{
    if (!m_editing)
        return;
    const auto recipe = m_editor->recipe();
    const auto pixels = PaneroImageOps::outputSize(m_originalSize, recipe);
    if (m_editor->dirty()) {
        m_unsaved->keep(openedFile(), [this]() {
            return QJsonObject{{QStringLiteral("recipe"), QString::fromUtf8(PaneroImageMetadata::recipeAsText(m_editor->recipe()))}};
        });
    } else {
        m_unsaved->clear();
    }
    updateCropFrame();
    m_pasteEdit->setEnabled(!m_saving && m_previousEditSize.isValid());
    updatePasteMarked();
    m_undoEdit->setEnabled(!m_saving && m_editor->canUndo());
    m_redoEdit->setEnabled(!m_saving && m_editor->canRedo());
    m_saveEdit->setEnabled(!m_saving && m_haveSource && PaneroImageOps::savableSize(pixels));
    m_saveEdit->setToolTip(PaneroImageOps::savableSize(pixels) ? i18n("Save the edited photo (Ctrl+S)")
                                                               : i18n("Larger than 256 megapixels: crop it or make it smaller with Resize"));
    ++m_previewRevision;
    startPreview();
}

void PaneroImageViewer::updateCropFrame()
{
    // The frame waits for the level photo the crop tool draws turned, so the
    // cropped photo is never shown as if it were the whole one.
    const auto &recipe = m_editor->recipe();
    const bool crop = m_editing && m_editor->showingCrop() && !m_before && !m_saving && m_shownCrop;
    PaneroCropFrame frame;
    if (crop) {
        frame.crop = recipe.crop;
        frame.oriented = PaneroImageOps::orientedSize(m_originalSize, recipe);
        frame.straighten = recipe.straighten;
        frame.ratio = m_editor->ratio();
        frame.grid = m_editor->grid();
        frame.fineGrid = m_editor->straightening();
    }
    // The crop tool leaves room around the photo for the handles (8.2).
    m_canvas->setFitMargin(crop ? 40 : 0);
    m_canvas->setCropFrame(frame);
    updateMarkupLayer();
}

void PaneroImageViewer::updateMarkupLayer()
{
    // The layer waits for the preview without the markup, as the crop
    // frame waits for the level photo.
    const PaneroEditRecipe &shown = m_shownRecipe;
    const bool active = m_editing && m_editor->showingMarkup() && !m_before && !m_saving && m_haveShown && !m_shownCrop
        && shown.markup.isEmpty();
    if (active) {
        m_markupLayer->setFrame(PaneroImageOps::markupFrame(m_originalSize, shown, PaneroImageOps::outputSize(m_originalSize, shown)));
        m_markupLayer->setItems(m_editor->recipe().markup);
    }
    m_markupLayer->setActive(active);
}

PaneroEditRecipe PaneroImageViewer::previewRecipe(bool crop) const
{
    auto recipe = m_editing ? m_editor->recipe() : m_editSource.sidecar;
    if (crop) {
        // The crop tool shows the whole turned photo, level; the canvas
        // straightens it and draws the frame. The markup is on it, so the
        // user sees that a covered area still covers (5-4).
        recipe = PaneroImageOps::straightened(recipe, m_originalSize, 0);
        recipe.crop = QRectF(0, 0, 1, 1);
        recipe.resizeWidth = 0;
    }
    // In the Markup tool the layer draws it live over the photo (PH-5).
    if (m_editing && m_editor->showingMarkup())
        recipe.markup.clear();
    return recipe;
}

void PaneroImageViewer::startPreview()
{
    if (m_previewRunning || m_baseImage.isNull() || (!m_editing && !m_editSource.hasSidecar))
        return;
    const auto image = m_baseImage;
    const bool crop = m_editing && m_editor->showingCrop();
    const auto recipe = previewRecipe(crop);
    // Rendered at the photo area's size in device pixels (H4), at most 4096;
    // zoomed in, in full detail up to 6144 pixels a side, so 100% and
    // Sharpen show real pixels.
    // The crop tool zooms too (D-053): zoomed in, it shows the photo in detail.
    const QSize limit = !m_canvas->isFitted() ? QSize(6144, 6144) : previewBounds().boundedTo(QSize(4096, 4096));
    // Nothing to render when the photo shown is already this one (moving
    // the crop frame or the angle).
    if (m_haveShown && m_shownRecipe == recipe && m_shownCrop == crop && m_shownLimit == limit
        && m_shownBase == image.cacheKey()) {
        updateCropFrame();
        return;
    }
    m_previewRunning = true;
    m_renderingRevision = m_previewRevision;
    // A tone change reuses the turned, cropped and scaled photo (C2).
    PaneroEditPreview reuse;
    if (!m_previewCache.geometry.isNull() && m_previewCache.baseKey == image.cacheKey() && m_previewCache.crop == crop
        && m_previewCache.limit == limit && m_previewCache.recipe.sameGeometry(recipe))
        reuse = m_previewCache;
    const QSize finished = crop ? PaneroImageOps::orientedSize(m_originalSize, recipe) : PaneroImageOps::outputSize(m_originalSize, recipe);
    m_previewWatcher.setFuture(PaneroRenderEngine::instance().run([image, recipe, crop, limit, reuse, finished]() {
        PaneroEditPreview preview;
        preview.recipe = recipe;
        preview.crop = crop;
        preview.limit = limit;
        preview.baseKey = image.cacheKey();
        if (!reuse.geometry.isNull()) {
            preview.geometry = reuse.geometry;
        } else {
            // Work at about the shown size: scale the photo down first, with
            // room for the crop (the part shown is enlarged).
            const QSize oriented = recipe.turns % 2 ? image.size().transposed() : image.size();
            const QRectF part = crop ? QRectF(0, 0, 1, 1) : recipe.crop;
            const double needed = qMax(limit.width() / qMax(1.0, part.width() * oriented.width()),
                                       limit.height() / qMax(1.0, part.height() * oriented.height()));
            const double scale = qMin(1.0, needed * 1.15);
            const QImage base = scale < 1 ? image.scaled(image.size() * scale, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
            preview.geometry = PaneroImageOps::geometry(base, recipe, crop, limit);
            // Noise reduction is part of the cached stage before the tone.
            PaneroImageOps::applyNoise(preview.geometry, recipe.noise, recipe.colourNoise);
        }
        preview.image = preview.geometry;
        PaneroImageOps::applyTone(preview.image, recipe.tone);
        PaneroImageOps::applySharpen(preview.image, recipe.sharpen);
        PaneroImageOps::applyMarkup(preview.image, image.size(), recipe, crop, preview.image.width() / qMax(1.0, double(finished.width())));
        return preview;
    }));
}

void PaneroImageViewer::setSaving(bool saving)
{
    m_saving = saving;
    m_editor->setEnabled(!saving);
    m_editBar->setEnabled(!saving);
    if (saving)
        m_canvas->setCropFrame({});
    updateFileActions();
    refreshEditor();
}

bool PaneroImageViewer::saveEdit(const std::function<void()> &afterSave, bool leaving)
{
    if (!m_editing || m_saving || (!leaving && !m_saveEdit->isEnabled()))
        return false;
    m_markupLayer->finishTyping();
    setBefore(false);
    PaneroImageSave::Options options;
    const bool tooLarge = !PaneroImageOps::savableSize(PaneroImageOps::outputSize(m_originalSize, m_editor->recipe()));
    const QString blocked = tooLarge ? i18n("The edited photo would be larger than 256 megapixels, which the editor cannot save. "
                                            "Crop it or make it smaller with Resize.")
                                     : QString();
    switch (askSave(this, m_session->currentPath(), m_editSource, leaving, m_saveEdit->isEnabled(), blocked, options)) {
    case Discard:
        return true;
    case Cancel:
        return false;
    case Copy:
        saveCopy(options, afterSave);
        return false;
    case Save:
        break;
    }
    m_afterSave = afterSave;
    if (options.replace) {
        m_editSource.size = m_openedBytes;
        m_editSource.modified = m_openedModified;
    }
    setSaving(true);
    runSave(options);
    return false;
}

void PaneroImageViewer::saveCopy(const PaneroImageSave::Options &chosen, const std::function<void()> &afterSave)
{
    const bool keepMetadata = chosen.keepMetadata;
    QPointer<PaneroImageViewer> self(this);
    PaneroSavePopup::ask(this, copyRequest(m_session->currentPath(), m_editSource), [self, chosen, keepMetadata, afterSave](const PaneroSavePopup::Result &result) {
        if (!self || result.files.isEmpty() || !self->m_editing || self->m_saving)
            return;
        PaneroImageSave::Options options = chosen;
        options.path = result.files.first();
        options.format = formatForSuffix(result.suffix);
        options.keepMetadata = keepMetadata && options.format != "heic";
        options.stageOnly = true;
        self->m_copyChoice = result;
        self->setSaving(true);
        self->m_afterSave = afterSave;
        self->runSave(options);
    });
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
        PaneroMessage::error(this, i18n("“%1” could not be saved", QFileInfo(m_session->currentPath()).fileName()) + QLatin1Char('\n') + result.error);
        PaneroClosing::setLater(this, false);
        return;
    }
    PaneroClosing::setLater(this, false);

    m_previousEdit = m_editor->recipe();
    m_previousEditSize = m_originalSize;
    m_previousEditName = QFileInfo(m_session->currentPath()).fileName();
    // the photo the edit was made on and the file it went to: Paste Edit to
    // Marked Photos leaves them out (they have it)
    m_previousEditPaths = QStringList{m_session->currentPath(), result.path, QFileInfo(result.path).canonicalFilePath()};
    if (m_saveOptions.sidecar) {
        m_editSource.hasSidecar = true;
        m_editSource.sidecar = m_previousEdit;
        m_editSource.sidecarText = result.sidecarText;
    }
    m_editor->markSaved();
    m_unsaved->clear();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: image edit saved %s", qPrintable(QFileInfo(result.path).fileName()));
    // a copy saved under the photo's own name takes its place (3-6)
    const bool replaced = m_saveOptions.replace
        || (!m_saveOptions.sidecar && QFileInfo(result.path).canonicalFilePath() == QFileInfo(m_session->currentPath()).canonicalFilePath());
    if (replaced) {
        endEdit();
        m_decoder.forget(m_session->currentPath());
        m_strip->refreshKey(m_session->currentPath());
        openPhoto(m_session->current(), m_allowSlowRead);
    }
    // A copy saved next to its original joins the photos after it; one saved
    // in another folder does not, so the strip keeps showing this folder
    // (owner, V4 test). The viewer stays on the photo being edited.
    const bool copy = !replaced && !m_saveOptions.sidecar;
    const QString saved = result.path;
    const bool here = copy && QFileInfo(saved).absolutePath() == QFileInfo(m_session->currentPath()).absolutePath();
    if (here)
        addSavedCopy(saved);
    if (next)
        next();
    if (here && m_session->currentPath() != saved)
        m_notice->showMessage(i18n("Saved %1", QFileInfo(saved).fileName()), i18n("Show"), [this, saved]() {
            choosePhoto(m_session->paths().indexOf(saved));
        });
    else if (copy && !here)
        m_notice->showMessage(i18n("Saved %1 in %2", QFileInfo(saved).fileName(), QFileInfo(saved).absolutePath()));
    else
        m_notice->showMessage(i18n("Saved %1", QFileInfo(saved).fileName()));
}

void PaneroImageViewer::addSavedCopy(const QString &path)
{
    if (m_session->current() < 0 || m_session->paths().contains(path))
        return;
    m_session->insertAfter(m_session->current(), path);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: saved copy added %s", qPrintable(QFileInfo(path).fileName()));
    m_strip->setKeys(m_session->paths());
    applyRatingFilter();
    m_strip->setMarks(m_session->marks());
    m_strip->setCurrentRow(m_session->current());
    updateFileActions();
    updateStatus();
}
