/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Star ratings in Photos (PH-7, TOOLS-SPEC §4.3, D-057 PH2): the header's
// star menu, Ctrl+Alt + the physical keys 0–5, and the writing queue that
// never lets a rating and a rotation of the same file overlap.

#include "paneroimageviewer.h"
#include "paneroimageinfo.h"
#include "paneroimagemetadata.h"
#include "paneroimagerating.h"
#include "paneroclosing.h"
#include "../Dialogs/paneromessage.h"
#include "panerotoolchrome.h"
#include "panerotoolheader.h"
#include "panerotoolicons.h"
#include "panerostrip.h"

#include <KAcceleratorManager>
#include <KLocalizedString>

#include <QActionGroup>
#include <QApplication>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMenu>
#include <QTimer>
#include <QtConcurrentRun>

#include <algorithm>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}
}

void PaneroImageViewer::setupRating()
{
    m_rateAction = new QAction(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("rating"))), i18n("Rating"), this);
    m_ratingMenu = new QMenu(this);
    auto *group = new QActionGroup(this);
    m_ratingActions.resize(6);
    for (int stars = 5; stars >= 0; --stars) {
        if (stars == 0)
            m_ratingMenu->addSeparator();
        const QString keys = QKeySequence(Qt::CTRL | Qt::ALT | (Qt::Key_0 + stars)).toString(QKeySequence::NativeText);
        const QString text = stars ? PaneroImageRating::starText(stars) : i18n("No Rating");
        QAction *action = m_ratingMenu->addAction(text + QLatin1Char('\t') + keys);
        action->setCheckable(true);
        action->setActionGroup(group);
        connect(action, &QAction::triggered, this, [this, stars]() { ratePhoto(stars); });
        m_ratingActions[stars] = action;
    }
    KAcceleratorManager::setNoAccel(m_ratingMenu);
    m_ratingButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, m_toolbar);
    m_ratingButton->setDefaultAction(m_rateAction);
    m_ratingButton->setPopupMode(QToolButton::InstantPopup);
    m_ratingButton->setMenu(m_ratingMenu);
    m_ratingButton->setAccessibleName(i18n("Rating"));
    KAcceleratorManager::setNoAccel(m_ratingButton);
    m_ratingButton->follow(m_toolbar);
    m_toolbar->addWidgetCommand(QStringLiteral("rating"), PaneroToolHeader::Group::Act, m_rateAction->icon(), i18n("Rating"), m_ratingButton);
    connect(&m_ratingWriter, &QFutureWatcher<PaneroImageRating::Result>::finished, this, &PaneroImageViewer::finishRating);
    if (tracing()) {
        connect(m_ratingMenu, &QMenu::aboutToShow, this, []() { qInfo("ui: viewer rating menu"); });
        QTimer::singleShot(1500, m_ratingButton, [this]() {
            const QPoint centre = m_ratingButton->mapToGlobal(m_ratingButton->rect().center());
            qInfo("ui: viewer header rating=%d,%d", centre.x(), centre.y());
        });
    }
}

int PaneroImageViewer::ratingKey(const QKeyEvent *event)
{
    const auto modifiers = event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
    if (modifiers != (Qt::ControlModifier | Qt::AltModifier))
        return -1;
    const quint32 code = event->nativeScanCode();
#ifdef Q_OS_WIN
    // scan codes of the row above the letters: 1 = 2 … 5 = 6, 0 = 11
    if (code >= 2 && code <= 6)
        return int(code) - 1;
    if (code == 11)
        return 0;
#else
    // X11 and Wayland (xkb) key codes: 1 = 10 … 5 = 14, 0 = 19
    if (code >= 10 && code <= 14)
        return int(code) - 9;
    if (code == 19)
        return 0;
#endif
    // no scan code (other systems): the key's own meaning
    if (code == 0 && event->key() >= Qt::Key_0 && event->key() <= Qt::Key_5)
        return event->key() - Qt::Key_0;
    return -1;
}

void PaneroImageViewer::keyPressEvent(QKeyEvent *event)
{
    const int stars = ratingKey(event);
    if (stars < 0) {
        QMainWindow::keyPressEvent(event);
        return;
    }
    event->accept();
    if (m_ratingButton->isEnabled())
        ratePhoto(stars);
    else if (!m_ratingReason.isEmpty())
        m_notice->showMessage(m_ratingReason);
}

void PaneroImageViewer::readRating()
{
    m_rating = 0;
    m_ratingKnown = false;
    updateRatingActions();
    const QString path = m_session->currentPath();
    const int revision = ++m_ratingRevision;
    if (path.isEmpty())
        return;
    auto *watcher = new QFutureWatcher<int>(this);
    connect(watcher, &QFutureWatcher<int>::finished, this, [this, watcher, revision, path]() {
        watcher->deleteLater();
        // the user's choice, still being written, is what shows
        if (revision != m_ratingRevision || m_pendingRatingPath == path || (m_ratingBusy && m_ratingPath == path))
            return;
        m_rating = watcher->result();
        m_ratingKnown = true;
        updateRatingActions();
        updateStatus();
        if (tracing())
            qInfo("ui: viewer rating %s %d", qPrintable(QFileInfo(path).fileName()), m_rating);
    });
    // Metadata is cached: the info pane reads the same.
    watcher->setFuture(QtConcurrent::run([path]() { return PaneroImageMetadata::read(path).rating; }));
}

void PaneroImageViewer::updateRatingActions()
{
    for (int stars = 0; stars < m_ratingActions.size(); ++stars)
        m_ratingActions.at(stars)->setChecked(m_ratingKnown && stars == m_rating);
    const QString state = m_rating > 0 ? i18np("Rated 1 star", "Rated %1 stars", m_rating) : i18n("Not rated");
    m_ratingButton->setToolTip(m_ratingReason.isEmpty()
                                   ? i18nc("@info:tooltip rating state; keys", "%1. Rate with Ctrl+Alt+1 … 5; Ctrl+Alt+0 removes the rating.", state)
                                   : m_ratingReason);
}

void PaneroImageViewer::ratePhoto(int stars)
{
    const QString path = m_session->currentPath();
    if (path.isEmpty() || stars < 0 || stars > 5)
        return;
    // Shown at once; written in order, the last choice wins.
    m_rating = stars;
    m_ratingKnown = true;
    ++m_ratingRevision; // a read still on its way is out of date
    updateRatingActions();
    updateStatus();
    m_pendingRatingPath = path;
    m_pendingRating = stars;
    startNextRating();
}

bool PaneroImageViewer::writingPhoto() const
{
    return m_rotating || !m_rotations.isEmpty() || m_ratingBusy || m_pendingRating >= 0;
}

void PaneroImageViewer::startNextRating()
{
    // A rotation of the photo, or its inspection, goes first.
    if (m_ratingBusy || m_pendingRating < 0 || m_rotating || !m_rotations.isEmpty() || m_inspecting) {
        if (m_closeAfterRotation && !writingPhoto()) {
            PaneroClosing::setLater(this, false);
            close();
        }
        return;
    }
    const QString path = m_pendingRatingPath;
    const int stars = m_pendingRating;
    m_pendingRatingPath.clear();
    m_pendingRating = -1;
    if (!m_session->paths().contains(path)) { // moved to the Trash meanwhile
        startNextRating();
        return;
    }
    m_ratingBusy = true;
    m_ratingPath = path;
    m_ratingStars = stars;
    updateFileActions();
    m_ratingWriter.setFuture(QtConcurrent::run([path, stars]() {
        // The file as it is now: the write checks it again just before it
        // replaces it.
        PaneroImageSave::Source source;
        const QFileInfo file(path);
        source.path = path;
        source.size = file.size();
        source.modified = file.lastModified();
        const int before = PaneroImageMetadata::read(path).rating;
        PaneroImageRating::Result result = PaneroImageRating::write(source, stars);
        result.before = before;
        return result;
    }));
}

void PaneroImageViewer::undoRating(const QString &path, int stars)
{
    auto *watcher = new QFutureWatcher<PaneroImageRating::Result>(qApp);
    connect(watcher, &QFutureWatcher<PaneroImageRating::Result>::finished, qApp, [watcher, path, stars]() {
        const PaneroImageRating::Result result = watcher->result();
        watcher->deleteLater();
        if (!result.error.isEmpty()) {
            PaneroMessage::error(QApplication::activeWindow(), i18n("The rating of “%1” could not be undone", QFileInfo(path).fileName()) + QLatin1Char('\n') + result.error);
            return;
        }
        if (tracing())
            qInfo("ui: photo rating undone %s %d", qPrintable(QFileInfo(path).fileName()), stars);
        for (QWidget *window : QApplication::topLevelWidgets()) {
            auto *viewer = qobject_cast<PaneroImageViewer *>(window);
            if (!viewer)
                continue;
            viewer->m_ratedHere.insert(path);
            if (stars > 0)
                viewer->m_ratings.insert(path, stars);
            else
                viewer->m_ratings.remove(path);
            viewer->m_strip->setRatings(viewer->m_ratings);
        }
        photoChanged(path);
    });
    watcher->setFuture(QtConcurrent::run([path, stars]() {
        PaneroImageSave::Source source;
        const QFileInfo file(path);
        source.path = path;
        source.size = file.size();
        source.modified = file.lastModified();
        return PaneroImageRating::write(source, stars);
    }));
}

void PaneroImageViewer::finishRating()
{
    const PaneroImageRating::Result result = m_ratingWriter.result();
    const QString path = m_ratingPath;
    const int stars = m_ratingStars;
    m_ratingBusy = false;
    const bool current = path == m_session->currentPath();
    if (!result.error.isEmpty()) {
        if (current && m_pendingRating < 0)
            readRating(); // what the file holds
        PaneroMessage::error(this, i18n("“%1” could not be rated", QFileInfo(path).fileName()) + QLatin1Char('\n') + result.error);
    } else {
        // The file's size and date changed; what waits for it follows.
        if (current) {
            m_openedBytes = result.after.size;
            m_openedModified = result.after.modified;
            if (m_haveSource && m_editSource.path == result.after.path) { // (the photo behind a link)
                m_editSource.size = result.after.size;
                m_editSource.modified = result.after.modified;
            }
        }
        for (PendingRotation &later : m_rotations) {
            if (later.path == path && !later.source.path.isEmpty()) {
                later.source.size = result.after.size;
                later.source.modified = result.after.modified;
            }
        }
        if (tracing())
            qInfo("ui: photo rated %s %d (%s)", qPrintable(QFileInfo(path).fileName()), stars,
                  PaneroImageMetadata::ratingInSidecar(path) ? "sidecar" : "in photo");
        m_ratedHere.insert(path);
        if (stars > 0)
            m_ratings.insert(path, stars);
        else
            m_ratings.remove(path);
        m_strip->setRatings(m_ratings);
        if (current && m_showInfo && m_pendingRating < 0) {
            m_infoPane->setPhoto({}, false); // read again: the pane's Rating row
            updateInfo();
        }
        if (stars != result.before)
            Q_EMIT photoRated(path, stars, result.before);
        if (m_pendingRating < 0) {
            const QString text = stars ? i18n("Rated %1", PaneroImageRating::starText(stars)) : i18n("Rating removed");
            if (m_undo && stars != result.before) // (as after a rotation)
                m_notice->showMessage(text, i18n("Undo"), [this]() { m_undo->trigger(); });
            else
                m_notice->showMessage(text);
        }
    }
    updateFileActions();
    startNextRating();
    startNextRotation();
}

void PaneroImageViewer::setupRatingFilter()
{
    // In the status line, left of the strip's toggle: the strip and the
    // arrows show only photos with that many stars or more.
    m_ratingFilterButton = m_statusLine->addToggle(PaneroToolIcons::icon(QStringLiteral("rating")));
    m_ratingFilterButton->setCheckable(false);
    auto *menu = new QMenu(m_ratingFilterButton);
    auto *group = new QActionGroup(menu);
    m_ratingFilterActions.resize(6);
    for (int stars = 0; stars <= 5; ++stars) {
        const QString text = stars == 0 ? i18n("All Photos")
            : stars == 5          ? PaneroImageRating::starText(5)
                                  : i18nc("@item:inmenu stars", "%1 or More", QString(stars, QChar(0x2605)));
        QAction *action = menu->addAction(text);
        action->setCheckable(true);
        action->setActionGroup(group);
        connect(action, &QAction::triggered, this, [this, stars]() { setRatingFilter(stars); });
        m_ratingFilterActions[stars] = action;
        if (stars == 0)
            menu->addSeparator();
    }
    m_ratingFilterActions.first()->setChecked(true);
    KAcceleratorManager::setNoAccel(menu);
    m_ratingFilterButton->setMenu(menu);
    m_ratingFilterButton->setPopupMode(QToolButton::InstantPopup);
    m_ratingFilterButton->setToolTip(i18n("Show only rated photos"));
    m_ratingFilterButton->setAccessibleName(i18n("Rating Filter"));
    if (tracing()) {
        connect(menu, &QMenu::aboutToShow, this, []() { qInfo("ui: viewer rating filter menu"); });
        QTimer::singleShot(1500, m_ratingFilterButton, [this]() {
            const QPoint centre = m_ratingFilterButton->mapToGlobal(m_ratingFilterButton->rect().center());
            qInfo("ui: viewer rating filter=%d,%d", centre.x(), centre.y());
        });
    }
    QTimer::singleShot(0, this, &PaneroImageViewer::loadRatings);
}

bool PaneroImageViewer::passesFilter(const QString &path) const
{
    return m_ratingFilter == 0 || m_ratings.value(path, 0) >= m_ratingFilter;
}

void PaneroImageViewer::setRatingFilter(int stars)
{
    stars = qBound(0, stars, 5);
    const int before = m_ratingFilter;
    m_ratingFilter = stars;
    if (stars > 0 && !passesFilter(m_session->currentPath())) {
        // the first photo after this one that has the stars
        int found = -1;
        for (int i = 1; i < m_session->count() && found < 0; ++i) {
            const int row = (m_session->current() + i) % m_session->count();
            if (passesFilter(m_session->pathAt(row)))
                found = row;
        }
        if (found < 0) {
            m_ratingFilter = before;
            m_ratingFilterActions.at(before)->setChecked(true);
            m_notice->showMessage(i18n("No photo here has %1 or more.", QString(stars, QChar(0x2605))));
            return;
        }
        choosePhoto(found);
    }
    m_ratingFilterActions.at(stars)->setChecked(true);
    applyRatingFilter();
    updateStatus();
    if (tracing())
        qInfo("ui: viewer rating filter %d shows %d", stars, int(std::count_if(m_session->paths().cbegin(), m_session->paths().cend(),
                                                                               [this](const QString &path) { return passesFilter(path); })));
}

void PaneroImageViewer::applyRatingFilter()
{
    QSet<QString> hidden;
    if (m_ratingFilter > 0) {
        const QString current = m_session->currentPath();
        for (const QString &path : m_session->paths())
            if (path != current && !passesFilter(path))
                hidden.insert(path);
    }
    m_strip->setHiddenKeys(hidden);
    // highlighted while it leaves photos out
    m_ratingFilterButton->setDown(false);
    m_ratingFilterButton->setCheckable(m_ratingFilter > 0);
    m_ratingFilterButton->setChecked(m_ratingFilter > 0);
    m_ratingFilterButton->setToolTip(m_ratingFilter > 0
                                         ? i18n("Showing photos with %1 or more", QString(m_ratingFilter, QChar(0x2605)))
                                         : i18n("Show only rated photos"));
}

void PaneroImageViewer::loadRatings()
{
    if (m_cancelRatings)
        m_cancelRatings->store(true);
    m_cancelRatings = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = m_cancelRatings;
    const QStringList paths = m_session->paths();
    using Ratings = QHash<QString, int>;
    auto *watcher = new QFutureWatcher<Ratings>(this);
    connect(watcher, &QFutureWatcher<Ratings>::finished, this, [this, watcher, cancelled]() {
        watcher->deleteLater();
        if (cancelled->load())
            return;
        const Ratings read = watcher->result();
        // what this window wrote meanwhile is newer
        for (auto it = read.cbegin(); it != read.cend(); ++it)
            if (!m_ratedHere.contains(it.key()))
                m_ratings.insert(it.key(), it.value());
        m_strip->setRatings(m_ratings);
        applyRatingFilter();
        if (tracing())
            qInfo("ui: viewer ratings read %d rated %d", int(m_session->count()), int(m_ratings.size()));
    });
    // One worker; cloud and network photos are not read (the metadata
    // cache answers for photos read before).
    watcher->setFuture(QtConcurrent::run([paths, cancelled]() {
        Ratings ratings;
        for (const QString &path : paths) {
            if (cancelled->load())
                break;
            const QFileInfo file(path);
            const int stars = PaneroImageMetadata::factsForListing(path, file.size(), file.lastModified().toSecsSinceEpoch()).rating;
            if (stars > 0)
                ratings.insert(path, stars);
        }
        return ratings;
    }));
}
