/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropopupparts.h"

#include "paneropopup.h"
#include "../ToolKit/panerocolours.h"

#include <QAction>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QFontComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>

#include <cstdio>

namespace
{
const char *Group = "Panero Popups";

bool dark(const QWidget *widget)
{
    return widget->palette().color(QPalette::Window).lightness() < 128;
}
} // namespace

QString PaneroPopupParts::fieldSheet()
{
    // a rounded border needs the arrows drawn by the sheet too (Fusion's own are cut off),
    // grey chevrons from resources.qrc that read on light and dark fields
    return QString(QStringLiteral(
        "QLineEdit, QComboBox, QAbstractSpinBox { border: 1px solid palette(mid);"
        " border-radius: 7px; padding: 5px 8px; background: palette(base); }"
        "QComboBox, QAbstractSpinBox { padding-right: 24px; }"
        "QLineEdit:focus, QComboBox:focus, QAbstractSpinBox:focus { border: 2px solid palette(highlight); padding: 4px 7px; }"
        "QComboBox:focus, QAbstractSpinBox:focus { padding-right: 23px; }"
        "QLineEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled { color: %1; }"
        "QComboBox::drop-down { subcontrol-origin: border; subcontrol-position: center right; width: 24px; border: none; }"
        "QComboBox::down-arrow { image: url(:/icons/panero-chevron-down.svg); width: 12px; height: 12px; }"
        "QAbstractSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; width: 22px; border: none; margin-top: 2px; }"
        "QAbstractSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; width: 22px; border: none; margin-bottom: 2px; }"
        "QAbstractSpinBox::up-arrow { image: url(:/icons/panero-chevron-up.svg); width: 10px; height: 10px; }"
        "QAbstractSpinBox::down-arrow { image: url(:/icons/panero-chevron-down.svg); width: 10px; height: 10px; }"
        "QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off,"
        " QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off { image: none; }"
        "QComboBox QLineEdit, QAbstractSpinBox QLineEdit { border: none; padding: 0px; background: transparent; }"
        // the list opens under the field, its rows as in the panels' menus (styleComboLists())
        "QComboBox { combobox-popup: 0; }"
        "QComboBox QAbstractItemView { border: 1px solid palette(mid); border-radius: 0px; padding: 4px;"
        " background: palette(base); color: palette(text); outline: 0px; }"
        "QComboBox QAbstractItemView::item { min-height: 26px; padding: 0px 8px; border: none; border-radius: 5px; }"
        "QComboBox QAbstractItemView::item:selected { background: palette(highlight); color: palette(highlighted-text); }"
        "QComboBox QAbstractItemView::item:disabled { color: %1; }"))
        .arg(dimmedText().name());
}

QColor PaneroPopupParts::dimmedText()
{
    return PaneroColours::quiet(QApplication::palette());
}

void PaneroPopupParts::styleField(QWidget *field)
{
    field->setStyleSheet(fieldSheet());
    styleComboLists(field);
}

void PaneroPopupParts::styleComboLists(QWidget *root)
{
    if (!root)
        return;
    QList<QComboBox *> combos = root->findChildren<QComboBox *>();
    if (auto *combo = qobject_cast<QComboBox *>(root))
        combos.prepend(combo);
    for (QComboBox *combo : qAsConst(combos)) {
        roomForText(combo);
        // the sheet's ::item rules need a styled delegate; a font list draws each font itself
        if (qobject_cast<QFontComboBox *>(combo) || qobject_cast<QStyledItemDelegate *>(combo->itemDelegate()))
            continue;
        combo->setItemDelegate(new QStyledItemDelegate(combo));
    }
}

void PaneroPopupParts::roomForText(QComboBox *combo)
{
    if (combo->sizeAdjustPolicy() != QComboBox::AdjustToContentsOnFirstShow || qobject_cast<QFontComboBox *>(combo))
        return;
    // With a style sheet Qt reckons the field four pixels narrower than its longest text:
    // the last letter was cut (review 10-16)
    const QFontMetrics metrics = combo->fontMetrics();
    int widest = 0;
    for (int i = 0; i < combo->count(); ++i)
        widest = qMax(widest, metrics.horizontalAdvance(combo->itemText(i)));
    const int letter = qMax(1, metrics.horizontalAdvance(QLatin1Char('X')));
    if (widest > 0)
        combo->setMinimumContentsLength((widest + 4 + letter - 1) / letter);
}

QLabel *PaneroPopupParts::note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText); // it may name a file: never read as HTML
    label->setText(text);
    label->setWordWrap(true);
    QPalette p = label->palette();
    QColor c = p.color(QPalette::WindowText);
    c.setAlphaF(0.68);
    p.setColor(QPalette::WindowText, c);
    label->setPalette(p);
    return label;
}

QLabel *PaneroPopupParts::problemLine(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("paneroPopupProblem"));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    QPalette p = label->palette();
    p.setColor(QPalette::WindowText, dark(parent) ? QColor(0xff, 0x8a, 0x7a) : PaneroPopup::toneColor(PaneroPopup::Danger));
    label->setPalette(p);
    label->hide();
    return label;
}

void PaneroPopupParts::setProblem(QLabel *line, const QString &text)
{
    if (line->text() == text && line->isVisible() == !text.isEmpty())
        return;
    line->setText(text);
    line->setVisible(!text.isEmpty());
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: popup problem \"%s\"\n", qPrintable(text));
    for (QWidget *w = line->parentWidget(); w; w = w->parentWidget()) {
        if (auto *popup = qobject_cast<PaneroPopup *>(w)) {
            popup->updateSize();
            break;
        }
    }
}

QWidget *PaneroPopupParts::form(QWidget *parent, const QList<QPair<QString, QWidget *>> &rows)
{
    auto *w = new QWidget(parent);
    auto *grid = new QGridLayout(w);
    grid->setContentsMargins(0, 6, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    int r = 0;
    for (const auto &row : rows) {
        if (!row.first.isEmpty()) {
            QLabel *label = note(row.first, w);
            label->setWordWrap(false);
            label->setBuddy(row.second);
            grid->addWidget(label, r, 0, Qt::AlignRight | Qt::AlignVCenter);
        }
        row.second->setParent(w);
        grid->addWidget(row.second, r, 1);
        ++r;
    }
    grid->setColumnStretch(1, 1);
    return w;
}

QString PaneroPopupParts::nameProblem(const QString &name, bool exists, bool folder)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return QString(); // the button stays greyed; nothing to say yet
    if (trimmed == QLatin1String(".") || trimmed == QLatin1String(".."))
        return i18n("“%1” cannot be used as a name.", trimmed);
    if (name.contains(QLatin1Char('/')))
        return i18n("A name cannot contain “/”.");
    if (name.toUtf8().size() > 255)
        return i18n("The name is too long.");
    if (exists)
        return folder ? i18n("A folder named “%1” is already here.", trimmed) : i18n("An item named “%1” is already here.", trimmed);
    return QString();
}

// ---- PaneroSegments

PaneroSegments::PaneroSegments(const QStringList &labels, int current, QWidget *parent)
    : QWidget(parent)
    , m_group(new QButtonGroup(this))
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    for (int i = 0; i < labels.size(); ++i) {
        auto *b = new QPushButton(labels.at(i), this);
        b->setCheckable(true);
        b->setChecked(i == current);
        b->setAutoDefault(false);
        const QString radius = labels.size() == 1 ? QStringLiteral("border-radius: 7px;")
            : i == 0                              ? QStringLiteral("border-top-left-radius: 7px; border-bottom-left-radius: 7px;")
            : i == labels.size() - 1              ? QStringLiteral("border-top-right-radius: 7px; border-bottom-right-radius: 7px;")
                                                  : QString();
        b->setStyleSheet(QStringLiteral("QPushButton { border: 1px solid palette(mid); padding: 5px 12px; background: palette(base); %1 }"
                                        "QPushButton:checked { background: palette(highlight); color: palette(highlighted-text);"
                                        " border-color: palette(highlight); }"
                                        "QPushButton:focus { border: 2px solid palette(highlight); }")
                             .arg(radius));
        m_group->addButton(b, i);
        row->addWidget(b);
    }
    row->addStretch(1);
    connect(m_group, &QButtonGroup::idClicked, this, &PaneroSegments::currentChanged);
}

int PaneroSegments::current() const
{
    return m_group->checkedId();
}

void PaneroSegments::setCurrent(int index)
{
    if (QAbstractButton *b = m_group->button(index))
        b->setChecked(true);
}

QPushButton *PaneroSegments::button(int index) const
{
    return qobject_cast<QPushButton *>(m_group->button(index));
}

// ---- PaneroChips

PaneroChips::PaneroChips(QWidget *parent)
    : QWidget(parent)
    , m_row(new QHBoxLayout(this))
{
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(6);
    m_row->addStretch(1);
}

void PaneroChips::setChips(const QList<QPair<QString, QString>> &chips, const QIcon &icon, int limit)
{
    while (m_row->count() > 1) {
        QLayoutItem *item = m_row->takeAt(0);
        delete item->widget();
        delete item;
    }
    m_count = 0;
    for (const auto &chip : chips) {
        if (m_count == limit)
            break;
        QString label = chip.first;
        if (label.size() > 24)
            label = label.left(22) + QStringLiteral("…");
        auto *b = new QPushButton(icon, label, this);
        b->setObjectName(QStringLiteral("paneroChip"));
        b->setAutoDefault(false);
        b->setToolTip(chip.second);
        b->setStyleSheet(QStringLiteral("QPushButton#paneroChip { border: 1px solid palette(midlight); border-radius: 13px;"
                                        " padding: 3px 10px; background: palette(base); }"
                                        "QPushButton#paneroChip:hover { border-color: palette(highlight); }"
                                        "QPushButton#paneroChip:focus { border: 2px solid palette(highlight); }"));
        const QString value = chip.second;
        connect(b, &QPushButton::clicked, this, [this, value]() { Q_EMIT chosen(value); });
        m_row->insertWidget(m_count++, b);
    }
    setVisible(m_count > 0);
}

// ---- PaneroPathField

PaneroPathField::PaneroPathField(QWidget *parent)
    : QWidget(parent)
    , m_edit(new QLineEdit(this))
    , m_browse(new QToolButton(this))
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    PaneroPopupParts::styleField(m_edit);
    m_edit->setMinimumWidth(300);
    // completion of local folders (a model that reads in its own thread)
    auto *model = new QFileSystemModel(this);
    model->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Hidden);
    model->setRootPath(QString());
    auto *completer = new QCompleter(model, this);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    m_edit->setCompleter(completer);
    completer->popup()->installEventFilter(this); // installed after QCompleter's own filter, so it runs first
    row->addWidget(m_edit, 1);
    m_browse->setIcon(QIcon::fromTheme(QStringLiteral("folder-open")));
    m_browse->setToolTip(i18n("Choose a folder"));
    m_browse->setAutoRaise(true);
    row->addWidget(m_browse);
    connect(m_edit, &QLineEdit::textChanged, this, &PaneroPathField::textChanged);
    connect(m_browse, &QToolButton::clicked, this, [this]() {
        const QUrl current = url();
        const QString start = current.isLocalFile() ? current.toLocalFile() : QDir::homePath();
        const QString chosen = QFileDialog::getExistingDirectory(window(), i18n("Choose a Folder"), start);
        if (!chosen.isEmpty())
            setText(display(QUrl::fromLocalFile(chosen)));
    });
}

bool PaneroPathField::eventFilter(QObject *watched, QEvent *event)
{
    // Enter while the completion list is open but nothing in it is chosen: the list
    // closes and Enter goes on to the pop-up's button, so a typed path needs one Enter.
    // With a folder chosen in the list, Enter takes it (to go on typing below it).
    QAbstractItemView *list = m_edit->completer() ? m_edit->completer()->popup() : nullptr;
    if (watched == list && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && !(key->modifiers() & ~Qt::KeypadModifier)
            && list->selectionModel()->selectedIndexes().isEmpty()) {
            list->hide();
            QKeyEvent again(QEvent::KeyPress, key->key(), key->modifiers(), key->text());
            QCoreApplication::sendEvent(m_edit, &again);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

QString PaneroPathField::text() const
{
    return m_edit->text();
}

void PaneroPathField::setText(const QString &text)
{
    m_edit->setText(text);
}

QUrl PaneroPathField::url(const QUrl &base) const
{
    QString text = m_edit->text().trimmed();
    if (text.isEmpty())
        return QUrl();
    if (text == QLatin1String("~") || text.startsWith(QLatin1String("~/")))
        text = QDir::homePath() + text.mid(1);
    if (text.startsWith(QLatin1Char('/')))
        return QUrl::fromLocalFile(QDir::cleanPath(text));
    const QUrl typed(text);
    if (typed.isValid() && !typed.scheme().isEmpty() && typed.scheme().size() > 1)
        return typed;
    if (base.isValid()) {
        QUrl joined = base;
        joined.setPath(QDir::cleanPath(base.path() + QLatin1Char('/') + text));
        return joined;
    }
    return QUrl::fromLocalFile(QDir::cleanPath(QDir::home().absoluteFilePath(text)));
}

QString PaneroPathField::display(const QUrl &url)
{
    if (!url.isLocalFile())
        return url.toDisplayString(QUrl::PreferLocalFile);
    const QString path = url.toLocalFile();
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    return path;
}

// ---- PaneroMoreOptions

PaneroMoreOptions::PaneroMoreOptions(const QString &key, PaneroPopup *popup)
    : QWidget(popup)
    , m_key(key)
    , m_popup(popup)
    , m_toggle(new QPushButton(this))
{
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(8);
    m_toggle->setObjectName(QStringLiteral("paneroMoreOptions"));
    m_toggle->setFlat(true);
    m_toggle->setAutoDefault(false);
    m_toggle->setText(i18n("More options"));
    m_toggle->setStyleSheet(QStringLiteral("QPushButton#paneroMoreOptions { text-align: left; padding: 2px 0; }"));
    box->addWidget(m_toggle, 0, Qt::AlignLeft);
    m_open = KConfigGroup(KSharedConfig::openConfig(), Group).readEntry(m_key, false);
    m_toggle->setIcon(QIcon::fromTheme(m_open ? QStringLiteral("pan-down-symbolic") : QStringLiteral("pan-end-symbolic")));
    connect(m_toggle, &QPushButton::clicked, this, [this]() {
        setOpen(!m_open);
        KConfigGroup settings(KSharedConfig::openConfig(), Group);
        settings.writeEntry(m_key, m_open);
        settings.sync();
    });
}

void PaneroMoreOptions::setContent(QWidget *content)
{
    m_content = content;
    content->setParent(this);
    layout()->addWidget(content);
    content->setVisible(m_open);
}

void PaneroMoreOptions::setOpen(bool open)
{
    m_open = open;
    m_toggle->setIcon(QIcon::fromTheme(open ? QStringLiteral("pan-down-symbolic") : QStringLiteral("pan-end-symbolic")));
    if (m_content)
        m_content->setVisible(open);
    m_popup->updateSize();
}

// ---- PaneroFieldPopup

PaneroFieldPopup::PaneroFieldPopup(QWidget *parent, const QString &heading, const QString &text, const QIcon &badge)
    : PaneroPopup(parent, Question, heading, text)
    , m_field(new QLineEdit(this))
    , m_problem(PaneroPopupParts::problemLine(this))
{
    if (!badge.isNull())
        setBadgeIcon(badge);
    m_field->setObjectName(QStringLiteral("paneroPopupField"));
    PaneroPopupParts::styleField(m_field);
    addContent(m_field);
    addContent(m_problem);
    setInitialFocus(m_field);
    connect(m_field, &QLineEdit::textChanged, this, &PaneroFieldPopup::update);
}

QPushButton *PaneroFieldPopup::setVerb(const QString &text, const QIcon &icon)
{
    addButton(i18n("Cancel"), QIcon(), 2, Cancel);
    m_verb = addButton(text, icon, 1, Primary);
    update();
    return m_verb;
}

void PaneroFieldPopup::setCheck(const std::function<QString(const QString &)> &problem)
{
    m_check = problem;
    update();
}

void PaneroFieldPopup::setPassword()
{
    m_field->setEchoMode(QLineEdit::Password);
    m_field->setPlaceholderText(i18n("Password"));
    m_field->setAccessibleName(i18n("Password"));
    QAction *show = m_field->addAction(QIcon::fromTheme(QStringLiteral("view-visible")), QLineEdit::TrailingPosition);
    show->setToolTip(i18n("Show the password"));
    connect(show, &QAction::triggered, m_field, [this, show]() {
        const bool hidden = m_field->echoMode() == QLineEdit::Password;
        m_field->setEchoMode(hidden ? QLineEdit::Normal : QLineEdit::Password);
        show->setIcon(QIcon::fromTheme(hidden ? QStringLiteral("view-hidden") : QStringLiteral("view-visible")));
        show->setToolTip(hidden ? i18n("Hide the password") : i18n("Show the password"));
    });
}

void PaneroFieldPopup::setEmptyAllowed(bool allowed)
{
    m_emptyAllowed = allowed;
    update();
}

void PaneroFieldPopup::selectBaseName()
{
    m_selectBase = true;
}

void PaneroFieldPopup::setHint(const std::function<QString(const QString &)> &hint)
{
    m_hintText = hint;
    if (!m_hint) {
        m_hint = PaneroPopupParts::note(QString(), this);
        addContent(m_hint);
    }
    update();
}

void PaneroFieldPopup::update()
{
    const QString text = m_field->text();
    const QString problem = m_check ? m_check(text) : QString();
    PaneroPopupParts::setProblem(m_problem, problem);
    if (m_hint) {
        const QString hint = m_hintText(text);
        m_hint->setText(hint);
        m_hint->setVisible(!hint.isEmpty() && problem.isEmpty());
        updateSize();
    }
    if (m_verb)
        m_verb->setEnabled(problem.isEmpty() && (m_emptyAllowed || !text.trimmed().isEmpty()));
}

QString PaneroFieldPopup::ask(bool *ok)
{
    if (m_selectBase) {
        const QString name = m_field->text();
        int dot = name.lastIndexOf(QLatin1Char('.'));
        if (dot <= 0)
            dot = int(name.size());
        m_field->setSelection(0, dot);
    } else {
        m_field->selectAll();
    }
    const bool chosen = run() == 1;
    if (ok)
        *ok = chosen;
    return chosen ? m_field->text() : QString();
}
