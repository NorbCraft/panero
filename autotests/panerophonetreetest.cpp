/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophonetree.h"

#include <QTest>

#include <map>

using Result = PaneroPhone::Result;

namespace
{
/// What the test looks at, also when the tree has the phone.
struct Memory {
    struct Object {
        QString parent;
        PaneroPhoneEntry entry;
        QByteArray data;
    };
    std::map<int, Object> objects;
    int next = 1;
    int lists = 0; ///< how often a folder was read
    bool renames = true;
    Result writing = Result::Done; ///< how a write ends
    int lost = 0; ///< bytes that are missing at the end of a write
    bool plugged = true;

    QString add(const QString &parent, const QString &name, bool folder, const QByteArray &data = QByteArray())
    {
        Object object;
        object.parent = parent;
        object.entry.id = QStringLiteral("o%1").arg(next);
        object.entry.name = name;
        object.entry.folder = folder;
        object.entry.size = data.size();
        object.data = data;
        objects[next++] = object;
        return object.entry.id;
    }
    Object *object(const QString &id)
    {
        const auto it = objects.find(id.mid(1).toInt());
        return it == objects.end() ? nullptr : &it->second;
    }
    QByteArray dataOf(const QString &parent, const QString &name) const
    {
        for (const auto &o : objects) {
            if (o.second.parent == parent && o.second.entry.name == name)
                return o.second.data;
        }
        return QByteArray("(none)");
    }
    QStringList names(const QString &parent) const
    {
        QStringList all;
        for (const auto &o : objects) {
            if (o.second.parent == parent)
                all << o.second.entry.name;
        }
        all.sort();
        return all;
    }
};

class MemoryPhone : public PaneroPhone
{
public:
    explicit MemoryPhone(Memory *memory)
        : m(memory)
    {
    }
    Result list(const QString &folder, const Found &found) override
    {
        if (!m->plugged)
            return Result::Gone;
        ++m->lists;
        for (const auto &o : m->objects) {
            if (o.second.parent == folder && !found({o.second.entry}))
                return Result::Cancelled;
        }
        return Result::Done;
    }
    Result facts(const QString &id, PaneroPhoneEntry *entry) override
    {
        const auto *o = m->object(id);
        if (o)
            *entry = o->entry;
        return o ? Result::Done : Result::NotFound;
    }
    Result read(const QString &id, const Take &take) override
    {
        const auto *o = m->object(id);
        if (!o)
            return Result::NotFound;
        for (int at = 0; at < o->data.size() - m->lost; at += 3) {
            if (!take(o->data.mid(at, 3)))
                return Result::Cancelled;
        }
        return Result::Done;
    }
    Result write(const QString &folder, const QString &name, qint64, const QDateTime &, const Next &next, QString *id) override
    {
        *id = m->add(folder, name, false);
        QByteArray piece;
        for (;;) {
            if (!next(&piece))
                return Result::Cancelled;
            if (piece.isEmpty())
                break;
            m->object(*id)->data += piece;
        }
        m->object(*id)->data.chop(m->lost);
        m->object(*id)->entry.size = m->object(*id)->data.size();
        return m->writing;
    }
    Result makeFolder(const QString &folder, const QString &name, QString *id) override
    {
        *id = m->add(folder, name, true);
        return Result::Done;
    }
    Result remove(const QString &id) override
    {
        if (!m->names(id).isEmpty())
            return Result::Denied;
        return m->objects.erase(id.mid(1).toInt()) ? Result::Done : Result::NotFound;
    }
    Result rename(const QString &id, const QString &name) override
    {
        if (!m->renames)
            return Result::Unsupported;
        m->object(id)->entry.name = name;
        return Result::Done;
    }

private:
    Memory *m;
};

PaneroPhone::Next from(const QByteArray &data)
{
    auto left = std::make_shared<QByteArray>(data);
    return [left](QByteArray *piece) {
        *piece = left->left(4);
        left->remove(0, 4);
        return true;
    };
}
}

/// Paths over the files of a phone (Windows, D-077 W6).
class PaneroPhoneTreeTest : public QObject
{
    Q_OBJECT

    Memory m;
    QString m_camera;
    std::unique_ptr<PaneroPhoneTree> m_tree;

    QByteArray read(const QString &path, Result *result = nullptr)
    {
        QByteArray all;
        const Result r = m_tree->read(path, [&all](const QByteArray &piece) {
            all += piece;
            return true;
        });
        if (result)
            *result = r;
        return all;
    }

private Q_SLOTS:
    void init()
    {
        m = Memory();
        const QString storage = m.add(QString(), QStringLiteral("Internal storage"), true);
        const QString dcim = m.add(storage, QStringLiteral("DCIM"), true);
        m_camera = m.add(dcim, QStringLiteral("Camera"), true);
        m.add(m_camera, QStringLiteral("a.jpg"), false, "the first photo");
        m.add(m_camera, QStringLiteral("a.jpg"), false, "of the same name");
        m.add(m_camera, QStringLiteral("x/y.jpg"), false, "slash");
        m_tree.reset(new PaneroPhoneTree(std::unique_ptr<PaneroPhone>(new MemoryPhone(&m))));
    }

    void findsAndReads()
    {
        PaneroPhoneEntry entry;
        QCOMPARE(m_tree->find(QStringLiteral("/"), &entry), Result::Done);
        QVERIFY(entry.folder);
        QCOMPARE(read(QStringLiteral("Internal storage/DCIM/Camera/a.jpg")), QByteArray("the first photo"));
        QCOMPARE(read(QStringLiteral("/Internal storage/DCIM/Camera/a (2).jpg")), QByteArray("of the same name"));
        QCOMPARE(read(QStringLiteral("/Internal storage/DCIM/Camera/x\u2044y.jpg")), QByteArray("slash"));
        Result result;
        read(QStringLiteral("/Internal storage/DCIM/Camera/none.jpg"), &result);
        QCOMPARE(result, Result::NotFound);
        read(QStringLiteral("/Internal storage/DCIM"), &result);
        QCOMPARE(result, Result::Unsupported);
        // a phone that just ends in the middle of a file
        m.lost = 6;
        read(QStringLiteral("/Internal storage/DCIM/Camera/a.jpg"), &result);
        QCOMPARE(result, Result::Failed);
    }

    void asksForAFolderOnce()
    {
        const QString folder = QStringLiteral("/Internal storage/DCIM/Camera/");
        PaneroPhoneEntry entry;
        QCOMPARE(m_tree->find(folder + QStringLiteral("0.jpg"), &entry), Result::NotFound);
        const int before = m.lists;
        for (int i = 0; i < 100; ++i) {
            const QString path = folder + QString::number(i) + QStringLiteral(".jpg");
            QCOMPARE(m_tree->find(path, &entry), Result::NotFound);
            QCOMPARE(m_tree->write(path, 5, QDateTime(), false, from("12345")), Result::Done);
            QCOMPARE(m_tree->find(path, &entry), Result::Done);
            QCOMPARE(entry.size, 5);
        }
        QCOMPARE(m.lists, before);
        // a list that is shown is always a new one
        m.add(m_camera, QStringLiteral("new.jpg"), false, "taken just now");
        QStringList names;
        QCOMPARE(m_tree->list(folder, [&names](const QVector<PaneroPhoneEntry> &entries) {
            for (const auto &e : entries)
                names << e.name;
            return true;
        }), Result::Done);
        QVERIFY(names.contains(QStringLiteral("new.jpg")));
        QCOMPARE(names.size(), 104);
    }

    void replacesOnlyWhenComplete_data()
    {
        QTest::addColumn<bool>("renames");
        QTest::newRow("with another name meanwhile") << true;
        QTest::newRow("a phone that renames nothing") << false;
    }
    void replacesOnlyWhenComplete()
    {
        QFETCH(bool, renames);
        m.renames = renames;
        const QString path = QStringLiteral("/Internal storage/DCIM/Camera/a (2).jpg");
        m.objects.erase(4); // (one "a.jpg" is left)
        const QString only = QStringLiteral("/Internal storage/DCIM/Camera/a.jpg");
        QCOMPARE(m_tree->write(only, 3, QDateTime(), false, from("new")), Result::Exists);
        QCOMPARE(m_tree->write(only, 3, QDateTime(), true, from("new")), Result::Done);
        QCOMPARE(m.names(m_camera), QStringList({QStringLiteral("a.jpg"), QStringLiteral("x/y.jpg")}));
        QCOMPARE(m.dataOf(m_camera, QStringLiteral("a.jpg")), QByteArray("new"));
        if (!renames)
            return;
        // cut off, refused, or shorter than it was: the old one is there again, and nothing else
        for (int how = 0; how < 3; ++how) {
            m.writing = how == 1 ? Result::Full : Result::Done;
            m.lost = how == 2 ? 2 : 0;
            const auto cut = [](QByteArray *piece) {
                *piece = "half";
                return false;
            };
            const Result result = m_tree->write(only, 5, QDateTime(), true, how == 0 ? PaneroPhone::Next(cut) : from("newer"));
            QCOMPARE(result, how == 0 ? Result::Cancelled : how == 1 ? Result::Full : Result::Failed);
            QCOMPARE(m.names(m_camera), QStringList({QStringLiteral("a.jpg"), QStringLiteral("x/y.jpg")}));
            QCOMPARE(m.dataOf(m_camera, QStringLiteral("a.jpg")), QByteArray("new"));
        }
        Q_UNUSED(path)
    }

    void foldersAndNames()
    {
        const QString top = QStringLiteral("/Internal storage/");
        QCOMPARE(m_tree->makeFolder(top + QStringLiteral("test-panero")), Result::Done);
        QCOMPARE(m_tree->makeFolder(top + QStringLiteral("test-panero")), Result::Exists);
        QCOMPARE(m_tree->write(top + QStringLiteral("test-panero/a.txt"), 1, QDateTime(), false, from("a")), Result::Done);
        QCOMPARE(m_tree->remove(top + QStringLiteral("test-panero")), Result::Denied); // it is not empty
        QCOMPARE(m_tree->rename(top + QStringLiteral("test-panero/a.txt"), top + QStringLiteral("test-panero/b.txt"), false), Result::Done);
        QCOMPARE(read(top + QStringLiteral("test-panero/b.txt")), QByteArray("a"));
        QCOMPARE(m_tree->rename(top + QStringLiteral("test-panero/b.txt"), top + QStringLiteral("b.txt"), false), Result::Unsupported);
        QCOMPARE(m_tree->remove(top + QStringLiteral("test-panero/b.txt")), Result::Done);
        QCOMPARE(m_tree->remove(top + QStringLiteral("test-panero")), Result::Done);
        QCOMPARE(m_tree->remove(QStringLiteral("/Internal storage")), Result::Denied);
        QCOMPARE(m_tree->makeFolder(QStringLiteral("/Other storage")), Result::Denied);
        QCOMPARE(m.names(QStringLiteral("o1")), QStringList(QStringLiteral("DCIM")));
    }

    void saysWhenItIsUnplugged()
    {
        m.plugged = false;
        PaneroPhoneEntry entry;
        QCOMPARE(m_tree->find(QStringLiteral("/Internal storage/DCIM"), &entry), Result::Gone);
    }
};

QTEST_GUILESS_MAIN(PaneroPhoneTreeTest)

#include "panerophonetreetest.moc"
