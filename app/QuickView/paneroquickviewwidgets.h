/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROQUICKVIEWWIDGETS_H
#define PANEROQUICKVIEWWIDGETS_H

#include <QPlainTextEdit>

/// Quick View text page: read-only, line numbers, optional theme colours.
class QuickTextView : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit QuickTextView(QWidget *parent = nullptr);
    int lineNumberWidth() const;
    void paintLineNumbers(QPaintEvent *event);
    /// colours of the syntax theme; invalid colours = the normal palette
    void setThemeColors(const QColor &background, const QColor &text);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateMargins();
    QWidget *m_numbers = nullptr;
};

#endif // PANEROQUICKVIEWWIDGETS_H
