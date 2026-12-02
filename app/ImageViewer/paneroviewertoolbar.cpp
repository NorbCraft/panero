/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroviewertoolbar.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace
{
// The header bar's own group (D-037): its default order applies once to
// everyone, also to users of the earlier toolbar ("Image Viewer Toolbar").
KConfigGroup settings()
{
    return KConfigGroup(KSharedConfig::openConfig(), "Image Viewer Header");
}

const QList<int> iconSizes{16, 20, 24};
const QList<Qt::ToolButtonStyle> buttonStyles{
    Qt::ToolButtonIconOnly, Qt::ToolButtonTextOnly,
    Qt::ToolButtonTextBesideIcon, Qt::ToolButtonTextUnderIcon
};
const auto defaultSize = 20;
const auto defaultStyle = Qt::ToolButtonIconOnly;
const char groupProperty[] = "paneroGroup";
const auto titleId = QStringLiteral("title");
}

PaneroViewerToolbar::PaneroViewerToolbar(QWidget *parent)
    : QToolBar(i18n("Image Viewer"), parent)
{
    setObjectName(QStringLiteral("imageViewerToolbar"));
    setMovable(false);
    setFloatable(false);
    setContentsMargins(6, 2, 6, 2);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QToolBar::customContextMenuRequested, this, &PaneroViewerToolbar::showOptions);
    const int size = settings().readEntry("Icon Size", defaultSize);
    const int style = settings().readEntry("Button Style", int(defaultStyle));
    const int appliedSize = iconSizes.contains(size) ? size : defaultSize;
    setIconSize(QSize(appliedSize, appliedSize));
    setToolButtonStyle(buttonStyles.contains(Qt::ToolButtonStyle(style)) ? Qt::ToolButtonStyle(style) : defaultStyle);
    // Options are in the toolbar's right-click menu (no extra button, 5.12).
}

QAction *PaneroViewerToolbar::addCommand(const QString &id, Group group, const QIcon &icon, const QString &label)
{
    auto *command = new QAction(icon, label, parentWidget());
    command->setObjectName(id);
    command->setProperty(groupProperty, int(group));
    parentWidget()->addAction(command);
    m_commands.append(command);
    return command;
}

QAction *PaneroViewerToolbar::addWidgetCommand(const QString &id, Group group, const QIcon &icon, const QString &label, QWidget *widget)
{
    auto *command = new QWidgetAction(parentWidget());
    command->setIcon(icon);
    command->setText(label);
    command->setObjectName(id);
    command->setProperty(groupProperty, int(group));
    command->setDefaultWidget(widget);
    m_commands.append(command);
    return command;
}

QAction *PaneroViewerToolbar::addSpacer(bool expanding)
{
    auto *spacer = new QWidget(this);
    if (expanding)
        spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    else
        spacer->setFixedWidth(12);
    auto *action = new QWidgetAction(this);
    action->setDefaultWidget(spacer);
    addAction(action);
    m_spacers.append(action);
    return action;
}

void PaneroViewerToolbar::restoreCommands()
{
    const auto config = settings();
    QStringList order = config.readEntry("Order", m_defaultOrder);
    const auto hidden = config.readEntry("Hidden", QStringList());
    for (auto *command : m_commands) {
        removeAction(command);
        if (!order.contains(command->objectName()))
            order.append(command->objectName());
    }
    qDeleteAll(m_spacers);
    m_spacers.clear();
    int previousGroup = -1;
    bool titlePlaced = false;
    for (const QString &id : order) {
        QAction *command = nullptr;
        for (auto *candidate : qAsConst(m_commands)) {
            if (candidate->objectName() == id)
                command = candidate;
        }
        if (!command)
            continue;
        const bool title = id == titleId;
        if (hidden.contains(id)) {
            // Without the title, the commands after its place still go right.
            if (title) {
                addSpacer(true);
                titlePlaced = true;
                previousGroup = -1;
            }
            continue;
        }
        const int group = command->property(groupProperty).toInt();
        if (title) {
            addSpacer(true);
        } else if (previousGroup >= 0 && group != previousGroup) {
            addSpacer(false);
        }
        addAction(command);
        if (auto *button = widgetForAction(command))
            button->installEventFilter(this);
        if (title) {
            addSpacer(true);
            titlePlaced = true;
            previousGroup = -1;
        } else {
            previousGroup = group;
        }
    }
    if (!titlePlaced)
        addSpacer(true);
}

bool PaneroViewerToolbar::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ContextMenu) {
        showOptions(mapFromGlobal(static_cast<QContextMenuEvent *>(event)->globalPos()));
        return true;
    }
    return QToolBar::eventFilter(watched, event);
}

void PaneroViewerToolbar::showOptions(const QPoint &point)
{
    QMenu menu(this);
    auto *sizes = menu.addMenu(i18n("Icon Size"));
    const QStringList sizeNames{i18n("Small (16 px)"), i18n("Medium (20 px)"), i18n("Large (24 px)")};
    for (int i = 0; i < iconSizes.size(); ++i) {
        const int size = iconSizes.at(i);
        auto *action = sizes->addAction(sizeNames.at(i));
        action->setCheckable(true);
        action->setChecked(iconSize().width() == size);
        connect(action, &QAction::triggered, this, [this, size]() {
            setIconSize(QSize(size, size));
            auto config = settings();
            config.writeEntry("Icon Size", size);
            config.sync();
        });
    }
    auto *labels = menu.addMenu(i18n("Text Position"));
    const QStringList labelNames{i18n("Icons Only"), i18n("Text Only"), i18n("Text Beside Icons"), i18n("Text Under Icons")};
    for (int i = 0; i < buttonStyles.size(); ++i) {
        const auto style = buttonStyles.at(i);
        auto *action = labels->addAction(labelNames.at(i));
        action->setCheckable(true);
        action->setChecked(toolButtonStyle() == style);
        connect(action, &QAction::triggered, this, [this, style]() {
            setToolButtonStyle(style);
            auto config = settings();
            config.writeEntry("Button Style", int(style));
            config.sync();
        });
    }
    menu.addAction(i18n("Configure Toolbar…"), this, &PaneroViewerToolbar::configureCommands);
    menu.exec(mapToGlobal(point));
}

void PaneroViewerToolbar::configureCommands()
{
    QDialog dialog(this);
    dialog.setWindowTitle(i18n("Configure Image Viewer Toolbar"));
    dialog.resize(360, 440);
    auto *layout = new QVBoxLayout(&dialog);
    auto *hint = new QLabel(i18n("Check the buttons to show and move them to change their order. Buttons above the photo name sit on the left, the others on the right."), &dialog);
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
                    auto *item = new QListWidgetItem(action->icon(), action->text(), list);
                    item->setData(Qt::UserRole, id);
                    item->setCheckState(hidden.contains(id) ? Qt::Unchecked : Qt::Checked);
                    break;
                }
            }
        }
        list->setCurrentRow(0);
    };
    populate(config.readEntry("Order", m_defaultOrder), config.readEntry("Hidden", QStringList()));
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
        if (item->checkState() == Qt::Unchecked)
            hidden.append(id);
    }
    config.writeEntry("Order", order);
    config.writeEntry("Hidden", hidden);
    config.sync();
    restoreCommands();
}
