/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#ifndef PANEROACTIVITYROW_H
#define PANEROACTIVITYROW_H

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QWidget>

/// The same compact progress row is used for file jobs and cloud transfers.
class PaneroActivityRow : public QWidget
{
public:
    explicit PaneroActivityRow(QWidget *parent = nullptr) : QWidget(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 7, 12, 7);
        layout->setSpacing(4);
        auto *heading = new QHBoxLayout();
        name = new QLabel(this);
        name->setWordWrap(true);
        name->setTextFormat(Qt::PlainText);
        QFont emphasized = name->font();
        emphasized.setBold(true);
        name->setFont(emphasized);
        heading->addWidget(name, 1);
        rate = new QLabel(this);
        rate->setFont(emphasized);
        heading->addWidget(rate);
        layout->addLayout(heading);

        detail = new QLabel(this);
        detail->setTextFormat(Qt::PlainText);
        detail->setWordWrap(true);
        detail->setForegroundRole(QPalette::Mid);
        layout->addWidget(detail);

        controls = new QHBoxLayout();
        progress = new QProgressBar(this);
        progress->setTextVisible(false);
        progress->setFixedHeight(6);
        progress->setObjectName(QStringLiteral("panero_activity_progress"));
        controls->addWidget(progress, 1);
        percent = new QLabel(this);
        controls->addWidget(percent);
        layout->addLayout(controls);
    }

    void setProgress(int value)
    {
        progress->setVisible(value >= 0);
        percent->setVisible(value >= 0);
        if (value >= 0) {
            progress->setValue(value);
            percent->setText(QString::number(value) + QLatin1Char('%'));
        }
    }

    QLabel *name;
    QLabel *detail;
    QLabel *rate;
    QProgressBar *progress;
    QHBoxLayout *controls;

private:
    QLabel *percent;
};

#endif
