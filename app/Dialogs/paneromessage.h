/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMESSAGE_H
#define PANEROMESSAGE_H

#include <KWidgetsAddons/KMessageBox>
#include <KWidgetsAddons/KStandardGuiItem>

/**
 * KMessageBox's calls in Panero's pop-up design (D-057 FM11, PaneroPopup). Same
 * arguments and the same answers (KMessageBox::ButtonCode), and the same "Do not ask
 * again" settings (KMessageBox's own store), so a call changes by its prefix only.
 *
 * The message's first sentence or line becomes the bold heading when it is short; a
 * long or formatted message stays one text. Options: Dangerous makes the safe answer
 * the default; AllowLink lets links open; Notify is not used (no sound).
 */
namespace PaneroMessage
{
using ButtonCode = KMessageBox::ButtonCode;
using Options = KMessageBox::Options;

/// KStandardGuiItem's Yes and No, which KF6 removed; same texts, icons and translations.
KGuiItem yesItem();
KGuiItem noItem();

void error(QWidget *parent, const QString &text, const QString &title = QString(), Options options = KMessageBox::Notify);
void errorList(QWidget *parent, const QString &text, const QStringList &items, const QString &title = QString(),
               Options options = KMessageBox::Notify);
void detailedError(QWidget *parent, const QString &text, const QString &details, const QString &title = QString(),
                   Options options = KMessageBox::Notify);
void information(QWidget *parent, const QString &text, const QString &title = QString(), const QString &dontShowAgainName = QString(),
                 Options options = KMessageBox::Notify);

ButtonCode questionTwoActions(QWidget *parent, const QString &text, const QString &title, const KGuiItem &primaryAction,
                              const KGuiItem &secondaryAction, const QString &dontAskAgainName = QString(),
                              Options options = KMessageBox::Notify);
ButtonCode questionYesNo(QWidget *parent, const QString &text, const QString &title = QString(),
                         const KGuiItem &buttonYes = PaneroMessage::yesItem(), const KGuiItem &buttonNo = PaneroMessage::noItem(),
                         const QString &dontAskAgainName = QString(), Options options = KMessageBox::Notify);
ButtonCode questionYesNoCancel(QWidget *parent, const QString &text, const QString &title = QString(),
                               const KGuiItem &buttonYes = PaneroMessage::yesItem(), const KGuiItem &buttonNo = PaneroMessage::noItem(),
                               const KGuiItem &buttonCancel = KStandardGuiItem::cancel(), const QString &dontAskAgainName = QString(),
                               Options options = KMessageBox::Notify);

ButtonCode warningTwoActions(QWidget *parent, const QString &text, const QString &title, const KGuiItem &primaryAction,
                             const KGuiItem &secondaryAction, const QString &dontAskAgainName = QString(),
                             Options options = Options(KMessageBox::Notify | KMessageBox::Dangerous));
ButtonCode warningTwoActionsList(QWidget *parent, const QString &text, const QStringList &items, const QString &title,
                                 const KGuiItem &primaryAction, const KGuiItem &secondaryAction,
                                 const QString &dontAskAgainName = QString(),
                                 Options options = Options(KMessageBox::Notify | KMessageBox::Dangerous));
ButtonCode warningTwoActionsCancel(QWidget *parent, const QString &text, const QString &title, const KGuiItem &primaryAction,
                                   const KGuiItem &secondaryAction, const KGuiItem &cancelAction = KStandardGuiItem::cancel(),
                                   const QString &dontAskAgainName = QString(),
                                   Options options = Options(KMessageBox::Notify | KMessageBox::Dangerous));
ButtonCode warningYesNo(QWidget *parent, const QString &text, const QString &title = QString(),
                        const KGuiItem &buttonYes = PaneroMessage::yesItem(), const KGuiItem &buttonNo = PaneroMessage::noItem(),
                        const QString &dontAskAgainName = QString(), Options options = Options(KMessageBox::Notify | KMessageBox::Dangerous));
ButtonCode warningYesNoCancel(QWidget *parent, const QString &text, const QString &title = QString(),
                              const KGuiItem &buttonYes = PaneroMessage::yesItem(), const KGuiItem &buttonNo = PaneroMessage::noItem(),
                              const KGuiItem &buttonCancel = KStandardGuiItem::cancel(), const QString &dontAskAgainName = QString(),
                              Options options = KMessageBox::Notify);
ButtonCode warningContinueCancel(QWidget *parent, const QString &text, const QString &title = QString(),
                                 const KGuiItem &buttonContinue = KStandardGuiItem::cont(),
                                 const KGuiItem &buttonCancel = KStandardGuiItem::cancel(), const QString &dontAskAgainName = QString(),
                                 Options options = KMessageBox::Notify);
ButtonCode warningContinueCancelList(QWidget *parent, const QString &text, const QStringList &items, const QString &title = QString(),
                                     const KGuiItem &buttonContinue = KStandardGuiItem::cont(),
                                     const KGuiItem &buttonCancel = KStandardGuiItem::cancel(),
                                     const QString &dontAskAgainName = QString(), Options options = KMessageBox::Notify);

/// The message has tags: it starts with one (<p>, <b>, <qt>, <html>). Every other text is
/// shown as it is; in a text with tags, escape the names (toHtmlEscaped()).
bool isFormatted(const QString &message);
/// How a message is split into the bold heading and the text below (tests).
void split(const QString &message, QString *heading, QString *text);
} // namespace PaneroMessage

#endif // PANEROMESSAGE_H
