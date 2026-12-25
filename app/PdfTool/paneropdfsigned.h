/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFSIGNED_H
#define PANEROPDFSIGNED_H

#include "paneropdfdocument.h"

#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

class QMainWindow;
class QObject;

/**
 * The question before a digitally signed PDF is changed (Pages, Fill & Sign; review
 * 6-9): the change makes the signature invalid, so the way on that leads is a copy.
 * Asked once per file; a PDF without a digital signature goes on without a word.
 */
namespace PaneroPdfSigned
{
struct Answer {
    bool save = false; ///< false: Cancel
    QString copy; ///< the new file to write; empty: the PDF itself is changed
    bool keepExisting = false; ///< of the copy, as PaneroSavePopup's
    QStringList replaced;
};

/// Looks into @p document (opened from @p path) on a worker and asks in @p window when it
/// is signed. @p done is not called when @p context is gone.
void ask(QMainWindow *window, const QString &path, const std::shared_ptr<PaneroPdfDocument> &document, QObject *context,
         const std::function<void(const Answer &)> &done);
/// The copy at @p path carries a signature that is broken already: no more questions.
void known(const QString &path);
}

#endif // PANEROPDFSIGNED_H
