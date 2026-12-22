/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotypeactions.h"

#include <KLocalizedString>
#include <QMimeDatabase>

PaneroTypeActions::Type PaneroTypeActions::typeOf(const QString &mimeType, bool photo)
{
    if (photo)
        return Type::Photos;
    if (mimeType == QLatin1String("application/pdf"))
        return Type::Pdf;
    if (mimeType.startsWith(QLatin1String("video/")))
        return Type::Video;
    if (mimeType.startsWith(QLatin1String("audio/")))
        return Type::Audio;
    // text, code, configuration, Markdown: the types that are text/plain underneath
    const QMimeType mime = QMimeDatabase().mimeTypeForName(mimeType);
    if (mime.isValid() && (mime.name() == QLatin1String("text/plain") || mime.inherits(QStringLiteral("text/plain"))))
        return Type::Text;
    return Type::None;
}

PaneroTypeActions::Type PaneroTypeActions::typeOfName(const QString &fileName, bool photo)
{
    if (photo)
        return Type::Photos;
    return typeOf(QMimeDatabase().mimeTypeForFile(fileName, QMimeDatabase::MatchExtension).name(), false);
}

QString PaneroTypeActions::sectionTitle(Type type)
{
    switch (type) {
    case Type::Photos:
        return i18nc("@title:menu actions for photos", "Photos");
    case Type::Pdf:
        return i18nc("@title:menu actions for PDF files", "PDF");
    case Type::Video:
        return i18nc("@title:menu actions for videos", "Video");
    case Type::Audio:
        return i18nc("@title:menu actions for audio files", "Audio");
    case Type::Archive:
        return i18nc("@title:menu actions for archives", "Archive");
    case Type::Text:
        return i18nc("@title:menu actions for text files", "Text");
    case Type::None:
        break;
    }
    return QString();
}

QList<PaneroTypeActions::Action> PaneroTypeActions::actions(Type type, int count, const QStringList &tools)
{
    QList<Action> list;
    if (count < 1)
        return list;
    switch (type) {
    case Type::Photos:
        list << Action{QStringLiteral("open-photos"), i18n("Open in Photos"), QStringLiteral("io.github.norbcraft.panero.imageviewer")};
        // Edit works on one photo (the owner, 0.6.0~dev.4: Quick View's footer too)
        if (count == 1)
            list << Action{QStringLiteral("edit-photo"), i18n("Edit"), QStringLiteral("document-edit")};
        list << Action{QStringLiteral("rotate-left"), i18n("Rotate Left"), QStringLiteral("object-rotate-left")}
             << Action{QStringLiteral("rotate-right"), i18n("Rotate Right"), QStringLiteral("object-rotate-right")}
             << Action{QStringLiteral("create-pdf"), i18n("Create PDF…"), QStringLiteral("document-export")}
             << Action{QStringLiteral("print"), i18n("Print…"), QStringLiteral("document-print")}
             << Action{QStringLiteral("photo-sheet"), i18n("Photo Sheet…"), QStringLiteral("view-grid")}
             << Action{QStringLiteral("send-mail"), i18n("Send by E-mail…"), QStringLiteral("mail-send")}
             << Action{QStringLiteral("slideshow"), i18n("Slideshow"), QStringLiteral("view-presentation")};
        break;
    case Type::Pdf:
        if (tools.contains(QLatin1String("pdf"))) {
            list << Action{QStringLiteral("open-pdf"), i18n("Open in PDF"), QStringLiteral("io.github.norbcraft.panero.pdf")}
                 << Action{QStringLiteral("print-pdf"), i18n("Print…"), QStringLiteral("document-print")};
            if (count >= 2)
                list << Action{QStringLiteral("combine-pdf"), i18n("Combine into One PDF…"), QStringLiteral("kr_combine")};
            // in Pages, where the pages are chosen and Extract… is
            if (count == 1)
                list << Action{QStringLiteral("extract-pdf"), i18n("Extract Pages…"), QStringLiteral("document-export")};
        }
        list << Action{QStringLiteral("send-mail"), i18n("Send by E-mail…"), QStringLiteral("mail-send")};
        break;
    case Type::Video:
    case Type::Audio:
        if (tools.contains(QLatin1String("player"))) {
            list << Action{QStringLiteral("open-player"), i18n("Open in Player"), QStringLiteral("io.github.norbcraft.panero.player")};
            // Trim… (MED-3): one video at a time, in the Player's Trim. Later: Save Frame….
            if (type == Type::Video && count == 1)
                list << Action{QStringLiteral("trim-video"), i18n("Trim…"), QStringLiteral("edit-cut")};
        }
        if (type == Type::Video) // with a size warning (PaneroSendMail)
            list << Action{QStringLiteral("send-mail"), i18n("Send by E-mail…"), QStringLiteral("mail-send")};
        break;
    case Type::Text: // Panero Text (Phase 31): one window, each file a tab
        if (tools.contains(QLatin1String("text")))
            list << Action{QStringLiteral("open-text"), i18n("Open in Text"), QStringLiteral("io.github.norbcraft.panero.text")};
        break;
    case Type::Archive: // Krusader's unpack (KrArcHandler)
        list << Action{QStringLiteral("extract-here"), i18n("Extract Here"), QStringLiteral("archive-extract")}
             << Action{QStringLiteral("extract-to"), i18n("Extract To…"), QStringLiteral("panero-extract-to")};
        break;
    case Type::None:
        break;
    }
    return list;
}
