/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMARKDOWNVIEW_H
#define PANEROMARKDOWNVIEW_H

#include <QSet>
#include <QTextBrowser>

/// Formatted Markdown (TOOLS-SPEC §8), in Quick View and in Panero Text's preview: Qt's own Markdown support. Links
/// open only when clicked (web and mail links in their programs, #anchors in place,
/// local files with their default program); images load only from local files that
/// are not on a slow (cloud or network) path.
class PaneroMarkdownView : public QTextBrowser
{
    Q_OBJECT
public:
    explicit PaneroMarkdownView(QWidget *parent = nullptr);
    /// Shows @p markdown; relative links and images are resolved against @p baseDir. A
    /// longer text is formatted on a worker: shown() says when it is there.
    void showMarkdown(const QString &markdown, const QString &baseDir);

Q_SIGNALS:
    void shown();

protected:
    QVariant loadResource(int type, const QUrl &name) override;

private:
    static constexpr int Margin = 14;
    static QTextDocument *format(const QString &markdown, const QFont &font, const QColor &line);
    void showDocument(QTextDocument *made, const QString &baseDir);
    void openLink(const QUrl &url);
    /// a link that leads nowhere says so where it was clicked
    void sayAtPointer(const QString &text);
    /// a small labelled box in place of a picture that is not shown
    QImage placeholder(const QString &text) const;
    QString m_baseDir;
    quint64 m_generation = 0;
    QSet<QString> m_decoding;
};

#endif // PANEROMARKDOWNVIEW_H
