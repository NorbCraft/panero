/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSTRIP_H
#define PANEROSTRIP_H

#include <QHash>
#include <QIcon>
#include <QImage>
#include <QListView>
#include <QSet>

#include <functional>
#include <memory>

/**
 * What a strip shows (tool kit, TOOLS-SPEC §1.2): the photos of a folder,
 * the pages of a PDF, videos. Items are named by keys (a path, a page
 * number); the provider reads their thumbnails in its own way (a thread
 * pool, a PDF rendering worker).
 */
class PaneroStripProvider
{
public:
    virtual ~PaneroStripProvider() = default;
    /// Starts reading the thumbnail of @p key. @p done is called on the GUI
    /// thread with the image (a null image when there is none), unless
    /// @p context is deleted first. The strip asks for one at a time.
    virtual void requestThumbnail(const QString &key, QObject *context, const std::function<void(const QImage &)> &done) = 0;
    /// Shown until the thumbnail is there, or when there is none.
    virtual QIcon placeholder(const QString &key) const = 0;
    virtual QString toolTip(const QString &key) const = 0;
    /// Photos fill the square cell (their centre); pages are shown whole.
    virtual bool fillCell() const
    {
        return true;
    }
};

/**
 * A row of thumbnails under a tool's content (tool kit, TOOLS-SPEC §1.1):
 * the current item, the marks, and a choosing mode (Print's photos, PDF's
 * pages) with + and ✓ badges and a number of copies. Only thumbnails on
 * screen or close to it are read.
 */
class PaneroStrip : public QListView
{
    Q_OBJECT

public:
    /// The strip owns @p provider.
    PaneroStrip(PaneroStripProvider *provider, const QStringList &keys, QWidget *parent = nullptr);
    ~PaneroStrip() override;
    /// The side of a thumbnail cell in logical pixels (a provider can make its images that size).
    static int cellSide();
    /// Thumbnails already read are kept (for example after a delete).
    void setKeys(const QStringList &keys);
    /// The item changed: its thumbnail is read again.
    void refreshKey(const QString &key);
    void setCurrentRow(int row);
    void setMarks(const QSet<QString> &marks);
    /// Whether items can be marked (the round badge on hover); on by default.
    /// The Player's strip has nothing to mark (owner, 0.8.0~dev.2).
    void setMarkable(bool markable);
    /// Choosing mode (D-052, D-053 S4): the badges show which items are
    /// chosen (+ to add, ✓ chosen, a green ✓ adjusted by the user;
    /// markRequested toggles) and their copies; the marks come back with
    /// setMarks when it ends.
    void setChooseMode(bool on, const QSet<QString> &chosen = {}, const QHash<QString, int> &copies = {}, const QSet<QString> &adjusted = {});
    /// An image the tool read anyway becomes the thumbnail when there is
    /// none yet (D-046, cloud photos).
    void offerThumbnail(const QString &key, const QImage &image);
    /// Stars shown on the items (PH-7); items not in @p ratings have none.
    void setRatings(const QHash<QString, int> &ratings);
    /// Items left out of the row, for example by a rating filter (PH-7).
    void setHiddenKeys(const QSet<QString> &hidden);

Q_SIGNALS:
    void itemChosen(int row);
    void markRequested(int row);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    int badgeAt(const QPoint &point) const;
    void centreRow();
    std::unique_ptr<PaneroStripProvider> m_provider;
    int m_markPressed = -1;
    QSet<QString> m_marks;
    bool m_choosing = false;
};

#endif // PANEROSTRIP_H
