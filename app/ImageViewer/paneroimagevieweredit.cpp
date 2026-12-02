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
#include <KSharedConfig>
#include <KConfigGroup>

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QKeyEvent>
#include <QLabel>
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
enum SaveAnswer { Cancel = QDialog::Rejected, Save = QDialog::Accepted, Discard };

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

/// Save a Copy asks for the folder and the name; the extension sets the
/// format. A copy never overwrites a file: an existing name gets a number.
bool chooseCopy(QWidget *parent, const QString &path, const PaneroImageSave::Source &source, QString *chosen, QByteArray *format)
{
    struct Kind {
        QByteArray format;
        QString filter;
        QString suffix;
    };
    const auto supported = QImageWriter::supportedImageFormats();
    QList<Kind> kinds{{"jpeg", i18n("JPEG image (*.jpg *.jpeg)"), QStringLiteral("jpg")}};
    if (!source.raw) {
        if (supported.contains("png"))
            kinds.append({"png", i18n("PNG image (*.png)"), QStringLiteral("png")});
        if (supported.contains("tiff"))
            kinds.append({"tiff", i18n("TIFF image (*.tif *.tiff)"), QStringLiteral("tif")});
        if (source.heic && supported.contains("heic"))
            kinds.append({"heic", i18n("HEIC image, without metadata (*.heic)"), QStringLiteral("heic")});
    }
    // The copy keeps the photo's own format where Panero writes it, else JPEG.
    const QByteArray own = source.raw ? QByteArray() : formatForSuffix(QString::fromLatin1(source.replaceFormat));
    int initial = 0;
    for (int i = 0; i < kinds.size(); ++i) {
        if (kinds.at(i).format == own)
            initial = i;
    }
    QStringList filters;
    for (const auto &kind : kinds)
        filters.append(kind.filter);
    QString filter = kinds.at(initial).filter;
    const QFileInfo original(path);
    QString name = original.absolutePath() + QLatin1Char('/') + original.completeBaseName() + QStringLiteral("-edited.")
        + kinds.at(initial).suffix;
    while (true) {
        name = QFileDialog::getSaveFileName(parent, i18n("Save a Copy"), name, filters.join(QStringLiteral(";;")), &filter,
                                            QFileDialog::DontConfirmOverwrite);
        if (name.isEmpty())
            return false;
        const int selected = qMax(0, filters.indexOf(filter));
        if (QFileInfo(name).suffix().isEmpty())
            name += QLatin1Char('.') + kinds.at(selected).suffix;
        const QByteArray wanted = formatForSuffix(QFileInfo(name).suffix());
        for (const auto &kind : kinds) {
            if (!wanted.isEmpty() && kind.format == wanted) {
                *chosen = name;
                *format = wanted;
                return true;
            }
        }
        QStringList names;
        for (const auto &kind : kinds)
            names.append(QLatin1Char('.') + kind.suffix);
        QMessageBox::warning(parent, i18n("Save a Copy"),
                             i18n("Panero can save this copy as %1. Choose one of these extensions.", names.join(QStringLiteral(", "))));
    }
}

/// The one save window of Edit (owner, V3 test): Replace Original, Save a
/// Copy, Cancel and, when leaving Edit, Discard Edits. Quality 100% and the
/// metadata are kept unless changed under Advanced. The default button is
/// the choice made last time (N5).
SaveAnswer askSave(QWidget *parent, const QString &path, const PaneroImageSave::Source &source, bool leaving, bool canSave,
                   PaneroImageSave::Options &options)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(i18n("Save Edited Photo"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSpacing(12);
    auto *top = new QHBoxLayout;
    top->setSpacing(14);
    auto *icon = new QLabel(&dialog);
    icon->setPixmap(QIcon::fromTheme(QStringLiteral("document-save")).pixmap(48, 48));
    icon->setAlignment(Qt::AlignTop);
    top->addWidget(icon);
    auto *texts = new QVBoxLayout;
    const QString fileName = QFileInfo(path).fileName();
    auto *question = new QLabel(i18n("Save the changes to %1?", fileName), &dialog);
    question->setTextFormat(Qt::PlainText);
    question->setWordWrap(true);
    QFont bold = question->font();
    bold.setBold(true);
    question->setFont(bold);
    auto *explanation = new QLabel(&dialog);
    explanation->setTextFormat(Qt::PlainText);
    explanation->setWordWrap(true);
    if (source.raw) {
        explanation->setText(i18n("RAW files are never changed. Save Edit keeps the changes in a small file next to the photo "
                                  "(%1.xmp); Export a Copy saves the edited photo as a JPEG.", fileName));
    } else if (source.canReplace) {
        explanation->setText(i18n("Replace Original keeps the file name and moves the original to the Trash. "
                                  "Save a Copy asks for a folder and a name."));
    } else {
        explanation->setText(source.replaceReason + QLatin1Char(' ') + i18n("Save a Copy asks for a folder and a name."));
    }
    if (!canSave)
        explanation->setText(i18n("The photo is not ready to be saved yet."));
    texts->addWidget(question);
    texts->addWidget(explanation);
    top->addLayout(texts, 1);
    layout->addLayout(top);

    // Advanced: quality and metadata, for this save only.
    auto *more = new QToolButton(&dialog);
    more->setText(i18n("Advanced"));
    more->setCheckable(true);
    more->setAutoRaise(true);
    more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more->setArrowType(Qt::RightArrow);
    layout->addWidget(more, 0, Qt::AlignLeft);
    auto *advanced = new QWidget(&dialog);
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
    advanced->hide();
    layout->addWidget(advanced);
    QObject::connect(more, &QToolButton::toggled, &dialog, [&dialog, more, advanced](bool shown) {
        more->setArrowType(shown ? Qt::DownArrow : Qt::RightArrow);
        advanced->setVisible(shown);
        dialog.adjustSize();
    });

    auto *buttons = new QHBoxLayout;
    QPushButton *discard = nullptr;
    if (leaving) {
        discard = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-delete-remove"), QIcon::fromTheme(QStringLiteral("edit-delete"))),
                                  i18n("&Discard Edits"), &dialog);
        buttons->addWidget(discard);
    }
    buttons->addStretch();
    auto *cancel = new QPushButton(QIcon::fromTheme(QStringLiteral("dialog-cancel")), i18n("Cancel"), &dialog);
    auto *copy = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save-as")),
                                 source.raw ? i18n("E&xport a Copy…") : i18n("Save a &Copy…"), &dialog);
    auto *replace = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save")),
                                    source.raw ? i18n("&Save Edit") : i18n("&Replace Original"), &dialog);
    for (auto *button : {cancel, copy, replace})
        buttons->addWidget(button);
    layout->addLayout(buttons);
    copy->setEnabled(canSave);
    replace->setEnabled(canSave && (source.raw || source.canReplace));
    if (!source.raw && !source.canReplace)
        replace->setToolTip(source.replaceReason);
    for (auto *button : {static_cast<QPushButton *>(discard), cancel, copy, replace}) {
        if (button)
            button->setAutoDefault(false);
    }
    QPushButton *preferred = viewerSettings().readEntry("Save Choice", QString()) == QLatin1String("replace") && replace->isEnabled()
        ? replace : copy->isEnabled() ? copy : cancel;
    preferred->setDefault(true);
    preferred->setFocus();

    auto finish = [&](bool replacing) {
        options.quality = quality->value();
        options.keepMetadata = metadata->isChecked() && options.format != "heic";
        options.resize = QSize();
        auto config = viewerSettings();
        config.writeEntry("Save Choice", replacing ? QStringLiteral("replace") : QStringLiteral("copy"));
        config.sync();
        dialog.done(Save);
    };
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    if (discard)
        QObject::connect(discard, &QPushButton::clicked, &dialog, [&dialog]() { dialog.done(Discard); });
    QObject::connect(replace, &QPushButton::clicked, &dialog, [&]() {
        options.sidecar = source.raw;
        options.replace = !source.raw;
        options.path = source.raw ? path + QStringLiteral(".xmp") : source.path;
        options.format = source.raw ? QByteArray() : source.replaceFormat;
        finish(true);
    });
    QObject::connect(copy, &QPushButton::clicked, &dialog, [&]() {
        QString chosen;
        QByteArray format;
        if (!chooseCopy(&dialog, path, source, &chosen, &format))
            return;
        options.sidecar = false;
        options.replace = false;
        options.path = chosen;
        options.format = format;
        finish(false);
    });
    return SaveAnswer(dialog.exec());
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
    // Letters exist on every keyboard layout; brackets need AltGr on many
    // (German, Hungarian…). Ctrl+L and Ctrl+R as in Gwenview (owner, V3 test).
    m_rotateLeft->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    m_rotateRight->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    // Edit is the bar's main button; while editing it reads Done.
    m_edit = new QAction(paneroUniformIcon(QIcon::fromTheme(QStringLiteral("document-edit"))), i18n("Edit"), this);
    m_edit->setShortcut(QKeySequence(Qt::Key_E));
    addAction(m_edit);
    // The accent button follows the bar's text position like its neighbours.
    auto *editButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_toolbar);
    editButton->setDefaultAction(m_edit);
    editButton->follow(m_toolbar);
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
    // Edit keeps full screen but needs its panel and bars (owner, V3 test).
    setImmersive(false);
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
        m_editorDock->show();
        m_editBar->show();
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
    if (isFullScreen())
        setImmersive(true);
}

bool PaneroImageViewer::confirmLeave(const std::function<void()> &afterSave)
{
    if (m_saving)
        return false;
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
    if (event->type() == QEvent::PaletteChange && m_statusDetail)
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

bool PaneroImageViewer::saveEdit(const std::function<void()> &afterSave, bool leaving)
{
    if (!m_editing || m_saving || (!leaving && !m_saveEdit->isEnabled()))
        return false;
    setBefore(false);
    PaneroImageSave::Options options;
    switch (askSave(this, m_session->currentPath(), m_editSource, leaving, m_saveEdit->isEnabled(), options)) {
    case Discard:
        return true;
    case Cancel:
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
    // A copy joins the photos next to its original, wherever it was saved;
    // the viewer stays on the photo being edited (owner, V3.1 test).
    const bool copy = !m_saveOptions.replace && !m_saveOptions.sidecar;
    if (copy)
        addSavedCopy(result.path);
    if (next)
        next();
    const QString saved = result.path;
    if (copy && m_session->currentPath() != saved)
        m_notice->showMessage(i18n("Saved %1", QFileInfo(saved).fileName()), i18n("Show"), [this, saved]() {
            choosePhoto(m_session->paths().indexOf(saved));
        });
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
    m_strip->setPhotos(m_session->paths());
    m_strip->setMarks(m_session->marks());
    m_strip->setCurrentPhoto(m_session->current());
    updateFileActions();
    updateStatus();
}
