/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODEFAULTPROGRAMS_H
#define PANERODEFAULTPROGRAMS_H

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

/**
 * Panero's tools as the default programs for their files (F2, D-055, TOOLS-SPEC
 * §1.5): in Settings › Desktop Integration, one switch per tool ("Open PDFs
 * with Panero PDF"). On, the tool's launcher becomes the
 * default for the MIME types its .desktop file lists, in the user's own
 * ~/.config/mimeapps.list only, and the entries that were there are
 * remembered; off puts them back (or leaves the desktop's own choice when
 * there was none). As Panero as the default file manager (D-048), nothing
 * outside the user's own configuration is changed.
 */
namespace PaneroDefaultPrograms
{
struct Program {
    QString id; ///< "photos", "pdf", "player"
    QString text; ///< the switch: "Open PDFs with Panero PDF"
    QString desktopId; ///< "io.github.norbcraft.panero.pdf.desktop"
};

/// The tools that can be default programs in this installation (their launchers are installed).
QList<Program> programs();
/// Whether the tool opens its files now, as ~/.config/mimeapps.list says: another program
/// chosen in the desktop's settings turns the switch off, Panero chosen there turns it on.
bool isEnabled(const QString &id);
/// Turns the switch for @p id on or off. Returns an error to show; empty when done.
QString setEnabled(const QString &id, bool on);
/// Once, at the first start that finds the tools (the owner's wish on 0.8.0~dev.1:
/// right after installing, photos, PDFs, videos and music open in Panero's tools):
/// the switches of Photos, Panero PDF and Panero Player that were never set are
/// turned on, so the programs they replace are remembered and come back when a
/// switch is turned off. Nothing is done again later. Photos has its own "done"
/// key (D-064 P1): it joined after dev.2, whose users had the others already.
void makeToolsDefaultOnce();
/// True while makeToolsDefaultOnce() is still to turn @p id's switch on (neither it
/// nor the user has set it): the first-start assistant shows it on.
bool madeDefaultAtFirstStart(const QString &id);
/// Records the user's answer "as it is" for @p id (the first-start assistant's
/// step confirmed without a change), so makeToolsDefaultOnce() leaves it alone.
void keep(const QString &id);
/// What opens the tool's files when it does not ("Document Viewer"); empty if unknown.
QString otherProgramName(const QString &id);

/// Whether @p desktopId is the default in @p mimeAppsFile for the first of @p types and for
/// most of them (one kind of file given to another program leaves the switch on).
bool isDefault(const QString &mimeAppsFile, const QString &desktopId, const QStringList &types);
/// The change itself, on @p mimeAppsFile: on, @p desktopId becomes the default for
/// @p types and is listed first among their applications, and @p previous gets
/// the entries it replaced ("" for none; an entry already Panero's is not
/// replaced again); off, Panero's entries go and @p previous comes back. The
/// other entries stay as they were. Returns false when the file cannot be written.
bool apply(const QString &mimeAppsFile, const QString &desktopId, const QStringList &types, bool on, QMap<QString, QString> *previous);
}

#endif // PANERODEFAULTPROGRAMS_H
