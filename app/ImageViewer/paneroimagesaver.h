/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGESAVER_H
#define PANEROIMAGESAVER_H

#include "paneroeditrecipe.h"

#include <QDateTime>
#include <QSharedPointer>

#include <functional>

class QTemporaryFile;

namespace PaneroImageSave
{
struct Source {
    QString path;
    qint64 size = -1;
    QDateTime modified;
    QByteArray replaceFormat;
    bool raw = false;
    bool heic = false;
    bool canReplace = false;
    /// Why Replace Original is not offered (empty when it is).
    QString replaceReason;
    bool hasSidecar = false;
    PaneroEditRecipe sidecar;
    QByteArray sidecarText; ///< the saved edit as it was read (a save looks whether it is still that one)
    /// A TIFF with several pages or an animation: Edit would keep only the first picture.
    bool several = false;
    /// Rotate turns the file itself (PaneroImageRotate); otherwise it opens
    /// Edit, for the reason given.
    bool rotateInPlace = false;
    QString rotateReason;
};

struct Options {
    QString path;
    QByteArray format;
    int quality = 100;
    bool keepMetadata = true;
    /// Leaves out the GPS location when keeping the metadata.
    bool removeLocation = false;
    /// The saved file gets the original's modification time.
    bool keepFileDate = false;
    bool replace = false;
    bool sidecar = false;
    /// A copy: leave it staged, checked, in Result::staged (PaneroNewFiles puts it in place).
    bool stageOnly = false;
    /// The saved size for the photo's size after the edit (never larger; photos
    /// made smaller for e-mail); empty: as the edit makes it.
    std::function<QSize(const QSize &)> resize;
};

struct Result {
    QString path;
    QString error;
    /// For Replace original and Options::stageOnly: the verified file that will take its place.
    QSharedPointer<QTemporaryFile> staged;
    bool sourceChanged = false;
    Source currentSource;
    QByteArray sidecarText; ///< the edit as written (Options::sidecar)
};

Source inspect(const QString &path, bool allowSlowRead);
bool isRaw(const QString &path);
bool changed(const Source &source);
/// @p recipeSize: the size of the photo the edit was made on (Paste Edit), so
/// its crop is fitted to this photo (PaneroImageOps::adapt); empty: made on this one.
Result save(const Source &source, const Options &options, const PaneroEditRecipe &recipe, bool allowSlowRead,
            const QSize &recipeSize = QSize());
/// Replace original, after the original was copied to the Trash: commits
/// the staged file (see commit()).
Result finishReplace(Result result, const Source &source);

/// A hidden temporary file in @p folder for staging a write; it is removed
/// unless commit() moves it into place.
QSharedPointer<QTemporaryFile> stage(const QString &folder);
/// Flushes a written file to the storage device (fsync).
bool syncFile(const QString &path);
/// The last steps of every in-place write (dev/REVIEW-2026-12.md 7.5). The
/// staged file must be complete and verified. Flushes it to disk, checks that
/// the original has not changed since @p source was read, gives the staged
/// file the original's permissions and extended attributes (tags, ratings),
/// renames it over the original in one step and flushes the folder. The
/// original's path never disappears; on failure the original is untouched.
/// Returns an error message, or an empty string on success.
QString commit(QTemporaryFile &staged, const Source &source, bool *sourceChanged = nullptr);
}

#endif
