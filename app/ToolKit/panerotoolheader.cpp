/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotoolheader.h"
#include "panerotoolchrome.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QActionGroup>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>

namespace
{
const QList<int> iconSizes{16, 20, 24};
const QList<Qt::ToolButtonStyle> buttonStyles{
    Qt::ToolButtonIconOnly, Qt::ToolButtonTextOnly,
    Qt::ToolButtonTextBesideIcon, Qt::ToolButtonTextUnderIcon
};
const auto defaultSize = 20;
const auto defaultStyle = Qt::ToolButtonIconOnly;
const char groupProperty[] = "paneroGroup";
const auto spaceId = QStringLiteral("space");
// Until 0.2.0~dev.3 the photo's name sat where the space is now.
const auto formerTitleId = QStringLiteral("title");
}

PaneroToolHeader::PaneroToolHeader(const QString &title, const QString &settingsGroup, QWidget *parent)
    : PaneroBar(title, parent)
    , m_title(title)
    , m_settingsGroup(settingsGroup)
{
    setObjectName(QStringLiteral("toolHeader"));
    setContentsMargins(6, 2, 6, 2);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QToolBar::customContextMenuRequested, this, &PaneroToolHeader::showOptions);
    const int size = settings().readEntry("Icon Size", defaultSize);
    const int style = settings().readEntry("Button Style", int(defaultStyle));
    const int appliedSize = iconSizes.contains(size) ? size : defaultSize;
    setIconSize(QSize(appliedSize, appliedSize));
    setToolButtonStyle(buttonStyles.contains(Qt::ToolButtonStyle(style)) ? Qt::ToolButtonStyle(style) : defaultStyle);
    moreButton()->setFocusPolicy(Qt::NoFocus);
    static_cast<PaneroBarButton *>(moreButton())->follow(this);
    // Options are in the toolbar's right-click menu (no extra button, 5.12).
}

KConfigGroup PaneroToolHeader::settings() const
{
    return KConfigGroup(KSharedConfig::openConfig(), m_settingsGroup);
}

QAction *PaneroToolHeader::addCommand(const QString &id, Group group, const QIcon &icon, const QString &label)
{
    // Labels under icons line up even when a theme lacks the icon size.
    auto *command = new QAction(paneroUniformIcon(icon), label, parentWidget());
    command->setObjectName(id);
    command->setProperty(groupProperty, int(group));
    parentWidget()->addAction(command);
    m_commands.append(command);
    // The bar shows and hides the button, not the command: its key works all the same.
    auto *button = new PaneroBarButton(this);
    button->setDefaultAction(command);
    button->setFocusPolicy(Qt::NoFocus);
    button->follow(this);
    auto *item = new QWidgetAction(this);
    item->setObjectName(id);
    item->setDefaultWidget(button);
    m_items.insert(command, item);
    return command;
}

QAction *PaneroToolHeader::addWidgetCommand(const QString &id, Group group, const QIcon &icon, const QString &label, QWidget *widget)
{
    auto *command = new QWidgetAction(parentWidget());
    command->setIcon(icon);
    command->setText(label);
    command->setObjectName(id);
    command->setProperty(groupProperty, int(group));
    command->setDefaultWidget(widget);
    m_commands.append(command);
    m_items.insert(command, command);
    return command;
}

void PaneroToolHeader::addSpaceCommand()
{
    addWidgetCommand(spaceId, Group::Space, QIcon::fromTheme(QStringLiteral("distribute-horizontal-x")), i18n("Space"),
                     new QWidget(this));
}

QStringList PaneroToolHeader::savedList(const char *key, const QStringList &fallback) const
{
    QStringList ids = settings().readEntry(key, fallback);
    std::replace(ids.begin(), ids.end(), formerTitleId, spaceId);
    if (qstrcmp(key, "Hidden") == 0)
        ids.removeAll(spaceId);
    return ids;
}

void PaneroToolHeader::addSpacer(bool expanding)
{
    m_spacers.append(addSpace(expanding, 12));
}

QWidget *PaneroToolHeader::widgetFor(QAction *command) const
{
    return widgetForAction(m_items.value(command));
}

void PaneroToolHeader::restoreCommands()
{
    QStringList order = savedList("Order", m_defaultOrder);
    const auto hidden = savedList("Hidden", {});
    for (auto *command : m_commands) {
        removeAction(m_items.value(command));
        if (!order.contains(command->objectName()))
            order.append(command->objectName());
    }
    qDeleteAll(m_spacers);
    m_spacers.clear();
    int previousGroup = -1;
    bool spacePlaced = false;
    for (const QString &id : order) {
        QAction *command = nullptr;
        for (auto *candidate : qAsConst(m_commands)) {
            if (candidate->objectName() == id)
                command = candidate;
        }
        if (!command)
            continue;
        if (id == spaceId) {
            addSpacer(true);
            spacePlaced = true;
            previousGroup = -1;
            continue;
        }
        if (hidden.contains(id))
            continue;
        const int group = command->property(groupProperty).toInt();
        if (previousGroup >= 0 && group != previousGroup)
            addSpacer(false);
        QAction *item = m_items.value(command);
        item->setVisible(true); // it may have been in the "…" menu
        addAction(item);
        if (auto *button = widgetForAction(item))
            button->installEventFilter(this);
        previousGroup = group;
    }
    if (!spacePlaced)
        addSpacer(true);
}

QList<QAction *> PaneroToolHeader::visibleCommands() const
{
    QStringList order = savedList("Order", m_defaultOrder);
    const auto hidden = savedList("Hidden", {});
    for (auto *command : m_commands) {
        if (!order.contains(command->objectName()))
            order.append(command->objectName());
    }
    QList<QAction *> result;
    int previousGroup = -1;
    for (const QString &id : qAsConst(order)) {
        if (id == spaceId || hidden.contains(id))
            continue;
        for (auto *command : m_commands) {
            if (command->objectName() != id)
                continue;
            const int group = command->property(groupProperty).toInt();
            if (previousGroup >= 0 && group != previousGroup)
                result.append(nullptr);
            result.append(command);
            previousGroup = group;
        }
    }
    return result;
}

bool PaneroToolHeader::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ContextMenu) {
        showOptions(mapFromGlobal(static_cast<QContextMenuEvent *>(event)->globalPos()));
        return true;
    }
    return PaneroBar::eventFilter(watched, event);
}

void PaneroToolHeader::showOptions(const QPoint &point)
{
    QMenu menu(this);
    auto *sizes = menu.addMenu(i18n("Icon Size"));
    auto *sizeGroup = new QActionGroup(sizes); // radio bullets, as in Panero's other menus (D-046)
    const QStringList sizeNames{i18n("Small (16 px)"), i18n("Medium (20 px)"), i18n("Large (24 px)")};
    for (int i = 0; i < iconSizes.size(); ++i) {
        const int size = iconSizes.at(i);
        auto *action = sizes->addAction(sizeNames.at(i));
        action->setCheckable(true);
        sizeGroup->addAction(action);
        action->setChecked(iconSize().width() == size);
        connect(action, &QAction::triggered, this, [this, size]() {
            setIconSize(QSize(size, size));
            auto config = settings();
            config.writeEntry("Icon Size", size);
            config.sync();
        });
    }
    auto *labels = menu.addMenu(i18n("Text Position"));
    auto *labelGroup = new QActionGroup(labels);
    const QStringList labelNames{i18n("Icons Only"), i18n("Text Only"), i18n("Text Beside Icons"), i18n("Text Under Icons")};
    for (int i = 0; i < buttonStyles.size(); ++i) {
        const auto style = buttonStyles.at(i);
        auto *action = labels->addAction(labelNames.at(i));
        action->setCheckable(true);
        labelGroup->addAction(action);
        action->setChecked(toolButtonStyle() == style);
        connect(action, &QAction::triggered, this, [this, style]() {
            setToolButtonStyle(style);
            auto config = settings();
            config.writeEntry("Button Style", int(style));
            config.sync();
        });
    }
    menu.addAction(i18n("Configure Toolbar…"), this, &PaneroToolHeader::configureCommands);
    menu.exec(mapToGlobal(point));
}

void PaneroToolHeader::configureCommands()
{
    QDialog dialog(this);
    dialog.setWindowTitle(i18nc("@title:window, %1 is a tool name", "Configure %1 Toolbar", m_title));
    dialog.resize(360, 440);
    auto *layout = new QVBoxLayout(&dialog);
    auto *hint = new QLabel(i18n("Check the buttons to show and move them to change their order. Buttons above the space sit on the left, the others on the right."), &dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *list = new QListWidget(&dialog);
    layout->addWidget(list, 1);
    auto config = settings();
    auto populate = [this, list](QStringList order, const QStringList &hidden) {
        list->clear();
        for (auto *action : m_commands) {
            if (!order.contains(action->objectName()))
                order.append(action->objectName());
        }
        for (const auto &id : order) {
            for (auto *action : m_commands) {
                if (action->objectName() == id) {
                    auto *item = new QListWidgetItem(action->icon(), KLocalizedString::removeAcceleratorMarker(action->text()), list);
                    item->setData(Qt::UserRole, id);
                    if (id == spaceId)
                        item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
                    else
                        item->setCheckState(hidden.contains(id) ? Qt::Unchecked : Qt::Checked);
                    break;
                }
            }
        }
        list->setCurrentRow(0);
    };
    populate(savedList("Order", m_defaultOrder), savedList("Hidden", {}));
    list->setFocus();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, &dialog);
    auto move = [list](int offset) {
        const int from = list->currentRow();
        const int to = from + offset;
        if (from >= 0 && to >= 0 && to < list->count()) {
            list->insertItem(to, list->takeItem(from));
            list->setCurrentRow(to);
        }
    };
    auto *up = new QPushButton(i18n("Move &Up"), &dialog);
    auto *down = new QPushButton(i18n("Move &Down"), &dialog);
    up->setAutoDefault(false);
    down->setAutoDefault(false);
    buttons->button(QDialogButtonBox::RestoreDefaults)->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    auto *orderButtons = new QHBoxLayout;
    orderButtons->addWidget(up);
    orderButtons->addWidget(down);
    orderButtons->addStretch();
    layout->addLayout(orderButtons);
    layout->addWidget(buttons);
    connect(up, &QPushButton::clicked, &dialog, [move]() { move(-1); });
    connect(down, &QPushButton::clicked, &dialog, [move]() { move(1); });
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &dialog, [this, populate]() { populate(m_defaultOrder, {}); });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QStringList order;
    QStringList hidden;
    for (int row = 0; row < list->count(); ++row) {
        const auto *item = list->item(row);
        const auto id = item->data(Qt::UserRole).toString();
        order.append(id);
        if (id != spaceId && item->checkState() == Qt::Unchecked)
            hidden.append(id);
    }
    config.writeEntry("Order", order);
    config.writeEntry("Hidden", hidden);
    config.sync();
    restoreCommands();
}
