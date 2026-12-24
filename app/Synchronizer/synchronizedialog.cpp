/*
    SPDX-FileCopyrightText: 2003 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "synchronizedialog.h"
#include "../Dialogs/panerodeletequestion.h"
#include "../Dialogs/paneropopup.h"
#include "../defaults.h"
#include "../icon.h"
#include "../krglobal.h"
#include "../panerowording.h"

// QtWidgets
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIO/Global>

#include <algorithm>

namespace
{
QString withSize(const QString &text, KIO::filesize_t size)
{
    return i18nc("what is copied or deleted (its size)", "%1 (%2)", text, KIO::convertSize(size));
}

QString ready(int total, int done, KIO::filesize_t doneSize, KIO::filesize_t size)
{
    return i18np("\tReady: %2/1 file, %3/%4", "\tReady: %2/%1 files, %3/%4", total, done, KIO::convertSize(doneSize), KIO::convertSize(size));
}
}

SynchronizeDialog::SynchronizeDialog(QWidget *parent, Synchronizer *synchronizer, const Todo &todo, int parallel)
    : QDialog(parent)
    , m_synchronizer(synchronizer)
    , m_todo(todo)
    , m_parallel(parallel)
    , m_trash(synchronizer->deletesToTrash())
{
    setWindowTitle(i18n("Synchronize"));
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(6);

    const int nr = todo.deleteNr;
    m_toLeft = addPart(withSize(i18np("Right to left: Copy 1 file", "Right to left: Copy %1 files", todo.leftNr), todo.leftSize), todo.leftNr, &m_leftReady);
    m_toRight = addPart(withSize(i18np("Left to right: Copy 1 file", "Left to right: Copy %1 files", todo.rightNr), todo.rightSize), todo.rightNr, &m_rightReady);
    m_remove = addPart(withSize(m_trash ? PANERO_TEXT(i18np("Left: Move 1 file to the Trash", "Left: Move %1 files to the Trash", nr),
                                                      i18np("Left: Move 1 file to the Recycle Bin", "Left: Move %1 files to the Recycle Bin", nr))
                                        : i18np("Left: Delete 1 file permanently", "Left: Delete %1 files permanently", nr),
                                todo.deleteSize),
                       nr, &m_removeReady);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    m_progress->setMinimumWidth(400);
    layout->addWidget(m_progress);

    m_ask = new QCheckBox(i18n("Confirm overwrites"), this);
    m_ask->setChecked(KConfigGroup(krConfig, "Synchronize").readEntry("Confirm overwrites", _ConfirmOverWrites));
    m_ask->setToolTip(i18n("Ask before a file replaces another one"));
    layout->addWidget(m_ask);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    buttons->addStretch(1);
    auto add = [this, buttons](const QString &text, const char *icon) {
        auto *button = new QPushButton(Icon(icon), text, this);
        buttons->addWidget(button);
        return button;
    };
    m_start = add(i18n("&Start"), "media-playback-start");
    m_start->setDefault(true);
    m_pause = add(i18n("&Pause"), "media-playback-pause");
    m_pause->setEnabled(false);
    m_close = add(i18n("&Close"), "dialog-close");
    layout->addLayout(buttons);
    showProgress();

    connect(m_start, &QPushButton::clicked, this, &SynchronizeDialog::start);
    connect(m_pause, &QPushButton::clicked, this, &SynchronizeDialog::pauseOrResume);
    connect(m_close, &QPushButton::clicked, this, &SynchronizeDialog::reject);
}

SynchronizeDialog::~SynchronizeDialog()
{
    delete m_run;
    KConfigGroup(static_cast<KConfigBase *>(krConfig), "Synchronize").writeEntry("Confirm overwrites", m_ask->isChecked());
}

QCheckBox *SynchronizeDialog::addPart(const QString &text, int count, QLabel **ready)
{
    auto *box = new QCheckBox(text, this);
    box->setChecked(count != 0);
    box->setEnabled(count != 0);
    layout()->addWidget(box);
    *ready = new QLabel(this);
    (*ready)->setEnabled(count != 0);
    layout()->addWidget(*ready);
    return box;
}

void SynchronizeDialog::start()
{
    if (m_remove->isChecked() && !m_trash) {
        QSet<QString> folders;
        const QStringList names = m_synchronizer->namesToDelete(&folders);
        if (!PaneroDeleteQuestion::ask(this, PaneroDeleteQuestion::Permanent, names, folders))
            return;
    }
    m_start->setEnabled(false);
    m_pause->setEnabled(true);
    m_close->setText(i18n("S&top"));
    m_close->setIcon(Icon("process-stop"));
    for (QCheckBox *box : {m_toLeft, m_toRight, m_remove, m_ask})
        box->setEnabled(false);
    if (!m_toLeft->isChecked())
        m_todo.leftSize = 0;
    if (!m_toRight->isChecked())
        m_todo.rightSize = 0;
    if (!m_remove->isChecked())
        m_todo.deleteSize = 0;

    SynchronizeRun::Options options;
    options.toLeft = m_toLeft->isChecked();
    options.toRight = m_toRight->isChecked();
    options.remove = m_remove->isChecked();
    options.askBeforeReplacing = m_ask->isChecked();
    options.trash = m_trash;
    options.parallel = m_parallel;
    m_run = m_synchronizer->createRun(options, this);
    connect(m_run, &SynchronizeRun::progress, this, &SynchronizeDialog::showProgress);
    connect(m_run, &SynchronizeRun::finished, this, &SynchronizeDialog::finished);
    connect(m_run, &SynchronizeRun::paused, this, [this]() {
        m_isPaused = true;
        m_pause->setText(i18n("&Resume"));
        m_pause->setIcon(Icon("media-playback-start"));
        m_pause->setEnabled(true);
    });
    m_run->start();
}

void SynchronizeDialog::showProgress()
{
    const SynchronizeRun::Count left = m_run ? m_run->copiedToLeft() : SynchronizeRun::Count();
    const SynchronizeRun::Count right = m_run ? m_run->copiedToRight() : SynchronizeRun::Count();
    const SynchronizeRun::Count removed = m_run ? m_run->removed() : SynchronizeRun::Count();
    m_leftReady->setText(ready(m_todo.leftNr, left.items, left.size, m_todo.leftSize));
    m_rightReady->setText(ready(m_todo.rightNr, right.items, right.size, m_todo.rightSize));
    m_removeReady->setText(ready(m_todo.deleteNr, removed.items, removed.size, m_todo.deleteSize));
    const double all = double(m_todo.leftSize + m_todo.rightSize + m_todo.deleteSize);
    m_progress->setValue(int(double(left.size + right.size + removed.size) / std::max(all, 1.0) * 1000));
}

void SynchronizeDialog::pauseOrResume()
{
    if (!m_run)
        return;
    if (m_isPaused) {
        m_isPaused = false;
        m_pause->setText(i18n("&Pause"));
        m_pause->setIcon(Icon("media-playback-pause"));
        m_run->resume();
    } else {
        m_pause->setEnabled(false); // until what runs now has ended
        m_run->pause();
    }
}

void SynchronizeDialog::reject()
{
    if (m_run)
        m_run->stop();
    else
        QDialog::reject();
}

void SynchronizeDialog::finished()
{
    showProgress();
    if (!m_run->wasStopped() && m_run->notDone().isEmpty())
        done(Complete);
    else
        done(tellNotDone() ? CompareAgain : Incomplete);
}

bool SynchronizeDialog::tellNotDone()
{
    const QList<SynchronizeRun::NotDone> &list = m_run->notDone();
    const int changed = int(std::count_if(list.cbegin(), list.cend(), [](const SynchronizeRun::NotDone &item) { return item.changed; }));
    QStringList names, details, text;
    QSet<QString> folders;
    for (const SynchronizeRun::NotDone &item : list) {
        names << item.name;
        details << i18nc("a file: why it was not synchronized", "%1: %2", item.name, item.reason);
        if (item.folder)
            folders << item.name;
    }
    if (m_run->wasStopped()) {
        const int count = m_run->copiedToLeft().items + m_run->copiedToRight().items + m_run->removed().items;
        text << i18np("%2 of 1 item is done.", "%2 of %1 items are done.", m_run->total(), count);
    }
    if (changed)
        text << i18np("1 file changed since the comparison and was left as it is.",
                      "%1 files changed since the comparison and were left as they are.", changed);
    if (list.size() == 1 && !changed)
        text << list.first().reason;
    else if (list.size() > changed)
        text << i18np("1 item could not be done or was skipped; the reason is under Details.",
                      "%1 items could not be done or were skipped; the reasons are under Details.", list.size() - changed);
    PaneroPopup popup(this, PaneroPopup::Warning,
                      m_run->wasStopped() ? i18n("Synchronizing was stopped")
                                          : i18np("1 item was not synchronized", "%1 items were not synchronized", list.size()),
                      text.join(QLatin1Char(' ')));
    popup.setObjectName(QStringLiteral("paneroSynchronizeResult"));
    if (!names.isEmpty()) {
        popup.setItems(names, folders);
        popup.setDetails(details.join(QLatin1Char('\n')));
    }
    popup.addButton(i18n("Close"), QIcon(), 1, PaneroPopup::Cancel);
    popup.addButton(i18n("Compare &Again"), Icon("kr_comparedirs"), 2, PaneroPopup::Primary);
    return popup.run() == 2;
}
