/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophotoeditpaste.h"
#include "panerowording.h"
#include "ImageViewer/paneroimageviewer.h"
#include "ToolKit/panerotrashcopy.h"

#include "Dialogs/paneromessage.h"
#include "Dialogs/paneropopup.h"
#include "JobMan/paneroactivity.h"
#include "JobMan/paneroundo.h"

#include <KConfigGroup>
#include <KIO/CopyJob>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QSaveFile>
#include <QtConcurrentRun>

#include <atomic>
#include <memory>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

KConfigGroup settings()
{
    return KConfigGroup(KSharedConfig::openConfig(), "Image Viewer");
}

/// A RAW's sidecar as it was before the paste, for Undo.
struct Sidecar {
    QString photo;
    QString path;
    bool existed = false;
    QByteArray bytes;
    QByteArray written; ///< what the paste wrote: anything else there by the Undo is a newer edit
};

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/// An original replaced in place; its copy is in the Trash.
struct Original {
    QString path; ///< as the viewers show it
    QString canonical; ///< as the Trash knows it
    QUrl trashed;
};

/// One photo, done on the worker (for Replace Originals up to the verified
/// staged file: the original goes to the Trash on the GUI thread first).
struct Step {
    QString path;
    QString refused; ///< "name: why"
    PaneroImageSave::Source source;
    PaneroImageSave::Result result;
    bool replace = false;
    bool sidecar = false;
    Sidecar before;
};

QString copySuffix(const QByteArray &format)
{
    if (format == "png")
        return QStringLiteral("png");
    if (format == "tiff" || format == "tif")
        return QStringLiteral("tif");
    return QStringLiteral("jpg");
}

Step prepare(const QString &path, const PaneroEditRecipe &recipe, const QSize &recipeSize, bool replace,
             const PaneroImageSave::Options &saved)
{
    Step step;
    step.path = path;
    const QString name = fileName(path);
    const auto refuse = [&step, &name](const QString &reason) {
        step.refused = i18nc("file name: reason", "%1: %2", name, reason);
        step.result.staged.clear();
        return step;
    };
    step.source = PaneroImageSave::inspect(path, false);
    if (step.source.path.isEmpty())
        return refuse(QFileInfo::exists(path) ? i18n("it is in a network or cloud folder") : i18n("it is no longer there"));
    if (step.source.several)
        return refuse(i18n("it has several pages or an animation, and only the first picture would be kept"));

    PaneroImageSave::Options options;
    options.quality = saved.quality;
    options.keepMetadata = saved.keepMetadata;
    options.removeLocation = saved.removeLocation;
    options.keepFileDate = saved.keepFileDate;
    if (replace && step.source.raw) {
        // RAW files are never changed: the edit goes to NAME.EXT.xmp (Save Edit)
        step.sidecar = true;
        options.sidecar = true;
        options.keepFileDate = false;
        options.path = path + QStringLiteral(".xmp");
        step.before.photo = path;
        step.before.path = options.path;
        QFile old(options.path);
        step.before.existed = old.exists();
        if (step.before.existed) {
            if (!old.open(QIODevice::ReadOnly))
                return refuse(i18n("its edit file %1 cannot be read", fileName(options.path)));
            step.before.bytes = old.readAll();
        }
    } else if (replace) {
        if (!step.source.canReplace)
            return refuse(step.source.replaceReason);
        step.replace = true;
        options.replace = true;
        options.path = step.source.path;
        options.format = step.source.replaceFormat;
    } else {
        // the photo's own format where Panero writes it, else JPEG (as Save a Copy)
        const QByteArray own = step.source.raw ? QByteArray() : step.source.replaceFormat;
        options.format = own.isEmpty() ? QByteArray("jpeg") : own == "tif" ? QByteArray("tiff") : own;
        const QFileInfo file(path);
        options.path = file.absolutePath() + QLatin1Char('/') + file.completeBaseName() + QStringLiteral("-edited.") + copySuffix(options.format);
    }
    step.result = PaneroImageSave::save(step.source, options, recipe, false, recipeSize);
    if (step.result.sourceChanged)
        return refuse(i18n("it was changed by another program"));
    if (!step.result.error.isEmpty())
        return refuse(QString(step.result.error).replace(QLatin1Char('\n'), QLatin1Char(' ')));
    if (step.sidecar)
        step.before.written = contentOf(step.before.path);
    return step;
}

/// @p lost: photos whose original was not found in the Trash after the paste
void undoPaste(const QStringList &copies, const QList<Original> &originals, const QList<Sidecar> &sidecars, const QStringList &lost)
{
    struct Progress {
        int pending = 1;
        int restored = 0;
        int removed = 0;
        QStringList errors;
    };
    auto progress = std::make_shared<Progress>();
    for (const QString &path : lost)
        progress->errors.append(PANERO_TEXT(i18nc("file name: reason", "%1: %2", fileName(path), i18n("its original was not found in the Trash")), i18nc("file name: reason", "%1: %2", fileName(path), i18n("its original was not found in the Recycle Bin"))));
    const auto settle = [progress]() {
        if (--progress->pending > 0)
            return;
        if (tracing())
            qInfo("ui: paste edit undone restored=%d removed=%d failed=%d", progress->restored, progress->removed,
                  int(progress->errors.size()));
        if (!progress->errors.isEmpty())
            PaneroMessage::errorList(QApplication::activeWindow(), i18n("Undo could not bring back everything:"), progress->errors,
                                     i18n("Undo Paste Edit"));
        else if (auto *viewer = qobject_cast<PaneroImageViewer *>(QApplication::activeWindow()))
            viewer->showMessage(i18n("Paste Edit undone."));
    };

    // the copies go to the Trash (nothing is deleted)
    QList<QUrl> urls;
    for (const QString &copy : copies) {
        if (QFileInfo::exists(copy))
            urls.append(QUrl::fromLocalFile(copy));
    }
    if (!urls.isEmpty()) {
        ++progress->pending;
        auto *job = KIO::trash(urls, KIO::HideProgressInfo);
        QObject::connect(job, &KJob::result, qApp, [progress, urls, settle](KJob *job) {
            for (const QUrl &url : urls) {
                if (QFileInfo::exists(url.toLocalFile()))
                    continue;
                ++progress->removed;
                PaneroImageViewer::photoRemoved(url.toLocalFile());
            }
            if (job->error())
                progress->errors.append(job->errorString());
            settle();
        });
    }
    // the originals come back; the edited versions go to the Trash first
    for (const Original &original : originals) {
        ++progress->pending;
        PaneroTrashCopy::restore(original.trashed, original.canonical, [progress, original, settle](const QString &error) {
            if (error.isEmpty()) {
                ++progress->restored;
                PaneroImageViewer::photoChanged(original.path);
            } else {
                progress->errors.append(i18nc("file name: reason", "%1: %2", fileName(original.path), error));
            }
            settle();
        });
    }
    // the sidecars as they were (one that was not there goes to the Trash)
    for (const Sidecar &sidecar : sidecars) {
        const bool there = QFileInfo::exists(sidecar.path);
        if (!sidecar.existed) {
            if (!there)
                continue;
            ++progress->pending;
            auto *job = KIO::trash(QUrl::fromLocalFile(sidecar.path), KIO::HideProgressInfo);
            QObject::connect(job, &KJob::result, qApp, [progress, sidecar, settle](KJob *job) {
                if (job->error()) {
                    progress->errors.append(i18nc("file name: reason", "%1: %2", fileName(sidecar.path), job->errorString()));
                } else {
                    ++progress->restored;
                    PaneroImageViewer::photoChanged(sidecar.photo);
                }
                settle();
            });
            continue;
        }
        const auto putBack = [progress, sidecar]() {
            QSaveFile file(sidecar.path);
            if (file.open(QIODevice::WriteOnly) && file.write(sidecar.bytes) == sidecar.bytes.size() && file.commit()) {
                ++progress->restored;
                PaneroImageViewer::photoChanged(sidecar.photo);
            } else {
                progress->errors.append(i18nc("file name: reason", "%1: %2", fileName(sidecar.path), file.errorString()));
            }
        };
        if (!there || contentOf(sidecar.path) == sidecar.written) {
            putBack();
            continue;
        }
        // edited again since: that version goes to the Trash first, as with the photos (review 1-18)
        ++progress->pending;
        PaneroTrashCopy::keep({sidecar.path}, [progress, sidecar, putBack, settle](const QString &error) {
            if (tracing())
                qInfo("ui: paste edit undo newer sidecar %s kept=%d", qPrintable(fileName(sidecar.path)), int(error.isEmpty()));
            if (error.isEmpty())
                putBack();
            else
                progress->errors.append(i18nc("file name: reason", "%1: %2", fileName(sidecar.path), error));
            settle();
        });
    }
    settle();
}

/// The work, one photo after another; deletes itself when done.
class Run : public QObject
{
public:
    Run(QWidget *window, const QStringList &paths, const PaneroEditRecipe &recipe, const QSize &recipeSize, bool replace,
        const PaneroImageSave::Options &saved)
        : QObject(qApp)
        , m_window(window)
        , m_paths(paths)
        , m_recipe(recipe)
        , m_recipeSize(recipeSize)
        , m_replace(replace)
        , m_saved(saved)
        , m_cancelled(std::make_shared<std::atomic_bool>(false))
    {
        static int runs = 0;
        m_key = QStringLiteral("photo-paste:%1").arg(++runs);
        connect(&m_watcher, &QFutureWatcher<Step>::finished, this, [this]() {
            done(m_watcher.result());
        });
        connect(&m_commit, &QFutureWatcher<Step>::finished, this, [this]() {
            committed(m_commit.result());
        });
    }

    void next()
    {
        if (*m_cancelled || m_index >= m_paths.size()) {
            finish();
            return;
        }
        PaneroActivityTransfer transfer;
        transfer.key = m_key;
        transfer.name = i18np("Pasting the edit to %1 photo", "Pasting the edit to %1 photos", m_paths.size());
        transfer.source = QStringLiteral("files");
        transfer.current = fileName(m_paths.at(m_index));
        transfer.percent = int(100 * m_index / m_paths.size());
        transfer.filesDone = m_index;
        transfer.filesTotal = m_paths.size();
        const auto cancelled = m_cancelled;
        transfer.cancel = [cancelled]() {
            *cancelled = true;
        };
        transfer.writes = true;
        PaneroActivity::self()->setTransfer(transfer);
        const QString path = m_paths.at(m_index++);
        const auto recipe = m_recipe;
        const QSize recipeSize = m_recipeSize;
        const bool replace = m_replace;
        const auto saved = m_saved;
        m_watcher.setFuture(QtConcurrent::run([path, recipe, recipeSize, replace, saved]() {
            return prepare(path, recipe, recipeSize, replace, saved);
        }));
    }

private:
    void done(const Step &step)
    {
        if (!step.refused.isEmpty()) {
            m_refused.append(step.refused);
        } else if (step.sidecar) {
            m_sidecars.append(step.before);
            m_changed.append(step.path);
            PaneroImageViewer::photoChanged(step.path);
            if (tracing())
                qInfo("ui: paste edit sidecar %s", qPrintable(fileName(step.result.path)));
        } else if (step.replace) {
            // Replace Original (7.5): a copy of the original goes to the Trash
            // first; the original's path never disappears.
            QPointer<Run> self(this);
            PaneroTrashCopy::keep({step.source.path}, [self, step](const QString &error) {
                if (!self)
                    return;
                if (!error.isEmpty()) {
                    self->m_refused.append(PANERO_TEXT(i18nc("file name: reason", "%1: %2", fileName(step.path),
                                                 i18n("the original could not be copied to the Trash, so it was not replaced (%1)", error)), i18nc("file name: reason", "%1: %2", fileName(step.path),
                                                 i18n("the original could not be copied to the Recycle Bin, so it was not replaced (%1)", error))));
                    self->next();
                    return;
                }
                self->m_commit.setFuture(QtConcurrent::run([step]() {
                    Step committed = step;
                    committed.result = PaneroImageSave::finishReplace(step.result, step.source);
                    return committed;
                }));
            });
            return;
        } else {
            m_copies.append(step.result.path);
            m_changed.append(step.result.path);
            PaneroImageViewer::photoCopied(step.path, step.result.path);
            if (tracing())
                qInfo("ui: paste edit copy %s", qPrintable(fileName(step.result.path)));
        }
        next();
    }

    void committed(const Step &step)
    {
        if (!step.result.error.isEmpty()) {
            m_refused.append(i18nc("file name: reason", "%1: %2", fileName(step.path),
                                   QString(step.result.error).replace(QLatin1Char('\n'), QLatin1Char(' '))));
        } else {
            Original original;
            original.path = step.path;
            original.canonical = step.source.path;
            m_originals.append(original);
            m_changed.append(step.path);
            PaneroImageViewer::photoChanged(step.path);
            if (tracing())
                qInfo("ui: paste edit replaced %s", qPrintable(fileName(step.path)));
        }
        next();
    }

    void finish()
    {
        PaneroActivity::self()->removeTransfer(m_key);
        if (m_originals.isEmpty()) {
            conclude();
            return;
        }
        // Undo takes the originals from the Trash: where each copy went
        QStringList kept;
        for (const Original &original : qAsConst(m_originals))
            kept.append(original.canonical);
        QPointer<Run> self(this);
        PaneroTrashCopy::find(kept, [self](const QHash<QString, QUrl> &items) {
            if (!self)
                return;
            for (Original &original : self->m_originals)
                original.trashed = items.value(original.canonical);
            self->conclude();
        });
    }

    void conclude()
    {
        const bool cancelled = *m_cancelled && m_index < m_paths.size();
        const int changed = m_changed.size();
        QList<Original> originals;
        QStringList lost;
        for (const Original &original : qAsConst(m_originals)) {
            if (original.trashed.isValid())
                originals.append(original);
            else
                lost.append(original.path);
        }
        if (tracing() && !lost.isEmpty())
            qInfo("ui: paste edit originals not found in the trash %d", int(lost.size()));
        if (tracing())
            qInfo("ui: paste edit done mode=%s copies=%d replaced=%d sidecars=%d refused=%d%s", m_replace ? "replace" : "copies",
                  int(m_copies.size()), int(m_originals.size()), int(m_sidecars.size()), int(m_refused.size()),
                  cancelled ? " cancelled" : "");

        if (changed > 0) {
            const QStringList copies = m_copies;
            const QList<Sidecar> sidecars = m_sidecars;
            const QString text = changed == 1 ? i18nc("@action undo", "Und&o: Paste Edit to %1", fileName(m_changed.first()))
                                              : i18nc("@action undo", "Und&o: Paste Edit to %1 Photos", changed);
            PaneroUndo::self()->recordCommand(text, [copies, originals, sidecars, lost]() {
                undoPaste(copies, originals, sidecars, lost);
            });
        }

        PaneroActivityEntry entry;
        entry.action = m_replace ? PaneroActivityEntry::Changed : PaneroActivityEntry::Created;
        entry.name = changed == 1 ? fileName(m_changed.first()) : i18np("%1 photo", "%1 photos", changed);
        entry.multiple = changed > 1;
        entry.source = QStringLiteral("files");
        entry.when = QDateTime::currentDateTime();
        if (changed > 0) {
            const QString folder = QFileInfo(m_changed.first()).absolutePath();
            entry.show = QUrl::fromLocalFile(changed == 1 ? m_changed.first() : folder);
            entry.where = i18nc("history: folder", "in %1", QDir(folder).dirName());
        }
        entry.result = cancelled ? PaneroActivityEntry::Canceled : changed == 0 ? PaneroActivityEntry::Failed : PaneroActivityEntry::Done;
        entry.detail = m_refused.join(QLatin1Char('\n'));
        PaneroActivity::self()->record(entry);

        if (auto *viewer = qobject_cast<PaneroImageViewer *>(m_window.data())) {
            QString message;
            if (changed == 0)
                message = i18n("The edit was not pasted.");
            else if (!m_replace)
                message = i18np("Edit pasted: %1 copy saved.", "Edit pasted: %1 copies saved.", changed);
            else
                message = i18np("Edit pasted into %1 photo; Undo (Ctrl+Z) brings the original back.",
                                "Edit pasted into %1 photos; Undo (Ctrl+Z) brings the originals back.", changed);
            if (cancelled)
                message = i18n("Stopped.") + QLatin1Char(' ') + message;
            viewer->showMessage(message);
        }
        if (!m_refused.isEmpty())
            PaneroMessage::errorList(m_window ? m_window.data() : QApplication::activeWindow(),
                                     i18np("This photo was not changed:", "These photos were not changed:", m_refused.size()), m_refused,
                                     i18n("Paste Edit"));
        deleteLater();
    }

    QPointer<QWidget> m_window;
    const QStringList m_paths;
    const PaneroEditRecipe m_recipe;
    const QSize m_recipeSize;
    const bool m_replace;
    const PaneroImageSave::Options m_saved;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QString m_key;
    int m_index = 0;
    QFutureWatcher<Step> m_watcher;
    QFutureWatcher<Step> m_commit;
    QStringList m_changed; ///< the files written: copies, replaced photos, RAWs with a new sidecar
    QStringList m_copies;
    QList<Original> m_originals;
    QList<Sidecar> m_sidecars;
    QStringList m_refused;
};
}

void PaneroPhotoEditPaste::start(QWidget *window, const QStringList &paths, const PaneroEditRecipe &recipe, const QSize &recipeSize,
                                 const QString &fromName, const PaneroImageSave::Options &saved)
{
    if (paths.isEmpty() || !recipeSize.isValid())
        return;
    QStringList names;
    for (const QString &path : paths)
        names.append(fileName(path));
    auto config = settings();
    const bool lastReplace = config.readEntry("Paste Choice", QString()) == QLatin1String("replace");
    PaneroPopup popup(window, PaneroPopup::Question,
                      i18np("Paste the edit of %2 to the marked photo?", "Paste the edit of %2 to %1 marked photos?", paths.size(), fromName),
                      PANERO_TEXT(i18n("Save Copies puts an edited copy next to each photo (“-edited” after the name); the photos stay as they are. "
                           "Replace Originals keeps the names: each original goes to the Trash first, and Undo brings them back. "
                           "RAW photos keep the edit in their .xmp file."), i18n("Save Copies puts an edited copy next to each photo (“-edited” after the name); the photos stay as they are. "
                           "Replace Originals keeps the names: each original goes to the Recycle Bin first, and Undo brings them back. "
                           "RAW photos keep the edit in their .xmp file.")));
    popup.setItems(names);
    enum { Cancel = 1, Copies, Replace };
    popup.addButton(i18n("Cancel"), QIcon(), Cancel, PaneroPopup::Cancel);
    popup.addButton(i18n("Save &Copies"), QIcon::fromTheme(QStringLiteral("document-save-as")), Copies,
                    lastReplace ? PaneroPopup::Secondary : PaneroPopup::Primary);
    popup.addButton(i18n("&Replace Originals"), QIcon::fromTheme(QStringLiteral("document-save")), Replace,
                    lastReplace ? PaneroPopup::Primary : PaneroPopup::Secondary);
    popup.setDefaultResult(lastReplace ? Replace : Copies);
    if (tracing())
        qInfo("ui: paste edit asked photos=%d default=%s", int(paths.size()), lastReplace ? "replace" : "copies");
    const int answer = popup.run();
    if (answer != Copies && answer != Replace) {
        if (tracing())
            qInfo("ui: paste edit cancelled");
        return;
    }
    const bool replace = answer == Replace;
    config.writeEntry("Paste Choice", replace ? QStringLiteral("replace") : QStringLiteral("copies"));
    config.sync();
    // the file date as chosen last in Save (a RAW's sidecar save does not set it)
    PaneroImageSave::Options options = saved;
    options.keepFileDate = config.readEntry("Save Keep File Date", false);
    if (tracing())
        qInfo("ui: paste edit started mode=%s photos=%d", replace ? "replace" : "copies", int(paths.size()));
    auto *run = new Run(window, paths, recipe, recipeSize, replace, options);
    run->next();
}
