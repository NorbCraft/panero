/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerostartpage.h"

#include "panerorecentfiles.h"
#include "panerotoolchrome.h"

#include <QAction>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <KI18n/KLocalizedString>

namespace
{
constexpr int Shown = 12;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}
}

PaneroStartPage::PaneroStartPage(const Setup &setup, QWidget *parent)
    : QWidget(parent)
    , m_setup(setup)
{
    setObjectName(setup.id + QStringLiteral("StartPage"));
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(40, 40, 40, 40);
    outer->setSpacing(10);
    outer->addStretch(1);
    auto *title = new QLabel(setup.title, this);
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.6);
    big.setBold(true);
    title->setFont(big);
    title->setAlignment(Qt::AlignCenter);
    outer->addWidget(title);
    m_open = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, this);
    m_open->setObjectName(setup.id + QStringLiteral("OpenButton"));
    m_open->setToolButtonStyle(Qt::ToolButtonTextOnly);
    outer->addSpacing(6);
    outer->addWidget(m_open, 0, Qt::AlignHCenter);
    outer->addSpacing(10);
    m_hint = new QLabel(this);
    m_hint->setAlignment(Qt::AlignCenter);
    m_hint->setWordWrap(true);
    m_hint->setForegroundRole(QPalette::PlaceholderText);
    outer->addWidget(m_hint);
    m_recent = new QListWidget(this);
    m_recent->setObjectName(setup.id + QStringLiteral("RecentFiles"));
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setMaximumWidth(560);
    m_recent->setIconSize(QSize(22, 22));
    outer->addWidget(m_recent, 0, Qt::AlignHCenter);
    // the tool's own history, which the user can clear
    m_clear = new QPushButton(i18n("Clear the List"), this);
    m_clear->setObjectName(setup.id + QStringLiteral("ClearRecent"));
    m_clear->setFlat(true);
    m_clear->setCursor(Qt::PointingHandCursor);
    m_clear->setToolTip(setup.clearTip);
    outer->addWidget(m_clear, 0, Qt::AlignHCenter);
    outer->addStretch(2);

    connect(m_clear, &QPushButton::clicked, this, [this]() {
        Q_EMIT clearRequested();
        if (tracing())
            qInfo("ui: %s recent cleared", qPrintable(m_setup.id));
        refill();
    });
    const auto choose = [this](const QListWidgetItem *item) {
        Q_EMIT fileChosen(item->data(Qt::UserRole).toString());
    };
    connect(m_recent, &QListWidget::itemActivated, this, choose);
    connect(m_recent, &QListWidget::itemClicked, this, choose);
    PaneroRecentFiles::fillWhenShown(this, [this]() { refill(); });
    if (tracing()) {
        QTimer::singleShot(1500, this, [this]() {
            if (!m_open->isVisible())
                return;
            const QPoint open = m_open->mapToGlobal(m_open->rect().center());
            const QPoint forget = m_clear->mapToGlobal(m_clear->rect().center());
            qInfo("ui: %s start open=%d,%d clear=%d,%d", qPrintable(m_setup.id), open.x(), open.y(), forget.x(), forget.y());
        });
    }
}

void PaneroStartPage::setOpenAction(QAction *action)
{
    m_open->setDefaultAction(action);
    m_open->setText(i18n("Open…"));
}

void PaneroStartPage::refill()
{
    m_recent->clear();
    const QStringList files = m_setup.files().mid(0, Shown);
    for (const QString &file : files) {
        const QString name = file.contains(QLatin1String("://")) ? QUrl(file).fileName() : QFileInfo(file).fileName();
        auto *item = new QListWidgetItem(m_setup.icon(file), name, m_recent);
        item->setToolTip(file);
        item->setData(Qt::UserRole, file);
    }
    showRecent();
    PaneroRecentFiles::dropGone(m_recent, [this]() { showRecent(); });
}

void PaneroStartPage::showRecent()
{
    const int shown = m_recent->count();
    m_recent->setVisible(shown > 0);
    m_clear->setVisible(shown > 0);
    m_recent->setFixedHeight(shown * (m_recent->sizeHintForRow(0) + 2) + 8);
    m_hint->setText(shown > 0 ? i18n("Recent files:") : m_setup.hint);
    if (tracing())
        qInfo("ui: %s recent %d", qPrintable(m_setup.id), shown);
}
