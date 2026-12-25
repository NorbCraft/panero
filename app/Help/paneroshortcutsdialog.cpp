/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroshortcutsdialog.h"
#include "../Dialogs/panerofit.h"

#include <QAction>
#include <QDialogButtonBox>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QPushButton>
#include <QPixmap>
#include <QSet>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>
#include <KXmlGui/KXmlGuiWindow>

#include <algorithm>

namespace
{
const int SearchRole = Qt::UserRole + 1;

QPointer<PaneroShortcutsDialog> s_dialog;

QString plainText(const QAction *action)
{
    QString text = KLocalizedString::removeAcceleratorMarker(action->text());
    if (text.isEmpty())
        text = KLocalizedString::removeAcceleratorMarker(action->iconText());
    if (text.isEmpty())
        text = action->objectName();
    text.replace(QLatin1String("..."), QString()).replace(QChar(0x2026), QString());
    return text.trimmed();
}

/// which top-level menu each action is in (submenus count for their top menu)
void walkMenu(const QMenu *menu, const QString &group, QHash<const QAction *, QString> *groups,
              QSet<const QMenu *> *visited)
{
    if (!menu || visited->contains(menu))
        return;
    visited->insert(menu);
    const QList<QAction *> actions = menu->actions();
    for (const QAction *a : actions) {
        if (a->isSeparator())
            continue;
        if (!groups->contains(a))
            groups->insert(a, group);
        if (a->menu())
            walkMenu(a->menu(), group, groups, visited);
    }
}

struct Row {
    QString command;
    QString keys;
    QString search;
    QIcon icon;
};
} // namespace

PaneroShortcutsDialog::PaneroShortcutsDialog(KXmlGuiWindow *window)
    : QDialog(window)
    , m_window(window)
{
    setObjectName(QStringLiteral("PaneroShortcuts"));
    setWindowTitle(i18n("Keyboard Shortcuts"));
    setAttribute(Qt::WA_DeleteOnClose);

    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(i18n("Every keyboard shortcut of the Panero window. Type a command or a key to filter."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_filter = new QLineEdit(this);
    m_filter->setObjectName(QStringLiteral("PaneroShortcutsFilter"));
    m_filter->setPlaceholderText(i18n("Filter, e.g. \"copy\" or \"Ctrl+T\""));
    m_filter->setClearButtonEnabled(true);
    layout->addWidget(m_filter);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("PaneroShortcutsList"));
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({i18n("Command"), i18n("Shortcut")});
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    layout->addWidget(m_tree, 1);

    m_count = new QLabel(this);
    m_count->setEnabled(false); // secondary text colour
    layout->addWidget(m_count);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *change = buttons->addButton(i18n("C&hange Shortcuts…"), QDialogButtonBox::ActionRole);
    change->setObjectName(QStringLiteral("PaneroShortcutsChange"));
    change->setIcon(QIcon::fromTheme(QStringLiteral("configure-shortcuts")));
    change->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    connect(change, &QPushButton::clicked, this, [this]() {
        QPointer<KXmlGuiWindow> window(m_window);
        close();
        // the shortcut editor is modal: open it after this window is gone
        QTimer::singleShot(0, window, [window]() {
            if (!window)
                return;
            if (QAction *editor = window->actionCollection()->action(QStringLiteral("options_configure_keybinding")))
                editor->trigger();
        });
    });
    connect(m_filter, &QLineEdit::textChanged, this, &PaneroShortcutsDialog::applyFilter);

    fill();
    resize(PaneroFit::onScreen(this, QSize(660, 680)));
    m_filter->setFocus();
}

void PaneroShortcutsDialog::showFor(KXmlGuiWindow *window)
{
    if (!s_dialog)
        s_dialog = new PaneroShortcutsDialog(window);
    s_dialog->show();
    s_dialog->raise();
    s_dialog->activateWindow();
    s_dialog->m_filter->setFocus();
}

void PaneroShortcutsDialog::fill()
{
    m_tree->clear();
    // groups: the menus of the menu bar in their order (also when the menu bar is hidden:
    // the menu button shows the same menus), the rest under "Panels and Other"
    QHash<const QAction *, QString> groupOf;
    QStringList order;
    QSet<const QMenu *> visited;
    if (QMenuBar *bar = m_window->menuBar()) {
        const QList<QAction *> menus = bar->actions();
        for (const QAction *top : menus) {
            if (!top->menu())
                continue;
            const QString title = KLocalizedString::removeAcceleratorMarker(top->text());
            if (!order.contains(title))
                order << title;
            walkMenu(top->menu(), title, &groupOf, &visited);
        }
    }
    const QString other = i18n("Panels and Other");
    order << other;

    QHash<QString, QVector<Row>> rows;
    QSet<QString> seen;
    int total = 0;
    const QList<QAction *> actions = m_window->actionCollection()->actions();
    for (const QAction *a : actions) {
        if (a->isSeparator())
            continue;
        const QList<QKeySequence> shortcuts = a->shortcuts();
        QStringList keys;
        QStringList portable;
        for (const QKeySequence &k : shortcuts) {
            if (k.isEmpty())
                continue;
            keys << k.toString(QKeySequence::NativeText);
            portable << k.toString(QKeySequence::PortableText);
        }
        if (keys.isEmpty())
            continue;
        Row row;
        row.command = plainText(a);
        row.keys = keys.join(QStringLiteral(",  "));
        row.icon = a->icon();
        const QString group = groupOf.value(a, other);
        const QString key = group + QLatin1Char('\n') + row.command + QLatin1Char('\n') + row.keys;
        if (seen.contains(key))
            continue;
        seen.insert(key);
        row.search = (row.command + QLatin1Char(' ') + row.keys + QLatin1Char(' ') + portable.join(QLatin1Char(' '))
                      + QLatin1Char(' ') + group + QLatin1Char(' ') + a->toolTip())
                         .toLower();
        rows[group].append(row);
        ++total;
    }

    QFont bold = m_tree->font();
    bold.setBold(true);
    // commands without an icon keep the text column aligned with the others
    const int iconSize = style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, m_tree);
    QPixmap blank(iconSize, iconSize);
    blank.fill(Qt::transparent);
    const QIcon noIcon(blank);
    for (const QString &group : qAsConst(order)) {
        QVector<Row> list = rows.value(group);
        if (list.isEmpty())
            continue;
        std::sort(list.begin(), list.end(), [](const Row &a, const Row &b) {
            return QString::localeAwareCompare(a.command, b.command) < 0;
        });
        auto *header = new QTreeWidgetItem(m_tree, {group});
        header->setFirstColumnSpanned(true);
        header->setFont(0, bold);
        header->setFlags(Qt::ItemIsEnabled);
        header->setData(0, SearchRole, group.toLower());
        for (const Row &r : qAsConst(list)) {
            auto *item = new QTreeWidgetItem(header, {r.command, r.keys});
            item->setIcon(0, r.icon.isNull() ? noIcon : r.icon);
            item->setData(0, SearchRole, r.search);
            item->setToolTip(0, r.command);
        }
    }
    m_tree->expandAll();
    m_tree->setProperty("total", total);
    applyFilter(m_filter->text());
}

void PaneroShortcutsDialog::applyFilter(const QString &text)
{
    const QStringList words = text.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    int shown = 0;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *header = m_tree->topLevelItem(g);
        int visible = 0;
        for (int i = 0; i < header->childCount(); ++i) {
            QTreeWidgetItem *item = header->child(i);
            const QString haystack = item->data(0, SearchRole).toString();
            bool match = true;
            for (const QString &w : words) {
                if (!haystack.contains(w)) {
                    match = false;
                    break;
                }
            }
            item->setHidden(!match);
            if (match)
                ++visible;
        }
        header->setHidden(visible == 0);
        shown += visible;
    }
    const int total = m_tree->property("total").toInt();
    m_count->setText(words.isEmpty() ? i18np("1 shortcut", "%1 shortcuts", total)
                                     : i18n("%1 of %2 shortcuts", shown, total));
}
