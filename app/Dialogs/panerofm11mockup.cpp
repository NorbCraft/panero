/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// MOCKUP ONLY (branch mockup/fm11, never merged): FM-11 design build. PANERO_FM11_MOCKUP=<name>
// opens one proposed pop-up over the main window, built from the real PaneroPopup, so the
// owner sees what can be built (dev/LOG.md 2026-12-07, FM-11 design build).

#include "panerofm11mockup.h"

#include <cstdio>

#include "paneropopup.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
QString field()
{
    return QStringLiteral("QLineEdit, QComboBox, QSpinBox { border: 1px solid palette(mid); border-radius: 7px; padding: 5px 8px;"
                          " background: palette(base); }"
                          "QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 2px solid palette(highlight); padding: 4px 7px; }");
}

QLabel *small(const QString &text, QWidget *parent, bool dim = true)
{
    auto *l = new QLabel(text, parent);
    if (dim) {
        QPalette p = l->palette();
        QColor c = p.color(QPalette::WindowText);
        c.setAlphaF(0.65);
        p.setColor(QPalette::WindowText, c);
        l->setPalette(p);
    }
    return l;
}

QLabel *warningLine(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    QPalette p = l->palette();
    const bool dark = p.color(QPalette::Window).lightness() < 128;
    p.setColor(QPalette::WindowText, dark ? QColor(0xff, 0x8a, 0x7a) : PaneroPopup::toneColor(PaneroPopup::Danger));
    l->setPalette(p);
    l->setWordWrap(true);
    return l;
}

// a row of rounded choice buttons, one checked (the segmented control of the viewer)
QWidget *segments(const QStringList &labels, int checked, QWidget *parent)
{
    auto *w = new QWidget(parent);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    auto *group = new QButtonGroup(w);
    for (int i = 0; i < labels.size(); ++i) {
        auto *b = new QPushButton(labels.at(i), w);
        b->setCheckable(true);
        b->setChecked(i == checked);
        const QString radius = i == 0 ? QStringLiteral("border-top-left-radius: 7px; border-bottom-left-radius: 7px;")
            : i == labels.size() - 1  ? QStringLiteral("border-top-right-radius: 7px; border-bottom-right-radius: 7px;")
                                      : QString();
        b->setStyleSheet(QStringLiteral("QPushButton { border: 1px solid palette(mid); padding: 5px 12px; background: palette(base); %1 }"
                                        "QPushButton:checked { background: palette(highlight); color: palette(highlighted-text);"
                                        " border-color: palette(highlight); }")
                             .arg(radius));
        group->addButton(b);
        row->addWidget(b);
    }
    row->addStretch(1);
    return w;
}

QWidget *pathField(const QString &path, QWidget *parent)
{
    auto *w = new QWidget(parent);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    auto *edit = new QLineEdit(path, w);
    edit->setStyleSheet(field());
    row->addWidget(edit, 1);
    auto *browse = new QToolButton(w);
    browse->setIcon(QIcon::fromTheme(QStringLiteral("folder-open")));
    browse->setToolTip(QStringLiteral("Choose a folder in Panero"));
    browse->setAutoRaise(true);
    row->addWidget(browse);
    return w;
}

QWidget *chips(const QStringList &labels, QWidget *parent)
{
    auto *w = new QWidget(parent);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    for (const QString &label : labels) {
        auto *b = new QPushButton(QIcon::fromTheme(QStringLiteral("folder")), label, w);
        b->setStyleSheet(QStringLiteral("QPushButton { border: 1px solid palette(midlight); border-radius: 13px; padding: 3px 10px;"
                                        " background: palette(base); }"));
        row->addWidget(b);
    }
    row->addStretch(1);
    return w;
}

QWidget *fileCard(const QString &title, const QString &icon, const QString &facts, const QString &mark, QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    card->setStyleSheet(QStringLiteral("QFrame#card { border: 1px solid palette(midlight); border-radius: 8px; background: palette(base); }"));
    auto *row = new QHBoxLayout(card);
    row->setContentsMargins(10, 8, 10, 8);
    row->setSpacing(10);
    auto *pic = new QLabel(card);
    pic->setPixmap(QIcon::fromTheme(icon).pixmap(32, 32));
    row->addWidget(pic, 0, Qt::AlignTop);
    auto *col = new QVBoxLayout;
    col->setSpacing(1);
    auto *t = new QLabel(title, card);
    QFont f = t->font();
    f.setBold(true);
    t->setFont(f);
    col->addWidget(t);
    col->addWidget(small(facts, card));
    if (!mark.isEmpty()) {
        auto *m = new QLabel(mark, card);
        m->setStyleSheet(QStringLiteral("QLabel { color: palette(highlight); font-weight: 600; }"));
        col->addWidget(m);
    }
    row->addLayout(col, 1);
    return card;
}

QWidget *form(QWidget *parent, const QList<QPair<QString, QWidget *>> &rows)
{
    auto *w = new QWidget(parent);
    auto *grid = new QGridLayout(w);
    grid->setContentsMargins(0, 6, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    int r = 0;
    for (const auto &row : rows) {
        if (!row.first.isEmpty())
            grid->addWidget(small(row.first, w), r, 0, Qt::AlignRight | Qt::AlignVCenter);
        grid->addWidget(row.second, r, 1);
        ++r;
    }
    grid->setColumnStretch(1, 1);
    return w;
}

QWidget *expander(const QString &text, bool open, QWidget *parent)
{
    auto *b = new QPushButton(QIcon::fromTheme(open ? QStringLiteral("arrow-down") : QStringLiteral("arrow-right")), text, parent);
    b->setFlat(true);
    b->setStyleSheet(QStringLiteral("QPushButton { text-align: left; padding: 2px 0; }"));
    return b;
}

QWidget *nameRow(const QString &name, const QString &format, QWidget *parent)
{
    auto *w = new QWidget(parent);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    auto *edit = new QLineEdit(name, w);
    edit->setStyleSheet(field());
    row->addWidget(edit, 1);
    auto *combo = new QComboBox(w);
    combo->addItems({format, QStringLiteral(".7z"), QStringLiteral(".tar.gz"), QStringLiteral(".tar.xz")});
    row->addWidget(combo);
    return w;
}

PaneroPopup *build(const QString &name, QWidget *main)
{
    PaneroPopup *p = nullptr;
    if (name == QLatin1String("new-folder") || name == QLatin1String("new-folder-exists")) {
        const bool exists = name.endsWith(QLatin1String("exists"));
        p = new PaneroPopup(main, PaneroPopup::Question, QStringLiteral("New folder"), QStringLiteral("In “Sample”"));
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("folder-new")));
        auto *edit = new QLineEdit(exists ? QStringLiteral("Holiday") : QString(), p);
        edit->setPlaceholderText(QStringLiteral("Folder name"));
        edit->setStyleSheet(field());
        p->addContent(edit);
        if (exists)
            p->addContent(warningLine(QStringLiteral("A folder named “Holiday” is already here."), p));
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        QPushButton *create = p->addButton(QStringLiteral("Create"), QIcon::fromTheme(QStringLiteral("folder-new")), 1, PaneroPopup::Primary);
        create->setEnabled(false);
        QTimer::singleShot(0, edit, [edit]() { edit->setFocus(); });
    } else if (name == QLatin1String("new-file")) {
        p = new PaneroPopup(main, PaneroPopup::Question, QStringLiteral("New text file"), QStringLiteral("In “Sample”. It opens in the editor."));
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("document-new")));
        auto *edit = new QLineEdit(QStringLiteral("New text file.txt"), p);
        edit->setStyleSheet(field());
        edit->setSelection(0, 13);
        p->addContent(edit);
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Create"), QIcon::fromTheme(QStringLiteral("document-new")), 1, PaneroPopup::Primary);
        QTimer::singleShot(0, edit, [edit]() { edit->setFocus(); });
    } else if (name == QLatin1String("password")) {
        p = new PaneroPopup(main, PaneroPopup::Question, QStringLiteral("“secret.zip” is protected"),
                            QStringLiteral("Enter its password to extract it."));
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("object-locked")));
        auto *edit = new QLineEdit(QStringLiteral("panero"), p);
        edit->setEchoMode(QLineEdit::Password);
        edit->setPlaceholderText(QStringLiteral("Password"));
        edit->setStyleSheet(field());
        edit->addAction(QIcon::fromTheme(QStringLiteral("view-visible")), QLineEdit::TrailingPosition);
        p->addContent(edit);
        p->addCheckBox(QStringLiteral("Remember until Panero closes"));
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Extract"), QIcon::fromTheme(QStringLiteral("archive-extract")), 1, PaneroPopup::Primary);
    } else if (name == QLatin1String("copy")) {
        p = new PaneroPopup(main, PaneroPopup::Question, QStringLiteral("Copy “notes.txt”"), QStringLiteral("To the folder:"));
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
        p->addContent(pathField(QStringLiteral("~/Sample/Target"), p));
        p->addContent(small(QStringLiteral("Recent"), p));
        p->addContent(chips({QStringLiteral("Target"), QStringLiteral("Holiday"), QStringLiteral("Documents"), QStringLiteral("Pictures")}, p));
        p->addButton(QStringLiteral("Later"), QIcon::fromTheme(QStringLiteral("view-list-details")), 3, PaneroPopup::Secondary)
            ->setToolTip(QStringLiteral("Add to the queue (F2)"));
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Copy"), QIcon::fromTheme(QStringLiteral("edit-copy")), 1, PaneroPopup::Primary);
    } else if (name == QLatin1String("file-exists")) {
        p = new PaneroPopup(main, PaneroPopup::Warning, QStringLiteral("Replace “notes.txt”?"),
                            QStringLiteral("“Target” already has a file with this name."));
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("document-replace")));
        auto *cards = new QWidget(p);
        auto *row = new QHBoxLayout(cards);
        row->setContentsMargins(0, 6, 0, 0);
        row->setSpacing(8);
        row->addWidget(fileCard(QStringLiteral("The one you copy"), QStringLiteral("text-plain"),
                                QStringLiteral("29 bytes · today 14:37"), QStringLiteral("Larger"), cards), 1);
        auto *arrow = new QLabel(cards);
        arrow->setPixmap(QIcon::fromTheme(QStringLiteral("go-next")).pixmap(20, 20));
        row->addWidget(arrow);
        row->addWidget(fileCard(QStringLiteral("Already in Target"), QStringLiteral("text-plain"),
                                QStringLiteral("6 bytes · today 14:37"), QString(), cards), 1);
        p->addContent(cards);
        p->addContent(small(QStringLiteral("Keep Both saves the copy as “notes (2).txt”."), p));
        p->setMinimumWidth(560);
        p->setMaximumWidth(640);
        p->addCheckBox(QStringLiteral("Same for the other 3"));
        p->addButton(QStringLiteral("Skip"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Keep Both"), QIcon(), 3, PaneroPopup::Secondary);
        p->addButton(QStringLiteral("Replace"), QIcon::fromTheme(QStringLiteral("document-replace")), 1, PaneroPopup::Primary);
    } else if (name == QLatin1String("pack") || name == QLatin1String("pack-more")) {
        const bool more = name.endsWith(QLatin1String("more"));
        p = new PaneroPopup(main, PaneroPopup::Question, QStringLiteral("Compress “notes.txt”"), QString());
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("archive-insert")));
        QList<QPair<QString, QWidget *>> rows{{QStringLiteral("Name"), nameRow(QStringLiteral("notes"), QStringLiteral(".zip"), p)},
                                              {QStringLiteral("Save in"), pathField(QStringLiteral("~/Sample/Target"), p)}};
        p->addContent(form(p, rows));
        p->addContent(expander(QStringLiteral("More options"), more, p));
        if (more) {
            auto *password = new QLineEdit(p);
            password->setEchoMode(QLineEdit::Password);
            password->setPlaceholderText(QStringLiteral("No password"));
            password->setStyleSheet(field());
            auto *parts = new QWidget(p);
            auto *pr = new QHBoxLayout(parts);
            pr->setContentsMargins(0, 0, 0, 0);
            pr->addWidget(new QCheckBox(QStringLiteral("Split into parts of"), parts));
            auto *size = new QSpinBox(parts);
            size->setRange(1, 100000);
            size->setValue(700);
            size->setSuffix(QStringLiteral(" MB"));
            pr->addWidget(size);
            pr->addStretch(1);
            QList<QPair<QString, QWidget *>> extra{{QStringLiteral("Password"), password},
                                                   {QStringLiteral("Compression"),
                                                    segments({QStringLiteral("Fast"), QStringLiteral("Normal"), QStringLiteral("Smallest")}, 1, p)},
                                                   {QString(), parts}};
            p->addContent(form(p, extra));
        }
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Compress"), QIcon::fromTheme(QStringLiteral("archive-insert")), 1, PaneroPopup::Primary);
    } else if (name == QLatin1String("split")) {
        p = new PaneroPopup(main, PaneroPopup::Question, QStringLiteral("Split “big.bin”"), QStringLiteral("2.4 MB, into parts that can be combined again."));
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("split")));
        QList<QPair<QString, QWidget *>> rows{
            {QStringLiteral("Part size"),
             segments({QStringLiteral("1 MB"), QStringLiteral("100 MB"), QStringLiteral("700 MB"), QStringLiteral("4 GB"), QStringLiteral("Other…")}, 0, p)},
            {QStringLiteral("Save in"), pathField(QStringLiteral("~/Sample/Target"), p)},
            {QString(), small(QStringLiteral("3 parts: big.bin.000 to big.bin.002, and big.bin.crc to check them."), p)}};
        static_cast<QLabel *>(rows.last().second)->setWordWrap(true);
        p->setMinimumWidth(560);
        p->addContent(form(p, rows));
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Split"), QIcon::fromTheme(QStringLiteral("split")), 1, PaneroPopup::Primary);
    } else if (name == QLatin1String("properties")) {
        p = new PaneroPopup(main, PaneroPopup::Information, QString(), QString());
        p->setBadgeIcon(QIcon::fromTheme(QStringLiteral("text-plain")));
        auto *edit = new QLineEdit(QStringLiteral("notes.txt"), p);
        edit->setStyleSheet(field());
        p->addContent(edit);
        p->addContent(small(QStringLiteral("Text document · 29 bytes"), p));
        auto *opens = new QWidget(p);
        auto *or_ = new QHBoxLayout(opens);
        or_->setContentsMargins(0, 0, 0, 0);
        auto *app = new QLabel(opens);
        app->setPixmap(QIcon::fromTheme(QStringLiteral("accessories-text-editor")).pixmap(16, 16));
        or_->addWidget(app);
        or_->addWidget(new QLabel(QStringLiteral("Text Editor"), opens));
        or_->addStretch(1);
        or_->addWidget(new QPushButton(QStringLiteral("Change…"), opens));
        auto *exec = new QCheckBox(QStringLiteral("Run as a program"), p);
        QList<QPair<QString, QWidget *>> rows{
            {QStringLiteral("Where"), new QLabel(QStringLiteral("~/Sample"), p)},
            {QStringLiteral("Changed"), new QLabel(QStringLiteral("today 14:37"), p)},
            {QStringLiteral("Created"), new QLabel(QStringLiteral("today 14:31"), p)},
            {QStringLiteral("Opens with"), opens},
            {QStringLiteral("Others can"), segments({QStringLiteral("Not open it"), QStringLiteral("View it"), QStringLiteral("Change it")}, 1, p)},
            {QString(), exec}};
        p->addContent(form(p, rows));
        p->setMinimumWidth(480);
        p->addButton(QStringLiteral("All Properties…"), QIcon::fromTheme(QStringLiteral("document-properties")), 3, PaneroPopup::Secondary)
            ->setToolTip(QStringLiteral("Owner, group, special permissions and checksums"));
        p->addButton(QStringLiteral("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        p->addButton(QStringLiteral("Save"), QIcon(), 1, PaneroPopup::Primary);
    }
    return p;
}
} // namespace

void paneroFm11Mockup(QWidget *main)
{
    const QString name = qEnvironmentVariable("PANERO_FM11_MOCKUP");
    if (name.isEmpty())
        return;
    QTimer::singleShot(1500, main, [main, name]() {
        if (PaneroPopup *p = build(name, main)) {
            p->setWindowTitle(QStringLiteral("FM11 %1").arg(name));
            p->run();
            p->deleteLater();
        } else {
            fprintf(stderr, "PANERO_FM11_MOCKUP: unknown name %s\n", qPrintable(name));
        }
    });
}
