/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodeletequestion.h"

#include "../icon.h"
#include "../krglobal.h"
#include "../panerowording.h"
#include "../Panel/panerotheme.h"

#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QEventLoop>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMimeDatabase>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>

namespace
{
constexpr int Badge = 48;     // the round icon badge
constexpr int VisibleRows = 5; // the list scrolls beyond this
constexpr int SkipResult = 2;  // QDialog::done() code of "Skip These Folders"

bool permanent(PaneroDeleteQuestion::Kind kind)
{
    return kind != PaneroDeleteQuestion::Trash;
}

/// The line icon on a softly tinted disc: accent for the Trash, red for permanent.
QPixmap badge(const QIcon &icon, const QColor &tint, qreal dpr)
{
    QPixmap pixmap(QSize(Badge, Badge) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    QColor disc = tint;
    disc.setAlphaF(0.16);
    p.setPen(Qt::NoPen);
    p.setBrush(disc);
    p.drawEllipse(QRectF(0, 0, Badge, Badge));
    const int side = 26;
    icon.paint(&p, QRect((Badge - side) / 2, (Badge - side) / 2, side, side));
    return pixmap;
}

/// "It is removed from OneDrive." (D-048)
QString removedFrom(const QString &drive, int count)
{
    return count == 1 ? i18n("It is removed from %1.", drive) : i18n("They are removed from %1.", drive);
}

QString iconFor(const QString &name, bool folder)
{
    if (folder)
        return QStringLiteral("folder");
    // by the name only: nothing is read for the question
    static QMimeDatabase db;
    const QMimeType type = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension);
    return QIcon::hasThemeIcon(type.iconName()) ? type.iconName() : type.genericIconName();
}
} // namespace

PaneroDeleteQuestion::PaneroDeleteQuestion(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders,
                                           const QString &cloudDrive, bool canSkip)
    : QDialog(parent, Qt::Dialog)
    , m_kind(kind)
{
    setObjectName(QStringLiteral("paneroDeleteQuestion"));
    const int count = names.size();
    setWindowTitle(permanent(kind) ? i18n("Delete Permanently") : PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")));

    QString title, consequence;
    switch (kind) {
    case Trash:
        title = PANERO_TEXT(i18np("Move this item to the Trash?", "Move these %1 items to the Trash?", count),
                            i18np("Move this item to the Recycle Bin?", "Move these %1 items to the Recycle Bin?", count));
        consequence = PANERO_TEXT(i18np("You can bring it back with Undo (Ctrl+Z) or from the Trash.",
                                         "You can bring them back with Undo (Ctrl+Z) or from the Trash.", count),
                                  i18np("You can bring it back with Undo (Ctrl+Z) or from the Recycle Bin.",
                                        "You can bring them back with Undo (Ctrl+Z) or from the Recycle Bin.", count));
        if (!cloudDrive.isEmpty()) // KIO keeps a copy in the Trash on this computer
            consequence = removedFrom(cloudDrive, count) + QLatin1Char(' ') + consequence;
        break;
    case Permanent:
        title = i18np("Delete this item permanently?", "Delete these %1 items permanently?", count);
        consequence = cloudDrive.isEmpty() ? i18n("This cannot be undone.")
                                           : removedFrom(cloudDrive, count) + QLatin1Char(' ') + i18n("This cannot be undone.");
        break;
    case NoTrash:
        title = i18np("Delete this item permanently?", "Delete these %1 items permanently?", count);
        consequence = !cloudDrive.isEmpty()
            ? removedFrom(cloudDrive, count) + QLatin1Char(' ') + i18n("This cannot be undone.")
            : PANERO_TEXT(i18n("There is no Trash here (a server, a phone or an archive). This cannot be undone."),
                          i18n("There is no Recycle Bin here (a server, a phone or an archive). This cannot be undone."));
        break;
    case SearchResults:
        title = i18np("Delete this file permanently from the disk?", "Delete these %1 files permanently from the disk?", count);
        consequence = i18n("Not only from these results. This cannot be undone.");
        break;
    case NonEmptyFolders:
        title = i18np("This folder is not empty. Delete it with everything in it?",
                      "These %1 folders are not empty. Delete them with everything in them?", count);
        consequence = i18n("This cannot be undone.");
        break;
    }

    const QColor danger(0xc4, 0x2b, 0x1c);
    const QColor tint = permanent(kind) ? danger : PaneroTheme::accentColor(PaneroTheme::isDark());

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 16);
    layout->setSpacing(14);

    // ---- icon, question, consequence
    auto *head = new QHBoxLayout;
    head->setSpacing(16);
    auto *icon = new QLabel(this);
    icon->setPixmap(badge(Icon(permanent(kind) ? QStringLiteral("edit-delete") : QStringLiteral("user-trash")), tint, devicePixelRatioF()));
    icon->setFixedSize(Badge, Badge);
    head->addWidget(icon, 0, Qt::AlignTop);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(4);
    auto *titleLabel = new QLabel(title, this);
    titleLabel->setObjectName(QStringLiteral("paneroDeleteTitle"));
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.2);
    titleLabel->setFont(titleFont);
    titleLabel->setWordWrap(true);
    titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    texts->addWidget(titleLabel);
    auto *consequenceLabel = new QLabel(consequence, this);
    consequenceLabel->setWordWrap(true);
    if (permanent(kind)) {
        QPalette p = consequenceLabel->palette();
        p.setColor(QPalette::WindowText, PaneroTheme::isDark() ? QColor(0xff, 0x8a, 0x7a) : danger);
        consequenceLabel->setPalette(p);
    }
    texts->addWidget(consequenceLabel);
    head->addLayout(texts, 1);
    layout->addLayout(head);

    // ---- the items: a short list, scrolls when long
    auto *list = new QListWidget(this);
    list->setObjectName(QStringLiteral("paneroDeleteList"));
    list->setFocusPolicy(Qt::NoFocus);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setIconSize(QSize(16, 16));
    list->setUniformItemSizes(true);
    for (const QString &name : names)
        list->addItem(new QListWidgetItem(QIcon::fromTheme(iconFor(name, folders.contains(name))), name));
    const int row = qMax(list->sizeHintForRow(0), list->fontMetrics().height() + 6) + 2; // + the item padding
    list->setFixedHeight(qMin(count, VisibleRows) * row + 14);                         // + frame and padding
    list->setVerticalScrollBarPolicy(count > VisibleRows ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideMiddle);
    list->setStyleSheet(QStringLiteral("QListWidget#paneroDeleteList { border: 1px solid palette(midlight); border-radius: 8px;"
                                       " background: palette(base); padding: 5px 4px; }"
                                       "QListWidget#paneroDeleteList::item { padding: 1px 4px; border: none; }"));
    layout->addWidget(list);

    // ---- buttons: the verb, Cancel; permanent deletion defaults to Cancel
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    if (kind == Trash && cloudDrive.isEmpty()) { // cloud drives always ask (D-048)
        m_dontAsk = new QCheckBox(i18n("Do not ask again"), this);
        m_dontAsk->setToolTip(i18n("Settings › Advanced › Confirm Trash"));
        buttons->addWidget(m_dontAsk);
    }
    buttons->addStretch(1);
    auto *cancel = new QPushButton(Icon(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    auto *verb = new QPushButton(Icon(permanent(kind) ? QStringLiteral("edit-delete") : QStringLiteral("user-trash")),
                                 kind == NonEmptyFolders ? i18n("&Delete All")
                                 : permanent(kind)       ? i18n("&Delete Permanently")
                                                         : PANERO_TEXT(i18n("Move to &Trash"), i18n("Move to &Recycle Bin")),
                                 this);
    verb->setObjectName(QStringLiteral("paneroDeleteVerb"));
    const QString fill = permanent(kind) ? danger.name() : tint.name();
    verb->setStyleSheet(QStringLiteral("QPushButton#paneroDeleteVerb { background: %1; color: white; border: 1px solid %1;"
                                       " border-radius: 7px; padding: 6px 14px; }"
                                       "QPushButton#paneroDeleteVerb:hover { background: %2; }"
                                       "QPushButton#paneroDeleteVerb:focus { border: 2px solid palette(window-text); }")
                            .arg(fill, QColor(fill).lighter(112).name()));
    cancel->setStyleSheet(QStringLiteral("QPushButton { border-radius: 7px; padding: 6px 14px; }"));
    buttons->addWidget(cancel);
    if (kind == NonEmptyFolders && canSkip) {
        auto *skip = new QPushButton(i18np("&Skip This Folder", "&Skip These Folders", count), this);
        skip->setToolTip(i18n("Delete the other items and keep these folders"));
        skip->setStyleSheet(cancel->styleSheet());
        buttons->addWidget(skip);
        connect(skip, &QPushButton::clicked, this, [this]() { done(SkipResult); });
    }
    buttons->addWidget(verb);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(verb, &QPushButton::clicked, this, &QDialog::accept);
    QPushButton *byDefault = permanent(kind) ? cancel : verb;
    byDefault->setDefault(true);
    byDefault->setFocus(Qt::OtherFocusReason);

    setMinimumWidth(440);
    setMaximumWidth(560);
}

bool PaneroDeleteQuestion::ask(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders,
                               const QString &cloudDrive)
{
    QWidget *owner = parent ? parent->window() : nullptr;
    QPointer<PaneroDeleteQuestion> question = new PaneroDeleteQuestion(owner, kind, names, folders, cloudDrive, false);
    const bool yes = question->run() == Confirm;
    if (question) {
        if (yes && question->m_dontAsk && question->m_dontAsk->isChecked())
            KConfigGroup(static_cast<KConfigBase *>(krConfig), "Advanced").writeEntry("Confirm Trash", false);
        question->deleteLater();
    }
    return yes;
}

PaneroDeleteQuestion::Answer PaneroDeleteQuestion::askNonEmptyFolders(QWidget *parent, const QStringList &folders, bool canSkip)
{
    QWidget *owner = parent ? parent->window() : nullptr;
    const QSet<QString> all(folders.cbegin(), folders.cend());
    QPointer<PaneroDeleteQuestion> question = new PaneroDeleteQuestion(owner, NonEmptyFolders, folders, all, QString(), canSkip);
    const Answer answer = question->run();
    if (question)
        question->deleteLater();
    return answer;
}

PaneroDeleteQuestion::Answer PaneroDeleteQuestion::run()
{
    // non-modal on purpose (movable on GNOME); input to the rest of Panero is
    // blocked by the event filter until the question is answered
    setWindowModality(Qt::NonModal);
    qApp->installEventFilter(this);
    // the height the wrapped question needs at the width it gets (dev.4: Qt sized the
    // window for the wider, unwrapped title, and the second line cut the first one off)
    ensurePolished();
    const int width = qBound(minimumWidth(), sizeHint().width(), maximumWidth());
    setFixedSize(width, qMax(sizeHint().height(), heightForWidth(width)));
    show();
    layout()->activate();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // the title gets the height its wrapped lines need
        const QLabel *title = findChild<QLabel *>(QStringLiteral("paneroDeleteTitle"));
        fprintf(stderr, "ui: delete question title %s\n", title->height() >= title->heightForWidth(title->width()) ? "fits" : "cut");
    }
    bringForward();
    QEventLoop loop;
    connect(this, &QDialog::finished, &loop, &QEventLoop::quit);
    loop.exec();
    qApp->removeEventFilter(this);
    return result() == QDialog::Accepted ? Confirm : result() == SkipResult ? Skip : Cancel;
}

bool PaneroDeleteQuestion::belongsToMe(QObject *object) const
{
    if (auto *window = qobject_cast<QWindow *>(object))
        return window == windowHandle();
    if (object->isWidgetType())
        return static_cast<QWidget *>(object)->window() == this;
    if (auto *shortcut = qobject_cast<QShortcut *>(object))
        return shortcut->parentWidget() && shortcut->parentWidget()->window() == this;
    return false; // the main window's actions (shortcuts)
}

void PaneroDeleteQuestion::bringForward()
{
    raise();
    activateWindow();
}

bool PaneroDeleteQuestion::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::NonClientAreaMouseButtonPress:
    case QEvent::TouchBegin:
    case QEvent::TabletPress:
    case QEvent::ContextMenu:
        if (!belongsToMe(watched)) {
            QTimer::singleShot(0, this, &PaneroDeleteQuestion::bringForward);
            return true;
        }
        break;
    case QEvent::MouseButtonRelease:
    case QEvent::Wheel:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::Shortcut:
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::Drop:
        if (!belongsToMe(watched))
            return true;
        break;
    case QEvent::Close:
        // Panero's windows stay open while the question waits
        if (!belongsToMe(watched) && watched->isWidgetType() && static_cast<QWidget *>(watched)->isWindow()) {
            event->ignore();
            return true;
        }
        break;
    default:
        break;
    }
    return QDialog::eventFilter(watched, event);
}
