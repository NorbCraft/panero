/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PdfTool/paneropdfdocument.h"
#include "../app/PdfTool/paneropdffill.h"
#include "../dev/fixtures/panerofixtureform.h"
#include "panerotestwindows.h"

#include <KLocalizedString>

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>
#include <thread>

using Field = PaneroPdfDocument::FormField;
using Note = PaneroPdfDocument::Note;

namespace
{
bool near(qreal a, qreal b, qreal tolerance = 0.01)
{
    return qAbs(a - b) < tolerance;
}

QString describe(const QRectF &r)
{
    return QStringLiteral("%1,%2 %3x%4").arg(r.x(), 0, 'f', 3).arg(r.y(), 0, 'f', 3).arg(r.width(), 0, 'f', 3).arg(r.height(), 0, 'f', 3);
}

/// The pixel of @p image at the normalized point @p at.
QColor at(const QImage &image, qreal x, qreal y)
{
    return image.pixelColor(qBound(0, int(x * image.width()), image.width() - 1), qBound(0, int(y * image.height()), image.height() - 1));
}

bool isWhite(const QColor &colour)
{
    return colour.red() > 230 && colour.green() > 230 && colour.blue() > 230;
}

bool isRed(const QColor &colour)
{
    return colour.red() > 180 && colour.green() < 100 && colour.blue() < 100;
}

bool isBlue(const QColor &colour)
{
    return colour.blue() > 180 && colour.red() < 100 && colour.green() < 100;
}

QString name(const QColor &colour)
{
    return colour.name();
}

Field byName(const QList<Field> &fields, const QString &name, int index = 0)
{
    for (const Field &field : fields) {
        if (field.name == name && index-- == 0)
            return field;
    }
    return Field();
}
}

class PaneroPdfFillTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString m_form;
    QString m_qpdf;

    std::shared_ptr<PaneroPdfDocument> open(const QString &path)
    {
        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
        auto document = PaneroPdfDocument::open(path, QByteArray(), &status);
        return status == PaneroPdfDocument::Status::Ok ? document : nullptr;
    }

    static bool run(const QString &program, const QStringList &arguments, const QString &output = QString(), int most = 3)
    {
        QProcess process;
        process.setProgram(program);
        process.setArguments(arguments);
        if (!output.isEmpty())
            process.setStandardOutputFile(output);
        process.start();
        const bool ended = process.waitForFinished(30000) && process.exitStatus() == QProcess::NormalExit;
        // Poppler 26 writes the length of a font that it embeds twice, the right one last
        const QByteArray errors = process.readAllStandardError();
        QByteArray others;
        for (const QByteArray &line : errors.split('\n')) {
            if (line.startsWith("WARNING") && !line.contains("duplicated key /Length"))
                others += line;
        }
        // (qpdf 3: with warnings, here about the form's fields)
        const bool fine = ended && (process.exitCode() == 0 || process.exitCode() == most || (process.exitCode() == 3 && errors.contains("WARNING") && others.isEmpty()));
        if (!fine)
            qWarning("%s ended with %d: %s", qPrintable(program), process.exitCode(), errors.constData());
        return fine;
    }

    static int redPixels(const QImage &image)
    {
        int count = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                count += qRed(image.pixel(x, y)) > 180 && qGreen(image.pixel(x, y)) < 100 && qBlue(image.pixel(x, y)) < 100 ? 1 : 0;
        }
        return count;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("panero");
        QVERIFY(m_dir.isValid());
        m_form = m_dir.filePath(QStringLiteral("form.pdf"));
        QFile file(m_form);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(paneroFormPdf());
        file.close();
        m_qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    }

    void readsTheFields()
    {
        const auto document = open(m_form);
        QVERIFY(document);
        QCOMPARE(document->pageCount(), 2);
        const QList<Field> fields = document->formFields(0);
        QCOMPARE(fields.size(), 7);

        const Field name = byName(fields, QStringLiteral("name"));
        QCOMPARE(name.kind, Field::Kind::Text);
        QCOMPARE(name.text, QStringLiteral("Ada"));
        QCOMPARE(name.label, QStringLiteral("Your name"));
        QVERIFY(!name.multiline);
        // [72 680 300 700] on a 612 x 792 page, from the top
        QVERIFY2(near(name.area.x(), 72 / 612.0) && near(name.area.y(), 92 / 792.0) && near(name.area.width(), 228 / 612.0)
                     && near(name.area.height(), 20 / 792.0),
                 qPrintable(describe(name.area)));

        QVERIFY(byName(fields, QStringLiteral("address")).multiline);
        const Field agree = byName(fields, QStringLiteral("agree"));
        QCOMPARE(agree.kind, Field::Kind::CheckBox);
        QVERIFY(!agree.checked);

        const Field small = byName(fields, QStringLiteral("size"), 0);
        const Field medium = byName(fields, QStringLiteral("size"), 1);
        QCOMPARE(small.kind, Field::Kind::Radio);
        QCOMPARE(medium.kind, Field::Kind::Radio);
        QVERIFY(small.group.contains(medium.id));
        QVERIFY(medium.group.contains(small.id));

        const Field country = byName(fields, QStringLiteral("country"));
        QCOMPARE(country.kind, Field::Kind::ComboBox);
        QCOMPARE(country.choices, QStringList({QStringLiteral("Austria"), QStringLiteral("Hungary"), QStringLiteral("Slovenia")}));
        QCOMPARE(country.chosen, QList<int>({1}));
        const Field colours = byName(fields, QStringLiteral("colours"));
        QCOMPARE(colours.kind, Field::Kind::ListBox);
        QCOMPARE(colours.choices.size(), 3);

        // page 2 is turned: the field is where it shows, tall and narrow
        const QList<Field> turned = document->formFields(1);
        QCOMPARE(turned.size(), 1);
        const QRectF area = turned.first().area;
        QVERIFY2(near(area.x(), 100 / 792.0) && near(area.y(), 100 / 612.0) && near(area.width(), 20 / 792.0) && near(area.height(), 200 / 612.0),
                 qPrintable(describe(area)));
        QVERIFY(document->formFields(2).isEmpty());
    }

    void writesTheValues()
    {
        const auto document = open(m_form);
        QVERIFY(document);
        const QList<Field> fields = document->formFields(0);
        PaneroPdfDocument::Changes changes;
        PaneroPdfDocument::FieldValue value;
        value.text = QStringLiteral("Grace Hopper");
        changes.fields.insert(byName(fields, QStringLiteral("name")).id, value);
        value.text = QStringLiteral("1 Main Street\nArlington");
        changes.fields.insert(byName(fields, QStringLiteral("address")).id, value);
        value = PaneroPdfDocument::FieldValue();
        value.checked = true;
        changes.fields.insert(byName(fields, QStringLiteral("agree")).id, value);
        changes.fields.insert(byName(fields, QStringLiteral("size"), 1).id, value);
        value = PaneroPdfDocument::FieldValue();
        value.chosen = {2};
        changes.fields.insert(byName(fields, QStringLiteral("country")).id, value);
        value.chosen = {0, 2};
        changes.fields.insert(byName(fields, QStringLiteral("colours")).id, value);
        value = PaneroPdfDocument::FieldValue();
        value.text = QStringLiteral("turned");
        changes.fields.insert(document->formFields(1).first().id, value);

        const QByteArray before = paneroFormPdf();
        const QString target = m_dir.filePath(QStringLiteral("filled.pdf"));
        QCOMPARE(PaneroPdfFill::write(m_form, changes, {}, target, m_qpdf), QString());

        // the original is as it was
        QFile original(m_form);
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(original.readAll(), before);

        const auto filled = open(target);
        QVERIFY(filled);
        const QList<Field> after = filled->formFields(0);
        QCOMPARE(byName(after, QStringLiteral("name")).text, QStringLiteral("Grace Hopper"));
        QCOMPARE(byName(after, QStringLiteral("address")).text, QStringLiteral("1 Main Street\nArlington"));
        QVERIFY(byName(after, QStringLiteral("agree")).checked);
        QVERIFY(!byName(after, QStringLiteral("size"), 0).checked);
        QVERIFY(byName(after, QStringLiteral("size"), 1).checked);
        QCOMPARE(byName(after, QStringLiteral("country")).chosen, QList<int>({2}));
        QCOMPARE(byName(after, QStringLiteral("colours")).chosen, QList<int>({0, 2}));
        QCOMPARE(filled->formFields(1).first().text, QStringLiteral("turned"));
        // the value shows on the page (the field's appearance was made)
#ifdef Q_OS_WIN
        if (PaneroTestWindows::isWine())
            QSKIP("Wine has no font for a PDF's Helvetica");
#endif
        const QImage page = filled->render(0, 72);
        bool dark = false;
        for (int x = 74; x < 200 && !dark; ++x)
            dark = qGray(page.pixel(x, 102)) < 128;
        QVERIFY(dark);
    }

    void refusesWhatItCannotWrite()
    {
        PaneroPdfDocument::Changes changes;
        QVERIFY(!PaneroPdfFill::write(m_form, changes, {}, m_dir.filePath(QStringLiteral("none.pdf")), m_qpdf).isEmpty());
        PaneroPdfDocument::FieldValue value;
        value.text = QStringLiteral("x");
        changes.fields.insert(987654, value); // no such field
        QVERIFY(!PaneroPdfFill::write(m_form, changes, {}, m_dir.filePath(QStringLiteral("none.pdf")), m_qpdf).isEmpty());
        changes.fields.clear();
        Note note;
        note.page = 0;
        note.kind = Note::Kind::Rectangle;
        note.points = {QPointF(0.1, 0.1), QPointF(0.2, 0.2)};
        changes.notes << note;
        QVERIFY(!PaneroPdfFill::write(m_form, changes, {}, m_form, m_qpdf).isEmpty()); // over itself
    }

    void addsNotesWhereTheyShow()
    {
        PaneroPdfDocument::Changes changes;
        Note rectangle;
        rectangle.page = 0;
        rectangle.kind = Note::Kind::Rectangle;
        rectangle.colour = Qt::red;
        rectangle.width = 3;
        rectangle.points = {QPointF(0.55, 0.1), QPointF(0.9, 0.3)};
        rectangle.text = QStringLiteral("check this");
        changes.notes << rectangle;
        Note highlight;
        highlight.page = 0;
        highlight.kind = Note::Kind::Highlight;
        highlight.boxes = {QRectF(0.55, 0.4, 0.3, 0.03), QRectF(0.55, 0.44, 0.2, 0.03)};
        changes.notes << highlight;
        Note arrow;
        arrow.page = 0;
        arrow.kind = Note::Kind::Arrow;
        arrow.colour = Qt::red;
        arrow.points = {QPointF(0.55, 0.6), QPointF(0.85, 0.6)};
        changes.notes << arrow;
        Note ellipse;
        ellipse.page = 0;
        ellipse.kind = Note::Kind::Ellipse;
        ellipse.colour = Qt::red;
        ellipse.points = {QPointF(0.55, 0.7), QPointF(0.85, 0.8)};
        changes.notes << ellipse;
        Note sticky;
        sticky.page = 0;
        sticky.kind = Note::Kind::Note;
        sticky.points = {QPointF(0.9, 0.9)};
        sticky.text = QStringLiteral("A note");
        changes.notes << sticky;
        Note text;
        text.page = 0;
        text.kind = Note::Kind::Text;
        text.colour = Qt::red;
        text.width = 3;
        text.points = {QPointF(0.55, 0.85)};
        text.text = QStringLiteral("WWWW");
        changes.notes << text;
        // on the turned page, as it shows
        Note turned = rectangle;
        turned.page = 1;
        turned.points = {QPointF(0.6, 0.6), QPointF(0.9, 0.9)};
        changes.notes << turned;

        const QString target = m_dir.filePath(QStringLiteral("notes.pdf"));
        QCOMPARE(PaneroPdfFill::write(m_form, changes, {}, target, m_qpdf), QString());
        const auto document = open(target);
        QVERIFY(document);
        const QImage page = document->render(0, 72);
        // the rectangle's left side, not its inside
        QVERIFY2(isRed(at(page, 0.55 + 1.5 / 612, 0.2)), qPrintable(name(at(page, 0.55 + 1.5 / 612, 0.2))));
        QVERIFY(isWhite(at(page, 0.72, 0.2)));
        // the highlight: yellow
        const QColor yellow = at(page, 0.6, 0.415);
        QVERIFY2(yellow.red() > 200 && yellow.green() > 160 && yellow.blue() < 120, qPrintable(name(yellow)));
        QVERIFY(isWhite(at(page, 0.8, 0.455))); // the second line is shorter
        QVERIFY2(isRed(at(page, 0.7, 0.6)), qPrintable(name(at(page, 0.7, 0.6))));
        QVERIFY(isRed(at(page, 0.7, 0.7))); // on the line the user drew, as in the preview
        QVERIFY(isWhite(at(page, 0.7, 0.75)));
        // the text's letters are red somewhere in its box
        bool red = false;
        for (int x = int(0.55 * page.width()); x < int(0.65 * page.width()) && !red; ++x) {
            for (int y = int(0.85 * page.height()); y < int(0.85 * page.height()) + 24 && !red; ++y)
                red = isRed(page.pixelColor(x, y));
        }
        QVERIFY(red);

        const QImage rotated = document->render(1, 72);
        QCOMPARE(rotated.width() > rotated.height(), true);
        QVERIFY2(isRed(at(rotated, 0.6 + 1.5 / 792, 0.75)), qPrintable(name(at(rotated, 0.6 + 1.5 / 792, 0.75))));
        QVERIFY(isWhite(at(rotated, 0.75, 0.75)));
        QVERIFY(isWhite(at(rotated, 0.1 + 1.5 / 792, 0.25))); // not where the unturned page would put it
    }

    /// 6-1: notes need an appearance of their own, or paper (and some readers) show none of them.
    void notesArePrinted()
    {
        const QString filter = QStringLiteral("/usr/lib/cups/filter/pdftopdf");
        if (m_qpdf.isEmpty())
            QSKIP("qpdf is not installed");
        const QString compact = m_dir.filePath(QStringLiteral("compact.pdf")); // a cross-reference stream, objects packed
        QVERIFY(run(m_qpdf, {QStringLiteral("--object-streams=generate"), m_form, compact}));
        const QList<Note::Kind> kinds{Note::Kind::Highlight, Note::Kind::Note, Note::Kind::Arrow, Note::Kind::Rectangle, Note::Kind::Ellipse, Note::Kind::Text};
        for (const QString &source : {m_form, compact}) {
            for (const Note::Kind kind : kinds) {
                Note note;
                note.page = 1;
                note.kind = kind;
                note.colour = Qt::red;
                note.points = {QPointF(0.5, 0.6), QPointF(0.8, 0.8)};
                note.boxes = {QRectF(0.5, 0.6, 0.3, 0.05)};
                note.text = kind == Note::Kind::Text ? QString::fromUtf8("Grüße, őszi 5 €\nsecond line") : QStringLiteral("obj << (");
                note.width = 3;
                PaneroPdfDocument::Changes changes;
                changes.notes << note;
                const QString target = m_dir.filePath(QStringLiteral("print.pdf"));
                QFile::remove(target);
                QCOMPARE(PaneroPdfFill::write(source, changes, {}, target, m_qpdf), QString());
                const QByteArray what = QByteArray("kind ") + QByteArray::number(int(kind)) + (source == compact ? " compact" : "");
                QVERIFY2(run(m_qpdf, {QStringLiteral("--check"), target}, QString(), 0), what);
                // only what was added, nothing before it changed
                QFile before(source), after(target);
                QVERIFY(before.open(QIODevice::ReadOnly) && after.open(QIODevice::ReadOnly));
                QCOMPARE(after.read(before.size()), before.readAll());
                const int shown = redPixels(open(target)->render(1, 144));
                QVERIFY2(shown > 200, what + ": " + QByteArray::number(shown));
                // as printed: only what has an appearance is left
                const QString printed = m_dir.filePath(QStringLiteral("printed.pdf"));
                QVERIFY2(run(m_qpdf, {QStringLiteral("--flatten-annotations=print"), target, printed}), what);
                const int flat = redPixels(open(printed)->render(1, 144));
                QVERIFY2(qAbs(flat - shown) <= shown / 10, what + ": " + QByteArray::number(shown) + " shown, " + QByteArray::number(flat) + " printed");
                if (QFileInfo::exists(filter) && source == m_form) {
                    QFile::remove(printed);
                    QVERIFY(run(filter, {QStringLiteral("1"), QStringLiteral("u"), QStringLiteral("t"), QStringLiteral("1"), QString(), target}, printed));
                    const int paper = redPixels(open(printed)->render(1, 144));
                    QVERIFY2(qAbs(paper - shown) <= shown / 10, what + ": " + QByteArray::number(shown) + " shown, " + QByteArray::number(paper) + " on paper");
                }
            }
        }
    }

    void keepsTheProtection_data()
    {
        QTest::addColumn<QStringList>("protection");
        QTest::newRow("40 bit") << QStringList{QStringLiteral("40"), QStringLiteral("--print=n")};
        QTest::newRow("128 bit") << QStringList{QStringLiteral("128"), QStringLiteral("--print=none")};
        QTest::newRow("256 bit") << QStringList{QStringLiteral("256"), QStringLiteral("--print=none")};
    }

    /// Opens without a password, but may not be printed (or copied, …): the usual form of an
    /// office. The notes, values and signatures go in, the protection stays.
    void keepsTheProtection()
    {
        if (m_qpdf.isEmpty())
            QSKIP("qpdf is not installed");
        QFETCH(QStringList, protection);
        const QString source = m_dir.filePath(QStringLiteral("protected.pdf")), target = m_dir.filePath(QStringLiteral("filled-protected.pdf"));
        const QString words = m_dir.filePath(QStringLiteral("words.txt")), printed = m_dir.filePath(QStringLiteral("printed-protected.pdf"));
        const auto show = [&](const QString &file, const QString &password) {
            if (!run(m_qpdf, {QStringLiteral("--password=") + password, QStringLiteral("--show-encryption"), file}, words))
                return QByteArray();
            QFile read(words);
            return read.open(QIODevice::ReadOnly) ? read.readAll() : QByteArray();
        };
        QVERIFY(run(m_qpdf, QStringList{QStringLiteral("--allow-weak-crypto"), QStringLiteral("--encrypt"), QString(), QStringLiteral("owner")}
                        + protection + QStringList{QStringLiteral("--"), m_form, source}));
        const QByteArray before = show(source, QString());
        QVERIFY(before.contains("not allowed"));

        PaneroPdfDocument::Changes changes;
        Note note;
        note.page = 1;
        note.kind = Note::Kind::Rectangle;
        note.colour = Qt::red;
        note.points = {QPointF(0.5, 0.6), QPointF(0.8, 0.8)};
        note.width = 3;
        changes.notes << note;
        for (const Field &field : open(source)->formFields(0)) {
            if (field.kind == Field::Kind::Text && !field.readOnly && changes.fields.isEmpty()) {
                PaneroPdfDocument::FieldValue value;
                value.text = QString::fromUtf8("Szabó");
                changes.fields.insert(field.id, value);
            }
        }
        QCOMPARE(changes.fields.size(), 1);
        QImage name(200, 80, QImage::Format_ARGB32);
        name.fill(Qt::blue);
        for (const bool sign : {false, true}) {
            QFile::remove(target);
            QList<PaneroPdfFill::Signature> signatures;
            if (sign) {
                PaneroPdfFill::Signature signature;
                signature.page = 1;
                signature.area = QRectF(0.1, 0.1, 0.2, 0.05);
                signature.image = name;
                signatures << signature;
            }
            QCOMPARE(PaneroPdfFill::write(source, changes, signatures, target, m_qpdf), QString());
            QCOMPARE(show(target, QString()), before);
            QVERIFY(show(target, QStringLiteral("owner")).contains("owner password"));
            const auto written = open(target);
            QVERIFY(written && written->isEncrypted());
            const QImage page = written->render(1, 144);
            const int shown = redPixels(page);
            QVERIFY(shown > 200);
            QCOMPARE(isBlue(at(page, 0.2, 0.125)), sign);
            QVERIFY(run(m_qpdf, {QStringLiteral("--decrypt"), QStringLiteral("--flatten-annotations=print"), target, printed}));
            QVERIFY(qAbs(redPixels(open(printed)->render(1, 144)) - shown) <= shown / 10);
        }
        // without qpdf Panero says so and writes nothing
        QFile::remove(target);
        QVERIFY(PaneroPdfFill::write(source, changes, {}, target, QString()).contains(QLatin1String("qpdf")));
        QVERIFY(!QFile::exists(target));
    }

    /// 6-2: text on a turned page stands upright, in one line, as the user typed it.
    void textStandsUprightOnTurnedPages()
    {
        if (m_qpdf.isEmpty())
            QSKIP("qpdf is not installed");
        const QString blank = m_dir.filePath(QStringLiteral("blank.pdf"));
        {
            QPdfWriter writer(blank);
            writer.setPageSize(QPageSize(QPageSize::A4));
            QPainter painter(&writer);
        }
        QImage upright;
        for (const int turn : {0, 90, 180, 270}) {
            const QString source = m_dir.filePath(QStringLiteral("turned-%1.pdf").arg(turn));
            QVERIFY(run(m_qpdf, {blank, QStringLiteral("--rotate=+%1").arg(turn), source}));
            const QSizeF size = open(source)->pageSize(0);
            QCOMPARE(size.width() > size.height(), turn % 180 == 90);
            Note text;
            text.page = 0;
            text.kind = Note::Kind::Text;
            text.colour = Qt::red;
            text.points = {QPointF(100 / size.width(), 100 / size.height())};
            text.text = QStringLiteral("Name: Grace Hopper");
            PaneroPdfDocument::Changes changes;
            changes.notes << text;
            const QString target = m_dir.filePath(QStringLiteral("typed-%1.pdf").arg(turn));
            QCOMPARE(PaneroPdfFill::write(source, changes, {}, target, m_qpdf), QString());
            const QImage page = open(target)->render(0, 144);
            const QImage typed = page.copy(190, 190, 400, 60).convertToFormat(QImage::Format_RGB32);
            const int ink = redPixels(typed);
            QVERIFY2(ink > 200 && ink == redPixels(page), qPrintable(QStringLiteral("%1°: %2 of %3").arg(turn).arg(ink).arg(redPixels(page))));
            if (turn == 0) {
                upright = typed;
                continue;
            }
            int different = 0;
            for (int y = 0; y < typed.height(); ++y) {
                for (int x = 0; x < typed.width(); ++x)
                    different += qAbs(qGreen(typed.pixel(x, y)) - qGreen(upright.pixel(x, y))) > 128 ? 1 : 0;
            }
            QVERIFY2(different < ink / 4, qPrintable(QStringLiteral("%1°: %2 pixels differ of %3").arg(turn).arg(different).arg(ink)));
        }
    }

    void signsOnTurnedPages()
    {
        if (m_qpdf.isEmpty())
            QSKIP("qpdf is not installed");
        QImage ink(400, 160, QImage::Format_ARGB32);
        ink.fill(Qt::transparent);
        QPainter painter(&ink);
        painter.fillRect(QRect(0, 0, 400, 160), QColor(0, 0, 255));
        painter.end();

        PaneroPdfFill::Signature first;
        first.page = 0;
        first.area = QRectF(0.5, 0.8, 0.3, 0.06);
        first.image = ink;
        PaneroPdfFill::Signature turned;
        turned.page = 1;
        turned.area = QRectF(0.1, 0.7, 0.3, 0.15);
        turned.image = ink;

        // with a value, so both steps run
        const auto document = open(m_form);
        PaneroPdfDocument::Changes changes;
        PaneroPdfDocument::FieldValue value;
        value.text = QStringLiteral("Signed");
        changes.fields.insert(document->formFields(1).first().id, value);

        const QString target = m_dir.filePath(QStringLiteral("signed.pdf"));
        QCOMPARE(PaneroPdfFill::write(m_form, changes, {first, turned}, target, m_qpdf), QString());
        const auto signedDocument = open(target);
        QVERIFY(signedDocument);
        QCOMPARE(signedDocument->formFields(1).first().text, QStringLiteral("Signed"));
        QCOMPARE(signedDocument->formFields(0).size(), 7); // the form is still a form

        const QImage page = signedDocument->render(0, 72);
        QVERIFY2(isBlue(at(page, 0.65, 0.83)), qPrintable(name(at(page, 0.65, 0.83))));
        QVERIFY(isWhite(at(page, 0.65, 0.75)));
        const QImage rotated = signedDocument->render(1, 72);
        QVERIFY2(isBlue(at(rotated, 0.25, 0.775)), qPrintable(name(at(rotated, 0.25, 0.775))));
        QVERIFY(isWhite(at(rotated, 0.25, 0.6)));
        QVERIFY(isWhite(at(rotated, 0.75, 0.225))); // turned the other way
        // the signature is part of the page: no annotation one could move
        QCOMPARE(signedDocument->formFields(1).size(), 1);
    }

    void overlayHasOnlyTheSignedPages()
    {
        QImage ink(10, 10, QImage::Format_ARGB32);
        ink.fill(Qt::black);
        PaneroPdfFill::Signature signature;
        signature.page = 3;
        signature.area = QRectF(0.1, 0.1, 0.2, 0.1);
        signature.image = ink;
        PaneroPdfFill::Signature other = signature;
        other.page = 1;
        const QString overlay = m_dir.filePath(QStringLiteral("overlay.pdf"));
        QList<int> pages;
        const QList<QSizeF> sizes = {QSizeF(612, 792), QSizeF(792, 612), QSizeF(612, 792), QSizeF(300, 400)};
        QCOMPARE(PaneroPdfFill::writeOverlay(sizes, {signature, other}, overlay, &pages), QString());
        QCOMPARE(pages, QList<int>({1, 3}));
        const auto document = open(overlay);
        QVERIFY(document);
        QCOMPARE(document->pageCount(), 2);
        QVERIFY2(near(document->pageSize(0).width(), 792, 1) && near(document->pageSize(0).height(), 612, 1),
                 qPrintable(QStringLiteral("%1x%2").arg(document->pageSize(0).width()).arg(document->pageSize(0).height())));
        QVERIFY(near(document->pageSize(1).width(), 300, 1) && near(document->pageSize(1).height(), 400, 1));
        signature.page = 4;
        QVERIFY(!PaneroPdfFill::writeOverlay(sizes, {signature}, overlay, &pages).isEmpty());
    }

    /// 6-8: qpdf fits an overlay into the page's TrimBox and turns its UserUnit back.
    void signsWhereThePageShowsIt_data()
    {
        QTest::addColumn<QByteArray>("entries");
        QTest::newRow("plain") << QByteArray();
        for (int turn : {0, 90, 180, 270}) {
            const QByteArray rotate = "/Rotate " + QByteArray::number(turn);
            QTest::newRow(("trim box, turned by " + QByteArray::number(turn)).constData()) << "/TrimBox [100 100 500 600] " + rotate;
            QTest::newRow(("crop and trim box, turned by " + QByteArray::number(turn)).constData())
                << "/CropBox [50 60 550 700] /TrimBox [100 100 500 600] " + rotate;
            QTest::newRow(("crop box, turned by " + QByteArray::number(turn)).constData()) << "/CropBox [50 60 550 700] " + rotate;
        }
        QTest::newRow("user unit") << QByteArray("/UserUnit 2");
        QTest::newRow("trim box and user unit") << QByteArray("/TrimBox [100 100 500 600] /UserUnit 2");
    }
    void signsWhereThePageShowsIt()
    {
        QFETCH(QByteArray, entries);
        if (m_qpdf.isEmpty())
            QSKIP("qpdf is not installed");
        const QByteArray bytes = paneroOnePagePdf(entries);
        const QString source = m_dir.filePath(QStringLiteral("boxes.pdf"));
        for (bool packed : {false, true}) {
            QFile file(source);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(bytes);
            file.close();
            if (packed) {
                const QString streams = m_dir.filePath(QStringLiteral("boxes-packed.pdf"));
                QVERIFY(run(m_qpdf, {QStringLiteral("--object-streams=generate"), source, streams}));
                QVERIFY(QFile::remove(source) && QFile::rename(streams, source));
            }
            PaneroPdfFill::Signature signature;
            signature.page = 0;
            signature.area = QRectF(0.5, 0.6, 0.3, 0.1);
            signature.image = QImage(300, 100, QImage::Format_ARGB32);
            signature.image.fill(Qt::red);
            const QString target = m_dir.filePath(QStringLiteral("boxes-signed.pdf"));
            QCOMPARE(PaneroPdfFill::write(source, {}, {signature}, target, m_qpdf), QString());
            const auto document = open(target);
            QVERIFY(document);
            const QImage page = document->render(0, 72);
            QRect red;
            for (int y = 0; y < page.height(); ++y) {
                for (int x = 0; x < page.width(); ++x) {
                    if (isRed(page.pixelColor(x, y)))
                        red |= QRect(x, y, 1, 1);
                }
            }
            const QRectF found(red.x() / qreal(page.width()), red.y() / qreal(page.height()), red.width() / qreal(page.width()), red.height() / qreal(page.height()));
            QVERIFY2(near(found.x(), 0.5) && near(found.y(), 0.6) && near(found.width(), 0.3) && near(found.height(), 0.1), qPrintable(describe(found)));
            // the page keeps its boxes under their own names
            const QString plain = m_dir.filePath(QStringLiteral("boxes-plain.pdf"));
            QVERIFY(run(m_qpdf, {QStringLiteral("--qdf"), QStringLiteral("--object-streams=disable"), target, plain}));
            QFile written(plain);
            QVERIFY(written.open(QIODevice::ReadOnly));
            const QByteArray all = written.readAll();
            QCOMPARE(all.contains("/TrimBox"), entries.contains("/TrimBox"));
            QCOMPARE(all.contains("/UserUnit"), entries.contains("/UserUnit"));
            QVERIFY(!all.contains("/PanTrim") && !all.contains("/PanUnits"));
        }
    }

    /// 6-7: a field that stands in several places holds one value.
    void fieldsOfOneNameBelongTogether()
    {
        const QString form = m_dir.filePath(QStringLiteral("shared.pdf"));
        QFile file(form);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(paneroSharedFieldsPdf());
        file.close();
        const auto read = [this](const QString &path) {
            const auto document = open(path);
            return document ? document->formFields(0) + document->formFields(1) : QList<Field>();
        };
        const QList<Field> fields = read(form);
        QCOMPARE(fields.size(), 7);
        const Field yes = byName(fields, QStringLiteral("married"), 0);
        const Field no = byName(fields, QStringLiteral("married"), 1);
        const Field yesToo = byName(fields, QStringLiteral("married"), 2);
        QCOMPARE(yes.value, QStringLiteral("Yes"));
        QCOMPARE(no.value, QStringLiteral("No"));
        QCOMPARE(yesToo.value, QStringLiteral("Yes"));
        QVERIFY(yes.belongsTo(no) && yes.belongsTo(yesToo) && !yes.belongsTo(yes));
        QVERIFY(!yes.belongsTo(byName(fields, QStringLiteral("name"))));
        QVERIFY(byName(fields, QStringLiteral("city"), 0).belongsTo(byName(fields, QStringLiteral("city"), 1)));

        // what each box looks like on its page
        const auto ticks = [this](const QString &path) {
            const auto document = open(path);
            QString result;
            if (document) {
                const QImage first = document->render(0, 72), second = document->render(1, 72);
                result += isWhite(first.pixelColor(110, 290)) ? QLatin1Char('-') : QLatin1Char('Y');
                result += isWhite(first.pixelColor(210, 290)) ? QLatin1Char('-') : QLatin1Char('N');
                result += isWhite(second.pixelColor(110, 290)) ? QLatin1Char('-') : QLatin1Char('Y');
            }
            return result;
        };
        const auto change = [&](const QString &source, const QString &target, const QHash<int, bool> &boxes) {
            PaneroPdfDocument::Changes changes;
            for (auto it = boxes.begin(); it != boxes.end(); ++it) {
                PaneroPdfDocument::FieldValue value;
                value.checked = it.value();
                changes.fields.insert(it.key(), value);
            }
            return PaneroPdfFill::write(source, changes, {}, target, m_qpdf);
        };
        QCOMPARE(ticks(form), QStringLiteral("---"));
        const QString a = m_dir.filePath(QStringLiteral("shared-a.pdf")), b = m_dir.filePath(QStringLiteral("shared-b.pdf"));
        const QString c = m_dir.filePath(QStringLiteral("shared-c.pdf")), d = m_dir.filePath(QStringLiteral("shared-d.pdf"));
        QCOMPARE(change(form, a, {{yes.id, true}, {yesToo.id, true}}), QString());
        QCOMPARE(ticks(a), QStringLiteral("Y-Y"));
        QCOMPARE(change(a, b, {{yes.id, false}, {yesToo.id, false}, {no.id, true}}), QString());
        QCOMPARE(ticks(b), QStringLiteral("-N-"));
        QCOMPARE(change(b, c, {{yes.id, true}, {yesToo.id, true}, {no.id, false}}), QString());
        QCOMPARE(ticks(c), QStringLiteral("Y-Y"));
        QCOMPARE(change(c, d, {{yes.id, false}, {yesToo.id, false}}), QString());
        QCOMPARE(ticks(d), QStringLiteral("---"));

        // a text is at each of its places, on paper too
        PaneroPdfDocument::Changes changes;
        for (const Field &field : fields) {
            PaneroPdfDocument::FieldValue value;
            value.text = field.name == QLatin1String("name") ? QStringLiteral("Anna") : QStringLiteral("Graz");
            if (field.kind == Field::Kind::Text)
                changes.fields.insert(field.id, value);
        }
        QCOMPARE(changes.fields.size(), 4);
        const QString target = m_dir.filePath(QStringLiteral("shared-text.pdf"));
        QCOMPARE(PaneroPdfFill::write(form, changes, {}, target, m_qpdf), QString());
        const auto filled = open(target);
        QVERIFY(filled);
#ifdef Q_OS_WIN
        if (PaneroTestWindows::isWine())
            QSKIP("Wine has no font for a PDF's Helvetica");
#endif
        for (int page : {0, 1}) {
            const QImage image = filled->render(page, 72);
            for (int y : {90, 190}) {
                bool dark = false;
                for (int x = 100; x < 160 && !dark; ++x)
                    dark = qGray(image.pixel(x, y)) < 128;
                QVERIFY2(dark, qPrintable(QStringLiteral("page %1 at %2").arg(page + 1).arg(y)));
            }
        }
    }

    /// 6-6: the older kinds of protection have the password in 8 bits, not in UTF-8.
    void opensWithAnUmlautInThePassword_data()
    {
        QTest::addColumn<QStringList>("kind");
        QTest::newRow("AES-256") << QStringList{QStringLiteral("256")};
        QTest::newRow("AES-128") << QStringList{QStringLiteral("128"), QStringLiteral("--use-aes=y")};
        QTest::newRow("RC4") << QStringList{QStringLiteral("128"), QStringLiteral("--use-aes=n")};
    }
    void opensWithAnUmlautInThePassword()
    {
        QFETCH(QStringList, kind);
        if (m_qpdf.isEmpty())
            QSKIP("qpdf is not installed");
        const QString password = QStringLiteral("Schlüssel");
        const QString target = m_dir.filePath(QStringLiteral("locked.pdf"));
        QVERIFY(run(m_qpdf, QStringList{QStringLiteral("--allow-weak-crypto"), QStringLiteral("--encrypt"), password, QStringLiteral("owner")} + kind
                               + QStringList{QStringLiteral("--"), m_form, target}));
        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
        QByteArray used;
        QVERIFY(!PaneroPdfDocument::open(target, QByteArray(), &status, &used));
        QCOMPARE(status, PaneroPdfDocument::Status::NeedsPassword);
        QVERIFY(!PaneroPdfDocument::open(target, QStringLiteral("Schlussel").toUtf8(), &status, &used));
        QCOMPARE(status, PaneroPdfDocument::Status::WrongPassword);
        QVERIFY(!PaneroPdfDocument::open(target, QStringLiteral("Schlössel").toUtf8(), &status, &used));
        QCOMPARE(status, PaneroPdfDocument::Status::WrongPassword);
        const auto document = PaneroPdfDocument::open(target, password.toUtf8(), &status, &used);
        QCOMPARE(status, PaneroPdfDocument::Status::Ok);
        QCOMPARE(document->pageCount(), 2);
        // the bytes that worked open it for printing too
        QProcess qpdf;
        qpdf.start(m_qpdf, {QStringLiteral("--password-file=-"), QStringLiteral("--decrypt"), target, m_dir.filePath(QStringLiteral("unlocked.pdf"))});
        QVERIFY(qpdf.waitForStarted());
        qpdf.write(used + '\n');
        qpdf.closeWriteChannel();
        QVERIFY(qpdf.waitForFinished());
        QVERIFY(qpdf.exitCode() == 0 || qpdf.exitCode() == 3);
    }

    /// 6-9: a PDF somebody has signed says so.
    void knowsADigitalSignature()
    {
        const QString path = m_dir.filePath(QStringLiteral("seal.pdf"));
        for (bool isSigned : {true, false}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(paneroSignaturePdf(isSigned));
            file.close();
            const auto document = open(path);
            QVERIFY(document);
            QCOMPARE(document->isDigitallySigned(), isSigned);
        }
        QVERIFY(!open(m_form)->isDigitallySigned());
    }

    /// 6-13: a page that comes into view does not wait for the pages a search goes through.
    void drawsDuringASearch()
    {
        QList<QByteArray> objects{"<< /Type /Catalog /Pages 2 0 R >>", QByteArray(), "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"};
        QByteArray text = "BT /F1 8 Tf 9 TL 40 800 Td";
        for (int line = 0; line < 75; ++line)
            text += " (the quick brown fox jumps over the lazy dog, line after line) Tj T*";
        objects << paneroPdfStream("<<", text + " ET");
        QByteArray kids;
        const int pages = 2000;
        for (int i = 0; i < pages; ++i) {
            kids += QByteArray::number(objects.size() + 1) + " 0 R ";
            objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R >> >> /Contents 4 0 R >>";
        }
        objects[1] = "<< /Type /Pages /Kids [" + kids + "] /Count " + QByteArray::number(pages) + " >>";
        const QString path = m_dir.filePath(QStringLiteral("long.pdf"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(paneroPdfOf(objects));
        file.close();
        const auto document = open(path);
        QVERIFY(document);
        std::atomic<int> searched{0};
        std::atomic<bool> stop{false};
        std::thread search([&]() {
            for (int page = 0; page < pages && !stop; ++page) {
                document->search(page, QStringLiteral("zebra"), false);
                ++searched;
            }
        });
        QTRY_VERIFY(searched > 5);
        int most = 0;
        for (int i = 0; i < 8; ++i) {
            const int before = searched;
            document->render(1000 + i, 96);
            most = qMax(most, searched - before);
            QThread::msleep(20);
        }
        const bool still = searched < pages;
        const int then = searched;
        QThread::msleep(100);
        const bool goesOn = searched > then;
        stop = true;
        search.join();
        QVERIFY2(most <= 2, qPrintable(QStringLiteral("%1 pages were searched before one was drawn").arg(most)));
        QVERIFY2(still && goesOn, "the search was over too early, or it stopped");
    }

    void takesASignatureFromAPhoto()
    {
        // paper with a little shade and a dark stroke
        QImage photo(800, 400, QImage::Format_RGB32);
        photo.fill(QColor(225, 222, 215));
        QPainter painter(&photo);
        painter.fillRect(QRect(200, 150, 300, 40), QColor(20, 30, 90));
        painter.end();
        const QImage signature = PaneroPdfFill::fromPhoto(photo, 160);
        QVERIFY(!signature.isNull());
        QVERIFY(signature.hasAlphaChannel());
        // trimmed to the stroke and a margin
        QVERIFY2(signature.width() <= 300 + 10 && signature.width() >= 300 && signature.height() <= 50,
                 qPrintable(QStringLiteral("%1x%2").arg(signature.width()).arg(signature.height())));
        const QColor ink = signature.pixelColor(signature.width() / 2, signature.height() / 2);
        QCOMPARE(ink.alpha(), 255);
        QVERIFY(ink.blue() > ink.red());
        QCOMPARE(signature.pixelColor(0, 0).alpha(), 0);
        // nothing dark enough: nothing
        QVERIFY(PaneroPdfFill::fromPhoto(photo, 10).isNull());
    }

    void keepsSignaturesPrivate()
    {
        const QString folder = PaneroPdfFill::signatureFolder();
        QVERIFY(folder.contains(QStringLiteral("/panero/signatures")));
        for (const QString &old : PaneroPdfFill::signatures())
            QVERIFY(PaneroPdfFill::removeSignature(old));
        QImage ink(40, 20, QImage::Format_ARGB32);
        ink.fill(Qt::blue);
        QString error;
        const QString first = PaneroPdfFill::addSignature(ink, &error);
        QVERIFY2(!first.isEmpty(), qPrintable(error));
        const QString second = PaneroPdfFill::addSignature(ink, &error);
        QVERIFY(!second.isEmpty() && second != first);
        QCOMPARE(PaneroPdfFill::signatures().size(), 2);
#ifndef Q_OS_WIN // (its rights are those of the folder: the user's profile)
        QCOMPARE(QFileInfo(folder).permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::ExeOther | QFile::WriteOther), QFile::Permissions());
        QCOMPARE(QFileInfo(first).permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteOther), QFile::Permissions());
#endif
        QCOMPARE(QImage(first).size(), ink.size());
        // only its own files
        QVERIFY(!PaneroPdfFill::removeSignature(m_form));
        QVERIFY(QFileInfo::exists(m_form));
        QVERIFY(PaneroPdfFill::removeSignature(first));
        QCOMPARE(PaneroPdfFill::signatures(), QStringList({second}));
        QVERIFY(PaneroPdfFill::removeSignature(second));
    }
};

QTEST_MAIN(PaneroPdfFillTest)

#include "paneropdffilltest.moc"
