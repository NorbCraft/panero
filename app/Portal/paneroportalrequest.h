/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPORTALREQUEST_H
#define PANEROPORTALREQUEST_H

#include <QDBusArgument>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QVariantMap>

/**
 * Other programs' Open and Save dialogs (FM-8, D-057 FM8): the requests of
 * org.freedesktop.impl.portal.FileChooser as Panero's chooser takes them, and
 * its answers as the portal wants them. No widgets: the backend
 * (`panero-portal`) and the tests use it.
 *
 * The chooser gets one JSON object:
 *   kind      "open", "folder", "save" or "savefiles"
 *   title     the window's title ("Open File" when the program gives none)
 *   accept    the accent button ("Open", "Save"; a GTK "_" mnemonic becomes "&")
 *   multiple  more than one file (open)
 *   filters   [{name, patterns: ["*.png", …]}]; MIME types become their patterns
 *   filter    the filter chosen at the start
 *   folder    the folder to start in
 *   name      save: the name proposed
 *   files     savefiles: the names of the files to be saved
 *   choices   [{id, label, value, options: [{id, label}]}]: what the program adds to its
 *             dialog; without options a check box ("true" or "false")
 *   parent    the program's window ("x11:3a00005"), for the dialog to stay above it
 * and answers with {response: 0|1, paths: […], filter: N, choices: {id: value}}.
 */
namespace PaneroPortal
{
enum class Method {
    OpenFile,
    SaveFile,
    SaveFiles,
};

/// One rule of a filter: 0 a glob pattern, 1 a MIME type.
struct FilterRule {
    uint type = 0;
    QString pattern;
};
/// A named filter, (sa(us)) on the bus.
struct Filter {
    QString name;
    QList<FilterRule> rules;
};
/// An extra choice the program offers, (ssa(ss)s).
struct ChoiceOption {
    QString id;
    QString label;
};
struct Choice {
    QString id;
    QString label;
    QList<ChoiceOption> options;
    QString initial;
};
/// The answer to a choice, (ss).
struct ChoiceAnswer {
    QString id;
    QString value;
};

/// Registers the types above with Qt D-Bus (once, before the first call).
void registerTypes();

/// The method by its D-Bus name; false when it is none of the three.
bool methodFromName(const QString &name, Method *method);
QString methodName(Method method);

/// The chooser's request from the portal's arguments.
QJsonObject chooserRequest(Method method, const QString &parentWindow, const QString &title, const QVariantMap &options);
/// The portal's results (uris, current_filter, choices, writable) from the chooser's answer;
/// the response code is answer["response"] (0 chosen, 1 cancelled).
QVariantMap portalResults(Method method, const QVariantMap &options, const QJsonObject &answer);

/// The filters of the options ("filters"; "current_filter" is added when it is not among them),
/// and the index of the current one.
QList<Filter> filters(const QVariantMap &options, int *current);
/// A filter's glob patterns (MIME types by their globs); none means every file.
QStringList patterns(const Filter &filter);
/// A GTK label with "_" mnemonics as a Qt one with "&".
QString qtMnemonic(const QString &gtkLabel);
/// A path given as bytes ("ay", with a closing NUL).
QString pathFromBytes(const QByteArray &bytes);
}

QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::FilterRule &rule);
const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::FilterRule &rule);
QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::Filter &filter);
const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::Filter &filter);
QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::ChoiceOption &option);
const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::ChoiceOption &option);
QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::Choice &choice);
const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::Choice &choice);
QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::ChoiceAnswer &answer);
const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::ChoiceAnswer &answer);

Q_DECLARE_METATYPE(PaneroPortal::FilterRule)
Q_DECLARE_METATYPE(PaneroPortal::Filter)
Q_DECLARE_METATYPE(PaneroPortal::ChoiceOption)
Q_DECLARE_METATYPE(PaneroPortal::Choice)
Q_DECLARE_METATYPE(PaneroPortal::ChoiceAnswer)

#endif // PANEROPORTALREQUEST_H
