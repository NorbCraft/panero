/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfappearance.h"

#include <KLocalizedString>

#include <QFile>
#include <QPair>
#include <QVector>

#include <algorithm>
#include <cstring>

namespace
{
/// The end of the file that is looked at: what Poppler adds is far smaller.
constexpr qint64 MaxTail = 1024 * 1024 * 1024;
constexpr int MaxDepth = 64;

QByteArray number(double value)
{
    QByteArray text = QByteArray::number(value, 'f', 3); // the C locale
    while (text.endsWith('0'))
        text.chop(1);
    if (text.endsWith('.'))
        text.chop(1);
    return text == "-0" ? QByteArray("0") : text;
}

QByteArray operators(const QPainterPath &path, const QSizeF &page)
{
    QByteArray result;
    const auto point = [&page](const QPainterPath::Element &element) { return number(element.x) + ' ' + number(page.height() - element.y) + ' '; };
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element element = path.elementAt(i);
        switch (element.type) {
        case QPainterPath::MoveToElement:
            result += point(element) + "m\n";
            break;
        case QPainterPath::LineToElement:
            result += point(element) + "l\n";
            break;
        case QPainterPath::CurveToElement:
            if (i + 2 < path.elementCount())
                result += point(element) + point(path.elementAt(i + 1)) + point(path.elementAt(i + 2)) + "c\n";
            i += 2;
            break;
        case QPainterPath::CurveToDataElement:
            break;
        }
    }
    return result;
}

QByteArray colourOf(const QColor &colour, const char *name)
{
    return number(colour.redF()) + ' ' + number(colour.greenF()) + ' ' + number(colour.blueF()) + ' ' + name + '\n';
}

// ---- reading what Poppler wrote ----------------------------------------------------

using Dictionary = QVector<QPair<QByteArray, QByteArray>>; ///< the keys without "/", the values as written

bool isSpace(char c)
{
    return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
}

bool isDelimiter(char c)
{
    return isSpace(c) || std::strchr("()<>[]{}/%", c);
}

int afterSpace(const QByteArray &data, int at)
{
    while (at < data.size() && (isSpace(data.at(at)) || data.at(at) == '%')) {
        if (data.at(at) == '%') {
            while (at < data.size() && data.at(at) != '\n' && data.at(at) != '\r')
                ++at;
        } else {
            ++at;
        }
    }
    return at;
}

/// The number at @p at; @p end gets the position after it. -1 when there is none.
qint64 numberAt(const QByteArray &data, int at, int *end)
{
    const int start = at;
    qint64 value = 0;
    while (at < data.size() && data.at(at) >= '0' && data.at(at) <= '9' && at - start < 15)
        value = value * 10 + (data.at(at++) - '0');
    *end = at;
    return at > start ? value : -1;
}

/// The end of the value that starts at @p at ("12 0 R" is one); -1 when the file is not as expected.
int endOfValue(const QByteArray &data, int at, int depth = 0)
{
    if (at < 0 || at >= data.size() || depth > MaxDepth)
        return -1;
    const char c = data.at(at);
    if (c == '(') {
        int open = 0;
        for (; at < data.size(); ++at) {
            if (data.at(at) == '\\')
                ++at;
            else if (data.at(at) == '(')
                ++open;
            else if (data.at(at) == ')' && --open == 0)
                return at + 1;
        }
        return -1;
    }
    const bool dictionary = data.mid(at, 2) == "<<";
    if (c == '<' && !dictionary) {
        const int end = data.indexOf('>', at);
        return end < 0 ? -1 : end + 1;
    }
    if (c == '[' || dictionary) {
        at += dictionary ? 2 : 1;
        for (;;) {
            at = afterSpace(data, at);
            if (dictionary ? data.mid(at, 2) == ">>" : data.mid(at, 1) == "]")
                return at + (dictionary ? 2 : 1);
            at = endOfValue(data, at, depth + 1);
            if (at < 0)
                return -1;
        }
    }
    int end = at + 1; // a name's "/" too
    while (end < data.size() && !isDelimiter(data.at(end)))
        ++end;
    int next = 0;
    if (numberAt(data, at, &next) >= 0 && next == end) {
        const int second = afterSpace(data, end);
        if (numberAt(data, second, &next) >= 0) {
            const int letter = afterSpace(data, next);
            if (letter < data.size() && data.at(letter) == 'R' && (letter + 1 >= data.size() || isDelimiter(data.at(letter + 1))))
                return letter + 1;
        }
    }
    return end;
}

bool readDictionary(const QByteArray &data, int at, Dictionary *result)
{
    at = afterSpace(data, at);
    if (data.mid(at, 2) != "<<")
        return false;
    at = afterSpace(data, at + 2);
    while (at < data.size() && data.at(at) == '/') {
        const int keyEnd = endOfValue(data, at);
        const int value = afterSpace(data, keyEnd);
        const int valueEnd = endOfValue(data, value);
        if (keyEnd < 0 || valueEnd < 0)
            return false;
        // (copies: the file is only mapped)
        result->append(qMakePair(QByteArray(data.constData() + at + 1, keyEnd - at - 1), QByteArray(data.constData() + value, valueEnd - value)));
        at = afterSpace(data, valueEnd);
    }
    return data.mid(at, 2) == ">>";
}

QByteArray valueOf(const Dictionary &dictionary, const char *key)
{
    for (const auto &entry : dictionary) {
        if (entry.first == key)
            return entry.second;
    }
    return QByteArray();
}

void setValue(Dictionary *dictionary, const char *key, const QByteArray &value)
{
    for (auto &entry : *dictionary) {
        if (entry.first == key) {
            entry.second = value;
            return;
        }
    }
    dictionary->append(qMakePair(QByteArray(key), value));
}

QByteArray written(const Dictionary &dictionary)
{
    QByteArray result = "<<";
    for (const auto &entry : dictionary)
        result += " /" + entry.first + ' ' + entry.second;
    return result + " >>";
}

struct Object {
    qint64 number = -1;
    int generation = 0;
    Dictionary dictionary;
};

/// The object whose "12 0 obj" ends before @p at, at @p word (the "obj").
bool readObject(const QByteArray &data, int word, Object *object)
{
    const auto numberBefore = [&data](int *at) -> qint64 {
        while (*at > 0 && isSpace(data.at(*at - 1)))
            --*at;
        const int end = *at;
        while (*at > 0 && data.at(*at - 1) >= '0' && data.at(*at - 1) <= '9')
            --*at;
        int ignored = 0;
        return end > *at ? numberAt(data, *at, &ignored) : -1;
    };
    int at = word;
    object->generation = int(numberBefore(&at));
    object->number = numberBefore(&at);
    object->dictionary.clear();
    return object->number > 0 && object->generation >= 0 && readDictionary(data, word + 3, &object->dictionary);
}

/// The annotation whose /NM is @p name.
bool findAnnotation(const QByteArray &data, const QByteArray &name, Object *object)
{
    // Poppler writes text as UTF-16 in hexadecimal digits
    QByteArray hexadecimal = "<feff";
    for (const char c : name)
        hexadecimal += "00" + QByteArray(1, c).toHex();
    hexadecimal += '>';
    for (const QByteArray &value : {'(' + name + ')', hexadecimal}) {
        const int found = data.lastIndexOf(value);
        for (int word = found < 0 ? -1 : data.lastIndexOf("obj", found), tries = 0; word > 0 && tries < 16; word = data.lastIndexOf("obj", word - 1), ++tries) {
            if (readObject(data, word, object))
                return valueOf(object->dictionary, "NM") == value;
        }
    }
    return false;
}
}

namespace PaneroPdfAppearance
{
QByteArray fill(const QPainterPath &path, const QColor &colour, const QSizeF &page)
{
    return colourOf(colour, "rg") + operators(path, page) + "f\n";
}

QByteArray stroke(const QPainterPath &path, const QColor &colour, double width, const QSizeF &page)
{
    return colourOf(colour, "RG") + number(width) + " w 1 J 1 j\n" + operators(path, page) + "S\n";
}

QString add(const QString &path, const QList<Look> &looks, const QList<QByteArray> &off)
{
    if (looks.isEmpty() && off.isEmpty())
        return QString();
    const QString problem =
        looks.isEmpty() ? i18n("The check boxes could not be written.") : i18n("The notes could not be written so that they are printed.");
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly))
        return problem;
    const qint64 size = file.size();
    const qint64 start = qMax(Q_INT64_C(0), size - MaxTail);
    const uchar *mapped = file.map(start, size - start);
    if (!mapped)
        return problem;
    const QByteArray data = QByteArray::fromRawData(reinterpret_cast<const char *>(mapped), int(size - start));

    // the cross-reference section Poppler ended with, a table or a stream
    int ignored = 0;
    const int startWord = data.lastIndexOf("startxref");
    const qint64 previous = startWord < 0 ? -1 : numberAt(data, afterSpace(data, startWord + 9), &ignored);
    if (previous < start || previous >= size)
        return problem;
    const int section = int(previous - start);
    Dictionary trailer;
    const bool table = data.mid(section, 4) == "xref";
    if (table) {
        const int word = data.indexOf("trailer", section);
        if (word < 0 || !readDictionary(data, word + 7, &trailer))
            return problem;
    } else {
        Object stream;
        const int word = data.indexOf("obj", section);
        if (word < 0 || word - section > 32 || !readObject(data, word, &stream) || valueOf(stream.dictionary, "Type") != "/XRef")
            return problem;
        trailer = stream.dictionary;
    }
    qint64 next = valueOf(trailer, "Size").toLongLong();
    if (next <= 0 || !valueOf(trailer, "Encrypt").isEmpty())
        return problem;

    QByteArray added = "\n";
    struct Entry {
        qint64 number, offset;
        int generation;
    };
    QVector<Entry> entries;
    const auto begin = [&](qint64 object, int generation) {
        entries.append({object, size + added.size(), generation});
        added += QByteArray::number(object) + ' ' + QByteArray::number(generation) + " obj\n";
    };
    for (const Look &look : looks) {
        Object annotation;
        if (!findAnnotation(data, look.name, &annotation))
            return problem;
        // the content stands as the page is displayed; the page's own direction is turned back
        static const char *const matrices[] = {"1 0 0 1 0 0", "0 1 -1 0 0 0", "-1 0 0 -1 0 0", "0 -1 1 0 0 0"};
        Dictionary form;
        setValue(&form, "Type", "/XObject");
        setValue(&form, "Subtype", "/Form");
        setValue(&form, "BBox",
                 '[' + number(look.box.left()) + ' ' + number(look.page.height() - look.box.bottom()) + ' ' + number(look.box.right()) + ' '
                     + number(look.page.height() - look.box.top()) + ']');
        setValue(&form, "Matrix", '[' + QByteArray(matrices[((look.turns % 4) + 4) % 4]) + ']');
        setValue(&form, "Resources", look.multiply ? "<< /ExtGState << /Marker << /Type /ExtGState /BM /Multiply >> >> >>" : "<< >>");
        const QByteArray content = (look.multiply ? QByteArray("/Marker gs\n") : QByteArray()) + look.content;
        setValue(&form, "Length", QByteArray::number(content.size()));
        const qint64 number = next++;
        begin(number, 0);
        added += written(form) + "\nstream\n" + content + "\nendstream\nendobj\n";

        setValue(&annotation.dictionary, "AP", "<< /N " + QByteArray::number(number) + " 0 R >>");
        if (look.inset > 0) {
            const QByteArray inset = ::number(look.inset);
            setValue(&annotation.dictionary, "RD", '[' + inset + ' ' + inset + ' ' + inset + ' ' + inset + ']');
        }
        begin(annotation.number, annotation.generation);
        added += written(annotation.dictionary) + "\nendobj\n";
    }
    for (const QByteArray &name : off) {
        Object box;
        if (!findAnnotation(data, name, &box))
            return problem;
        setValue(&box.dictionary, "AS", "/Off");
        begin(box.number, box.generation);
        added += written(box.dictionary) + "\nendobj\n";
    }

    const qint64 at = size + added.size();
    if (!table)
        entries.append({next++, at, 0}); // the stream lists itself
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.number < b.number; });
    setValue(&trailer, "Size", QByteArray::number(next));
    setValue(&trailer, "Prev", QByteArray::number(previous));
    const auto drop = [&trailer](const char *key) {
        trailer.erase(std::remove_if(trailer.begin(), trailer.end(), [key](const QPair<QByteArray, QByteArray> &entry) { return entry.first == key; }),
                      trailer.end());
    };
    drop("XRefStm");
    if (table) {
        added += "xref\n";
        for (const Entry &entry : qAsConst(entries)) {
            added += QByteArray::number(entry.number) + " 1\n" + QByteArray::number(entry.offset).rightJustified(10, '0') + ' '
                + QByteArray::number(entry.generation).rightJustified(5, '0') + " n \n";
        }
        added += "trailer\n" + written(trailer) + '\n';
    } else {
        QByteArray index, content;
        for (const Entry &entry : qAsConst(entries)) {
            index += QByteArray::number(entry.number) + " 1 ";
            content += '\1';
            for (int shift = 56; shift >= 0; shift -= 8)
                content += char((entry.offset >> shift) & 0xff);
            content += char((entry.generation >> 8) & 0xff);
            content += char(entry.generation & 0xff);
        }
        drop("Filter");
        drop("DecodeParms");
        setValue(&trailer, "W", "[1 8 2]");
        setValue(&trailer, "Index", '[' + index.trimmed() + ']');
        setValue(&trailer, "Length", QByteArray::number(content.size()));
        added += QByteArray::number(next - 1) + " 0 obj\n" + written(trailer) + "\nstream\n" + content + "\nendstream\nendobj\n";
    }
    added += "startxref\n" + QByteArray::number(at) + "\n%%EOF\n";

    if (!file.seek(size) || file.write(added) != added.size() || !file.flush()) {
        file.resize(size);
        return problem;
    }
    return QString();
}
}
