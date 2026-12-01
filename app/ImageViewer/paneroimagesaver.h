/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGESAVER_H
#define PANEROIMAGESAVER_H

#include "paneroeditrecipe.h"

#include <QDateTime>
#include <QSharedPointer>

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
    bool hasSidecar = false;
    PaneroEditRecipe sidecar;
};

struct Options {
    QString path;
    QByteArray format;
    QSize resize;
    int quality = 92;
    bool keepMetadata = true;
    bool replace = false;
    bool sidecar = false;
};

struct Result {
    QString path;
    QString error;
    QSharedPointer<QTemporaryFile> staged;
    QSharedPointer<QTemporaryFile> rollback;
    bool sourceChanged = false;
    Source currentSource;
};

Source inspect(const QString &path, bool allowSlowRead);
bool isRaw(const QString &path);
bool changed(const Source &source);
Result save(const Source &source, const Options &options, const PaneroEditRecipe &recipe, bool allowSlowRead);
Result finishReplace(Result result, const QString &trashError);
}

#endif
