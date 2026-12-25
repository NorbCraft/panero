/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROENGLISH_H
#define PANEROENGLISH_H

#include <QProcessEnvironment>

/**
 * The environment for a program whose text Panero reads ("OK", "FAILED", "Wrong
 * password", the names of months): it answers in English, whatever the language of the
 * desktop is (review 1-21). How file names are written stays as it is: LC_ALL=C would
 * turn an "ü" in a name into something else.
 */
inline QProcessEnvironment paneroEnglishEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString all = env.value(QStringLiteral("LC_ALL"));
    if (!all.isEmpty()) { // it wins over every other one
        env.remove(QStringLiteral("LC_ALL"));
        env.insert(QStringLiteral("LC_CTYPE"), all);
    }
    env.insert(QStringLiteral("LC_MESSAGES"), QStringLiteral("C"));
    env.insert(QStringLiteral("LC_TIME"), QStringLiteral("C"));
    return env;
}

#endif // PANEROENGLISH_H
