/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerohash.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QTextCodec>

#include <KI18n/KLocalizedString>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <bcrypt.h>
#endif

namespace
{
constexpr int BlockSize = 1024 * 1024;

/// Qt's own way: every method, but several times slower than the processor could.
class Hasher
{
public:
    explicit Hasher(QCryptographicHash::Algorithm algorithm)
        : m_hash(algorithm)
    {
    }
    virtual ~Hasher() = default;
    virtual void add(const char *data, int size) { m_hash.addData(data, size); }
    virtual QByteArray result() { return m_hash.result(); }

private:
    QCryptographicHash m_hash;
};

#ifdef Q_OS_WIN
/// Windows' own, with the processor's instructions for it (no SHA-224).
class WindowsHasher : public Hasher
{
public:
    WindowsHasher(QCryptographicHash::Algorithm algorithm, const wchar_t *name)
        : Hasher(algorithm)
    {
        DWORD size = 0, got = 0;
        if (BCryptOpenAlgorithmProvider(&m_provider, name, nullptr, 0) < 0)
            m_provider = nullptr;
        else if (BCryptGetProperty(m_provider, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size), &got, 0) >= 0
                 && BCryptCreateHash(m_provider, &m_hash, nullptr, 0, nullptr, 0, 0) >= 0)
            m_size = int(size);
        else
            m_hash = nullptr;
    }
    ~WindowsHasher() override
    {
        if (m_hash)
            BCryptDestroyHash(m_hash);
        if (m_provider)
            BCryptCloseAlgorithmProvider(m_provider, 0);
    }
    bool isValid() const { return m_hash; }
    void add(const char *data, int size) override
    {
        m_failed |= BCryptHashData(m_hash, reinterpret_cast<PUCHAR>(const_cast<char *>(data)), ULONG(size), 0) < 0;
    }
    QByteArray result() override
    {
        QByteArray value(m_size, 0);
        m_failed |= BCryptFinishHash(m_hash, reinterpret_cast<PUCHAR>(value.data()), ULONG(m_size), 0) < 0;
        return m_failed ? QByteArray() : value;
    }

private:
    BCRYPT_ALG_HANDLE m_provider = nullptr;
    BCRYPT_HASH_HANDLE m_hash = nullptr;
    int m_size = 0;
    bool m_failed = false;
};
#endif

struct Algorithm {
    QCryptographicHash::Algorithm qt;
    const wchar_t *windows;
    int digits;
};

const QHash<QString, Algorithm> &algorithms()
{
    static const QHash<QString, Algorithm> all{{QStringLiteral("md5"), {QCryptographicHash::Md5, L"MD5", 32}},
                                               {QStringLiteral("sha1"), {QCryptographicHash::Sha1, L"SHA1", 40}},
                                               {QStringLiteral("sha224"), {QCryptographicHash::Sha224, nullptr, 56}},
                                               {QStringLiteral("sha256"), {QCryptographicHash::Sha256, L"SHA256", 64}},
                                               {QStringLiteral("sha384"), {QCryptographicHash::Sha384, L"SHA384", 96}},
                                               {QStringLiteral("sha512"), {QCryptographicHash::Sha512, L"SHA512", 128}}};
    return all;
}

std::unique_ptr<Hasher> hasherFor(const Algorithm &algorithm)
{
#ifdef Q_OS_WIN
    if (algorithm.windows) {
        auto own = std::unique_ptr<WindowsHasher>(new WindowsHasher(algorithm.qt, algorithm.windows));
        if (own->isValid())
            return own;
    }
#endif
    return std::unique_ptr<Hasher>(new Hasher(algorithm.qt));
}

/// The tools write a backslash before the line when the name has one or a line break.
QString escaped(const QString &name, bool *changed)
{
    QString text = name;
    text.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('\n'), QLatin1String("\\n"));
    *changed = text != name;
    return text;
}

QString unescaped(const QString &text)
{
    QString name;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('\\') && i + 1 < text.size())
            name += text.at(++i) == QLatin1Char('n') ? QLatin1Char('\n') : text.at(i);
        else
            name += text.at(i);
    }
    return name;
}

QString decoded(const QByteArray &bytes)
{
    QTextCodec::ConverterState state;
    QTextCodec *utf8 = QTextCodec::codecForName("UTF-8");
    const QString text = QTextCodec::codecForUtfText(bytes, utf8)->toUnicode(bytes.constData(), bytes.size(), &state);
    return state.invalidChars > 0 ? QString::fromLocal8Bit(bytes) : text;
}
}

bool PaneroHash::knows(const QString &method)
{
    return algorithms().contains(method);
}

QString PaneroHash::ofFile(const QString &path, const QString &method, const QAtomicInt &stop, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
        *error = file.errorString();
        return QString();
    }
    const auto hasher = hasherFor(algorithms().value(method));
    QByteArray block(BlockSize, Qt::Uninitialized);
    for (;;) {
        if (stop.loadAcquire())
            return QString();
        const qint64 got = file.read(block.data(), block.size());
        if (got < 0) {
            *error = file.errorString();
            return QString();
        }
        if (got == 0)
            break;
        hasher->add(block.constData(), int(got));
    }
    const QByteArray value = hasher->result();
    if (value.isEmpty())
        *error = i18n("Unknown error");
    return QString::fromLatin1(value.toHex());
}

PaneroHash::Result PaneroHash::calculate(const QString &folder, const QString &method, const QStringList &files, const QAtomicInt &stop)
{
    Result result;
    for (const QString &name : files) {
        QString error;
        const QString hash = ofFile(QDir(folder).filePath(name), method, stop, &error);
        if (stop.loadAcquire())
            return Result();
        if (hash.isEmpty()) {
            result.errors << QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(name), error);
            continue;
        }
        bool changed = false;
        const QString text = escaped(name, &changed);
        result.lines << (changed ? QStringLiteral("\\") : QString()) + hash + QStringLiteral("  ") + text;
    }
    result.good = result.errors.isEmpty();
    return result;
}

PaneroHash::Result PaneroHash::check(const QString &folder, const QString &method, const QString &checksumFile, const QAtomicInt &stop)
{
    Result result;
    QFile file(QDir(folder).filePath(checksumFile));
    if (!file.open(QIODevice::ReadOnly)) {
        result.errors << QStringLiteral("%1: %2").arg(checksumFile, file.errorString());
        return result;
    }
    const QString digits = QString::number(algorithms().value(method).digits);
    // "hash  name" and "hash *name"; "SHA256 (name) = hash" is how the BSD tools write it
    const QRegularExpression usual(QStringLiteral("^(\\\\?)([0-9a-fA-F]{%1}) [ *](.+)$").arg(digits));
    const QRegularExpression bsd(QStringLiteral("^(\\\\?)[A-Za-z0-9-]+ ?\\((.+)\\) ?= ?([0-9a-fA-F]{%1})$").arg(digits));
    int unreadable = 0;
    bool different = false;
    const QStringList lines = decoded(file.read(64 * 1024 * 1024)).split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (line.trimmed().isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';')))
            continue;
        QString name, wanted;
        bool isEscaped = false;
        QRegularExpressionMatch match = usual.match(line);
        if (match.hasMatch()) {
            wanted = match.captured(2);
            name = match.captured(3);
        } else if ((match = bsd.match(line)).hasMatch()) {
            wanted = match.captured(3);
            name = match.captured(2);
        } else {
            ++unreadable;
            continue;
        }
        isEscaped = !match.captured(1).isEmpty();
        if (isEscaped)
            name = unescaped(name);
        QString error;
        // (a list made on Windows may have backslashes between the folders)
        const QString hash = ofFile(QDir(folder).filePath(QDir::fromNativeSeparators(name)), method, stop, &error);
        if (stop.loadAcquire())
            return Result();
        const bool same = !hash.isEmpty() && hash.compare(wanted, Qt::CaseInsensitive) == 0;
        different |= !same;
        result.lines << name + (same ? QStringLiteral(": OK") : hash.isEmpty() ? QStringLiteral(": FAILED open or read") : QStringLiteral(": FAILED"));
    }
    if (result.lines.isEmpty())
        result.errors << i18n("“%1” lists no checksums of this kind.", checksumFile);
    else if (unreadable > 0)
        result.errors << i18np("One line of “%2” is no checksum.", "%1 lines of “%2” are no checksums.", unreadable, checksumFile);
    result.good = !different && result.errors.isEmpty();
    return result;
}
