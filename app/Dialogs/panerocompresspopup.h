/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCOMPRESSPOPUP_H
#define PANEROCOMPRESSPOPUP_H

#include <QMap>
#include <QString>
#include <QStringList>
#include <QUrl>

class QWidget;

/**
 * Compress (D-059 P5): the archive's name and kind, the folder, and what will happen
 * (an archive that is there is named, and the verb says Replace or Add to It). Password,
 * compression, parts and the packer's own options sit under "More options", offered only
 * for the kinds that have them.
 */
namespace PaneroCompressPopup
{
struct Answer {
    QUrl archive;                    ///< the archive to write; empty when cancelled
    QString type;                    ///< "zip", "tar.gz", …
    QMap<QString, QString> options;  ///< PackJob's extra properties
};

/// @p name: the suggested name without its extension; @p suggested: the folder offered;
/// @p current: the panel's folder (relative paths).
Answer ask(QWidget *parent, const QStringList &items, const QString &name, const QUrl &suggested, const QUrl &current);

/// The problem with a packer's extra switches ("" when they can be used).
QString switchesProblem(const QString &switches);
}

#endif // PANEROCOMPRESSPOPUP_H
