/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROQTCOMPAT_H
#define PANEROQTCOMPAT_H

// Port-ready code (D-056, dev/ARCHITECTURE.md section 7, rule 2): the few Qt APIs
// whose Qt 5 and Qt 6 spellings differ, behind one name, so Panero's own code builds
// unchanged on both. Krusader's files keep their own spellings until upstream's Qt 6
// code is merged.

#include <QByteArray>
#include <QMouseEvent>
#include <QPointF>
#include <QString>
#include <QtGlobal>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QTextCodec>
#else
#include <QEnterEvent>
#include <QStringDecoder>
#endif

namespace PaneroQt
{
// ----- input events -----

/// The pointer in the receiving widget's coordinates (Qt 5 localPos(), Qt 6 position()).
inline QPointF position(const QMouseEvent *event)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    return event->localPos();
#else
    return event->position();
#endif
}

/// The pointer on the screen (Qt 5 screenPos(), Qt 6 globalPosition()).
inline QPointF globalPosition(const QMouseEvent *event)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    return event->screenPos();
#else
    return event->globalPosition();
#endif
}

/// The type QWidget::enterEvent() takes (Qt 6 passes a QEnterEvent).
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
using EnterEvent = QEvent;
#else
using EnterEvent = QEnterEvent;
#endif

// ----- text encodings (QTextCodec is not in Qt 6's core) -----

/// Whether Qt can decode text in the named encoding ("UTF-8", "windows-1250", …).
inline bool isKnownEncoding(const QByteArray &name)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    return QTextCodec::codecForName(name) != nullptr;
#else
    return QStringDecoder(name.constData()).isValid();
#endif
}

/// The encoding's usual name ("utf8" becomes "UTF-8"); empty when it is unknown.
inline QByteArray encodingName(const QByteArray &name)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QTextCodec *codec = QTextCodec::codecForName(name);
    return codec ? codec->name() : QByteArray();
#else
    QStringDecoder decoder(name.constData());
    return decoder.isValid() ? QByteArray(decoder.name()) : QByteArray();
#endif
}

/// The bytes as text in the named encoding; ISO-8859-1 (every byte a character) when
/// the encoding is unknown.
inline QString decode(const QByteArray &data, const QByteArray &encoding)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QTextCodec *codec = QTextCodec::codecForName(encoding);
    return codec ? codec->toUnicode(data) : QString::fromLatin1(data);
#else
    QStringDecoder decoder(encoding.constData());
    return decoder.isValid() ? QString(decoder(data)) : QString::fromLatin1(data);
#endif
}
} // namespace PaneroQt

#endif // PANEROQTCOMPAT_H
