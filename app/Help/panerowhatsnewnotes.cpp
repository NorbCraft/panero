/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowhatsnewnotes.h"

#include <QStringList>

#include <algorithm>

namespace PaneroWhatsNewNotes
{
namespace
{
/// "preview13" vs "preview2": runs of digits compare as numbers, other runs as text
int compareIdentifier(const QString &a, const QString &b)
{
    int i = 0;
    int j = 0;
    while (i < a.size() && j < b.size()) {
        const bool da = a.at(i).isDigit();
        const bool db = b.at(j).isDigit();
        int ei = i;
        int ej = j;
        while (ei < a.size() && a.at(ei).isDigit() == da)
            ++ei;
        while (ej < b.size() && b.at(ej).isDigit() == db)
            ++ej;
        const QString ra = a.mid(i, ei - i);
        const QString rb = b.mid(j, ej - j);
        if (da && db) {
            const qulonglong na = ra.toULongLong();
            const qulonglong nb = rb.toULongLong();
            if (na != nb)
                return na < nb ? -1 : 1;
        } else if (da != db) {
            return da ? -1 : 1; // numbers before words (as in SemVer)
        } else {
            const int c = QString::compare(ra, rb, Qt::CaseInsensitive);
            if (c != 0)
                return c < 0 ? -1 : 1;
        }
        i = ei;
        j = ej;
    }
    if (i < a.size())
        return 1;
    if (j < b.size())
        return -1;
    return 0;
}

/// core parts: a missing part counts as 0 ("0.2" == "0.2.0");
/// pre-release parts: more parts sort later ("beta" < "beta.1")
int compareParts(const QStringList &a, const QStringList &b, bool missingIsZero)
{
    const int n = qMax(a.size(), b.size());
    for (int k = 0; k < n; ++k) {
        if (k >= a.size()) {
            if (missingIsZero && compareIdentifier(QStringLiteral("0"), b.at(k)) == 0)
                continue;
            return -1;
        }
        if (k >= b.size()) {
            if (missingIsZero && compareIdentifier(a.at(k), QStringLiteral("0")) == 0)
                continue;
            return 1;
        }
        const int c = compareIdentifier(a.at(k), b.at(k));
        if (c != 0)
            return c;
    }
    return 0;
}

void split(const QString &version, QString *core, QString *pre)
{
    QString v = normalizedVersion(version);
    const int plus = v.indexOf(QLatin1Char('+'));
    if (plus >= 0)
        v.truncate(plus);
    int cut = -1;
    for (int k = 0; k < v.size(); ++k) {
        if (v.at(k) == QLatin1Char('-') || v.at(k) == QLatin1Char('~')) {
            cut = k;
            break;
        }
    }
    *core = cut < 0 ? v : v.left(cut);
    *pre = cut < 0 ? QString() : v.mid(cut + 1);
}

int newestIndex(const QVector<Section> &sections)
{
    int best = -1;
    for (int k = 0; k < sections.size(); ++k) {
        if (best < 0 || compareVersions(sections.at(k).version, sections.at(best).version) > 0)
            best = k;
    }
    return best;
}
} // namespace

QString normalizedVersion(const QString &version)
{
    QString v = version.trimmed();
    const int space = v.indexOf(QLatin1Char(' '));
    if (space >= 0)
        v.truncate(space);
    if (v.startsWith(QLatin1Char('v')) || v.startsWith(QLatin1Char('V')))
        v.remove(0, 1);
    return v;
}

int compareVersions(const QString &a, const QString &b)
{
    QString coreA, preA, coreB, preB;
    split(a, &coreA, &preA);
    split(b, &coreB, &preB);
    const int core = compareParts(coreA.split(QLatin1Char('.')), coreB.split(QLatin1Char('.')), true);
    if (core != 0)
        return core;
    if (preA.isEmpty() || preB.isEmpty()) {
        if (preA.isEmpty() == preB.isEmpty())
            return 0;
        return preA.isEmpty() ? 1 : -1; // the release comes after its pre-releases
    }
    return compareParts(preA.split(QLatin1Char('.')), preB.split(QLatin1Char('.')), false);
}

QVector<Section> parseSections(const QString &markdown)
{
    QVector<Section> sections;
    QStringList body;
    auto finish = [&sections, &body]() {
        if (sections.isEmpty())
            return;
        while (!body.isEmpty() && body.first().trimmed().isEmpty())
            body.removeFirst();
        while (!body.isEmpty() && body.last().trimmed().isEmpty())
            body.removeLast();
        sections.last().body = body.join(QLatin1Char('\n'));
        body.clear();
    };
    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (line.startsWith(QLatin1String("## "))) {
            finish();
            body.clear();
            Section s;
            s.title = line.mid(3).trimmed();
            s.version = normalizedVersion(s.title);
            sections.append(s);
            continue;
        }
        if (!sections.isEmpty())
            body.append(line);
    }
    finish();
    // a heading that is not a version ("## Notes") is not a release section
    QVector<Section> releases;
    for (const Section &s : sections) {
        if (!s.version.isEmpty() && s.version.at(0).isDigit())
            releases.append(s);
    }
    return releases;
}

bool shouldShowAfterStart(bool newProfile, const QString &lastSeen, const QString &current)
{
    if (newProfile)
        return false;
    const QString now = normalizedVersion(current);
    if (now.isEmpty())
        return false;
    const QString last = normalizedVersion(lastSeen);
    if (last.isEmpty())
        return true; // updated from a version before What's New existed
    return compareVersions(last, now) < 0;
}

QVector<Section> newestFirst(QVector<Section> sections)
{
    std::stable_sort(sections.begin(), sections.end(), [](const Section &a, const Section &b) {
        return compareVersions(a.version, b.version) > 0;
    });
    return sections;
}

QVector<Section> sectionsSince(const QVector<Section> &sections, const QString &lastSeen)
{
    QVector<Section> result;
    const QString last = normalizedVersion(lastSeen);
    if (last.isEmpty()) {
        const int newest = newestIndex(sections);
        if (newest >= 0)
            result.append(sections.at(newest));
        return result;
    }
    for (const Section &s : sections) {
        if (compareVersions(s.version, last) > 0)
            result.append(s);
    }
    return newestFirst(result);
}

QString toMarkdown(const QVector<Section> &sections)
{
    QStringList parts;
    for (const Section &s : sections)
        parts.append(QStringLiteral("## Panero %1\n\n%2").arg(s.title, s.body));
    return parts.join(QStringLiteral("\n\n"));
}
} // namespace PaneroWhatsNewNotes
