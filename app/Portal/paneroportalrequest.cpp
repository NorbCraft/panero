/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportalrequest.h"

#include <QCoreApplication>
#include <QDBusMetaType>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMimeDatabase>
#include <QUrl>

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("PaneroPortal", text);
}

/// A variant from the bus: a QDBusArgument for a structure, else the value itself.
template<typename T>
bool fromVariant(const QVariant &variant, T *value)
{
    if (variant.canConvert<QDBusArgument>()) {
        const QDBusArgument argument = variant.value<QDBusArgument>();
        argument >> *value;
        return true;
    }
    if (variant.canConvert<T>()) {
        *value = variant.value<T>();
        return true;
    }
    return false;
}

bool sameFilter(const PaneroPortal::Filter &a, const PaneroPortal::Filter &b)
{
    if (a.name != b.name || a.rules.size() != b.rules.size())
        return false;
    for (int i = 0; i < a.rules.size(); ++i) {
        if (a.rules.at(i).type != b.rules.at(i).type || a.rules.at(i).pattern != b.rules.at(i).pattern)
            return false;
    }
    return true;
}

QList<PaneroPortal::Choice> choices(const QVariantMap &options)
{
    QList<PaneroPortal::Choice> list;
    fromVariant(options.value(QStringLiteral("choices")), &list);
    return list;
}

QString uri(const QString &path)
{
    return QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded());
}
} // namespace

namespace PaneroPortal
{
void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qDBusRegisterMetaType<FilterRule>();
    qDBusRegisterMetaType<QList<FilterRule>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
    qDBusRegisterMetaType<ChoiceOption>();
    qDBusRegisterMetaType<QList<ChoiceOption>>();
    qDBusRegisterMetaType<Choice>();
    qDBusRegisterMetaType<QList<Choice>>();
    qDBusRegisterMetaType<ChoiceAnswer>();
    qDBusRegisterMetaType<QList<ChoiceAnswer>>();
}

bool methodFromName(const QString &name, Method *method)
{
    if (name == QLatin1String("OpenFile"))
        *method = Method::OpenFile;
    else if (name == QLatin1String("SaveFile"))
        *method = Method::SaveFile;
    else if (name == QLatin1String("SaveFiles"))
        *method = Method::SaveFiles;
    else
        return false;
    return true;
}

QString methodName(Method method)
{
    switch (method) {
    case Method::OpenFile:
        return QStringLiteral("OpenFile");
    case Method::SaveFile:
        return QStringLiteral("SaveFile");
    case Method::SaveFiles:
        return QStringLiteral("SaveFiles");
    }
    return QString();
}

QString pathFromBytes(const QByteArray &bytes)
{
    QByteArray path = bytes;
    while (path.endsWith('\0'))
        path.chop(1);
    return path.isEmpty() ? QString() : QFile::decodeName(path);
}

QString qtMnemonic(const QString &gtkLabel)
{
    QString label;
    for (int i = 0; i < gtkLabel.size(); ++i) {
        const QChar c = gtkLabel.at(i);
        if (c == QLatin1Char('&')) {
            label += QLatin1String("&&");
        } else if (c == QLatin1Char('_')) {
            if (i + 1 < gtkLabel.size() && gtkLabel.at(i + 1) == QLatin1Char('_')) {
                label += QLatin1Char('_');
                ++i;
            } else {
                label += QLatin1Char('&');
            }
        } else {
            label += c;
        }
    }
    return label;
}

QStringList patterns(const Filter &filter)
{
    static QMimeDatabase mimes;
    QStringList globs;
    for (const FilterRule &rule : filter.rules) {
        if (rule.type == 0) {
            globs << rule.pattern;
            continue;
        }
        if (rule.pattern.endsWith(QLatin1String("/*"))) {
            // "image/*": every image type
            const QString prefix = rule.pattern.left(rule.pattern.size() - 1);
            for (const QMimeType &type : mimes.allMimeTypes()) {
                if (type.name().startsWith(prefix))
                    globs << type.globPatterns();
            }
            continue;
        }
        const QMimeType type = mimes.mimeTypeForName(rule.pattern);
        if (type.isValid())
            globs << type.globPatterns();
    }
    globs.removeDuplicates();
    // a filter whose types have no patterns (application/octet-stream) shows every file, never none
    if (globs.isEmpty() || globs.contains(QStringLiteral("*")))
        return QStringList();
    return globs;
}

QList<Filter> filters(const QVariantMap &options, int *current)
{
    QList<Filter> list;
    fromVariant(options.value(QStringLiteral("filters")), &list);
    int index = 0;
    Filter chosen;
    if (options.contains(QStringLiteral("current_filter")) && fromVariant(options.value(QStringLiteral("current_filter")), &chosen)) {
        index = -1;
        for (int i = 0; i < list.size() && index < 0; ++i) {
            if (sameFilter(list.at(i), chosen))
                index = i;
        }
        if (index < 0) {
            list.append(chosen);
            index = list.size() - 1;
        }
    }
    if (current)
        *current = index;
    return list;
}

QJsonObject chooserRequest(Method method, const QString &parentWindow, const QString &title, const QVariantMap &options)
{
    QJsonObject request;
    const bool folder = method == Method::OpenFile && options.value(QStringLiteral("directory")).toBool();
    QString kind = QStringLiteral("open");
    QString defaultTitle = tr("Open File");
    QString defaultAccept = tr("Open");
    if (folder) {
        kind = QStringLiteral("folder");
        defaultTitle = tr("Choose a Folder");
        defaultAccept = tr("Choose");
    } else if (method == Method::SaveFile) {
        kind = QStringLiteral("save");
        defaultTitle = tr("Save File");
        defaultAccept = tr("Save");
    } else if (method == Method::SaveFiles) {
        kind = QStringLiteral("savefiles");
        defaultTitle = tr("Save Files");
        defaultAccept = tr("Save");
    }
    request.insert(QStringLiteral("kind"), kind);
    request.insert(QStringLiteral("title"), title.trimmed().isEmpty() ? defaultTitle : title);
    const QString accept = options.value(QStringLiteral("accept_label")).toString();
    request.insert(QStringLiteral("accept"), accept.isEmpty() ? defaultAccept : qtMnemonic(accept));
    request.insert(QStringLiteral("multiple"), method == Method::OpenFile && options.value(QStringLiteral("multiple")).toBool());
    if (!parentWindow.isEmpty())
        request.insert(QStringLiteral("parent"), parentWindow);

    if (method != Method::SaveFiles && !folder) {
        int current = 0;
        const QList<Filter> list = filters(options, &current);
        QJsonArray json;
        for (const Filter &filter : list) {
            QJsonObject item;
            item.insert(QStringLiteral("name"), filter.name);
            item.insert(QStringLiteral("patterns"), QJsonArray::fromStringList(patterns(filter)));
            json.append(item);
        }
        if (!json.isEmpty()) {
            request.insert(QStringLiteral("filters"), json);
            request.insert(QStringLiteral("filter"), current);
        }
    }

    QString start = pathFromBytes(options.value(QStringLiteral("current_folder")).toByteArray());
    if (method == Method::SaveFile) {
        // a name, not a path: only the user chooses another folder than the one shown
        QString name = options.value(QStringLiteral("current_name")).toString().section(QLatin1Char('/'), -1);
        const QString file = pathFromBytes(options.value(QStringLiteral("current_file")).toByteArray());
        if (!file.isEmpty()) {
            // saving an existing file again: its folder and its name
            const QFileInfo info(file);
            start = info.absolutePath();
            name = info.fileName();
        }
        request.insert(QStringLiteral("name"), name);
    }
    if (method == Method::SaveFiles) {
        QList<QByteArray> files;
        fromVariant(options.value(QStringLiteral("files")), &files);
        QStringList names;
        for (const QByteArray &bytes : qAsConst(files)) {
            const QString name = QFileInfo(pathFromBytes(bytes)).fileName();
            if (!name.isEmpty())
                names << name;
        }
        request.insert(QStringLiteral("files"), QJsonArray::fromStringList(names));
    }
    if (!start.isEmpty())
        request.insert(QStringLiteral("folder"), start);

    QJsonArray extras;
    for (const Choice &choice : choices(options)) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), choice.id);
        item.insert(QStringLiteral("label"), choice.label);
        item.insert(QStringLiteral("value"), choice.initial);
        QJsonArray offered;
        for (const ChoiceOption &option : choice.options)
            offered.append(QJsonObject{{QStringLiteral("id"), option.id}, {QStringLiteral("label"), option.label}});
        item.insert(QStringLiteral("options"), offered);
        extras.append(item);
    }
    if (!extras.isEmpty())
        request.insert(QStringLiteral("choices"), extras);
    return request;
}

QVariantMap portalResults(Method method, const QVariantMap &options, const QJsonObject &answer)
{
    QVariantMap results;
    if (answer.value(QStringLiteral("response")).toInt() != 0)
        return results;
    QStringList uris;
    const QJsonArray paths = answer.value(QStringLiteral("paths")).toArray();
    if (method == Method::SaveFiles) {
        // one folder: the files' names in it, in the program's order
        const QString folder = paths.isEmpty() ? QString() : paths.first().toString();
        QList<QByteArray> files;
        fromVariant(options.value(QStringLiteral("files")), &files);
        for (const QByteArray &bytes : qAsConst(files)) {
            const QString name = QFileInfo(pathFromBytes(bytes)).fileName();
            if (!folder.isEmpty() && !name.isEmpty())
                uris << uri(QDir(folder).absoluteFilePath(name));
        }
    } else {
        for (const QJsonValue &path : paths)
            uris << uri(path.toString());
    }
    results.insert(QStringLiteral("uris"), uris);

    int current = 0;
    const QList<Filter> list = filters(options, &current);
    const int chosen = answer.value(QStringLiteral("filter")).toInt(-1);
    if (chosen >= 0 && chosen < list.size())
        results.insert(QStringLiteral("current_filter"), QVariant::fromValue(list.at(chosen)));

    const QList<Choice> offered = choices(options);
    if (!offered.isEmpty()) {
        QList<ChoiceAnswer> answers;
        for (const Choice &choice : offered) {
            ChoiceAnswer item;
            item.id = choice.id;
            item.value = answer.value(QStringLiteral("choices")).toObject().value(choice.id).toString(choice.initial);
            answers << item;
        }
        results.insert(QStringLiteral("choices"), QVariant::fromValue(answers));
    }
    if (method == Method::OpenFile)
        results.insert(QStringLiteral("writable"), true);
    return results;
}
} // namespace PaneroPortal

QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::FilterRule &rule)
{
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::FilterRule &rule)
{
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::Filter &filter)
{
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::Filter &filter)
{
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::ChoiceOption &option)
{
    argument.beginStructure();
    argument << option.id << option.label;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::ChoiceOption &option)
{
    argument.beginStructure();
    argument >> option.id >> option.label;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::Choice &choice)
{
    argument.beginStructure();
    argument << choice.id << choice.label << choice.options << choice.initial;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::Choice &choice)
{
    argument.beginStructure();
    argument >> choice.id >> choice.label >> choice.options >> choice.initial;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PaneroPortal::ChoiceAnswer &answer)
{
    argument.beginStructure();
    argument << answer.id << answer.value;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PaneroPortal::ChoiceAnswer &answer)
{
    argument.beginStructure();
    argument >> answer.id >> answer.value;
    argument.endStructure();
    return argument;
}
