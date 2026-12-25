/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroundo.h"
#include "../Dialogs/paneromessage.h"
#include "../panerowording.h"

#include <QApplication>
#include <QDebug>
#include <QTimer>
#include <QWidget>

#include <KI18n/KLocalizedString>
#include <KIO/SimpleJob>
#include <KIOWidgets/KIO/FileUndoManager>
#include <KWidgetsAddons/KMessageBox>

namespace
{
constexpr int MaxEntries = 100;

/// KDE's own, and it tells Panero that an undo did not do its work.
class UndoErrors : public KIO::FileUndoManager::UiInterface
{
public:
    explicit UndoErrors(bool *failed)
        : m_failed(failed)
    {
    }
    void jobError(KIO::Job *job) override
    {
        *m_failed = true;
        KIO::FileUndoManager::UiInterface::jobError(job);
    }

private:
    bool *m_failed;
};

/// "Und&o: Rename" -> "Rename"; empty for "Und&o"
QString stepName(const QString &menuText)
{
    const QString text = KLocalizedString::removeAcceleratorMarker(menuText);
    const int colon = text.indexOf(QLatin1Char(':'));
    return colon < 0 ? QString() : text.mid(colon + 1).trimmed();
}
}

PaneroUndo *PaneroUndo::self()
{
    static PaneroUndo *instance = new PaneroUndo(qApp);
    return instance;
}

PaneroUndo::PaneroUndo(QObject *parent)
    : QObject(parent)
{
    KIO::FileUndoManager *manager = KIO::FileUndoManager::self();
    auto *errors = new UndoErrors(&m_failed);
    errors->setParentWidget(manager->uiInterface()->parentWidget());
    manager->setUiInterface(errors);
    connect(manager, &KIO::FileUndoManager::jobRecordingFinished, this, [this](KIO::FileUndoManager::CommandType type) {
        kioRecorded(type == KIO::FileUndoManager::Mkdir || type == KIO::FileUndoManager::Mkpath);
    });
    connect(manager, QOverload<bool>::of(&KIO::FileUndoManager::undoAvailable), this, &PaneroUndo::update);
    connect(manager, &KIO::FileUndoManager::undoTextChanged, this, &PaneroUndo::update);
    connect(manager, &KIO::FileUndoManager::undoJobFinished, this, [this]() {
        // only now the step is gone: FileUndoManager asks before it deletes the copies, and
        // keeps the step when the answer is no
        QList<QUrl> restored;
        for (int i = m_stack.size() - 1; i >= 0; --i) {
            if (m_stack.at(i).id == m_undoing) {
                const Entry entry = m_stack.takeAt(i);
                removeIfEmpty(entry.madeFolders);
                restored = entry.trashed;
                break;
            }
        }
        m_undoing = 0;
        const bool done = !m_failed;
        const QString step = stepName(m_undoingText);
        // (its lock opens right after this signal)
        QTimer::singleShot(0, this, [this, done, step, restored]() {
            update();
            if (done && (!step.isEmpty() || !restored.isEmpty()))
                emit stepUndone(step, restored);
        });
        emit undone();
    });
    update();
}

int PaneroUndo::push(Entry entry)
{
    entry.id = ++m_lastId;
    m_stack.append(entry);
    if (m_stack.size() > MaxEntries)
        m_stack.removeFirst();
    update();
    return entry.id;
}

void PaneroUndo::kioRecorded(bool newFolder)
{
    Entry entry;
    entry.newFolder = newFolder;
    entry.madeFolders = m_madeFolders;
    m_madeFolders.clear();
    push(entry);
}

void PaneroUndo::recordRecycled(const QList<PaneroRecycleBin::Item> &items)
{
    Entry entry;
    entry.kio = false;
    entry.items = items;
    push(entry);
}

int PaneroUndo::recordCommand(const QString &text, const std::function<void()> &undo)
{
    Entry entry;
    entry.kio = false;
    entry.text = text;
    entry.command = undo;
    return push(entry);
}

void PaneroUndo::forget(int id)
{
    for (int i = 0; i < m_stack.size(); ++i) {
        if (m_stack.at(i).id == id && !m_stack.at(i).kio) {
            m_stack.removeAt(i);
            update();
            return;
        }
    }
}

bool PaneroUndo::isUndoing() const
{
    return m_undoing && !KIO::FileUndoManager::self()->isUndoAvailable();
}

int PaneroUndo::nextStep() const
{
    if (isUndoing())
        return 0;
    if (const Entry *own = ownTop())
        return own->id;
    return KIO::FileUndoManager::self()->isUndoAvailable() && !m_stack.isEmpty() ? m_stack.last().id : 0;
}

void PaneroUndo::noteMadeFolders(KJob *job, const QList<QUrl> &folders)
{
    if (folders.isEmpty())
        return;
    // finished() comes before result(), and also when the job was cancelled
    connect(job, &KJob::finished, this, [this, folders]() {
        m_madeFolders = folders;
        QTimer::singleShot(0, this, [this, folders]() {
            if (m_madeFolders != folders)
                return;
            m_madeFolders.clear(); // nothing was recorded: nothing was copied
            removeIfEmpty(folders);
        });
    });
}

void PaneroUndo::removeIfEmpty(QList<QUrl> folders)
{
    if (folders.isEmpty())
        return;
    // the innermost first; one that is not empty ends it
    KIO::SimpleJob *job = KIO::rmdir(folders.takeLast());
    connect(job, &KJob::result, PaneroUndo::self(), [folders](KJob *done) {
        if (!done->error())
            removeIfEmpty(folders);
    });
}

void PaneroUndo::noteTrashed(const QList<QUrl> &urls)
{
    const int step = nextStep();
    if (!step)
        return;
    for (Entry &entry : m_stack) {
        if (entry.id == step)
            entry.trashed = urls;
    }
    emit trashed(urls);
}

void PaneroUndo::noteUndone(const QString &text)
{
    emit stepUndone(stepName(text), {});
}

void PaneroUndo::dropStaleMarkers()
{
    // FileUndoManager drops commands itself (a failed undo)
    if (isUndoing())
        return;
    while (!m_stack.isEmpty() && m_stack.last().kio && !KIO::FileUndoManager::self()->isUndoAvailable())
        m_stack.removeLast();
}

const PaneroUndo::Entry *PaneroUndo::ownTop() const
{
    if (isUndoing())
        return nullptr;
    // stale markers (FileUndoManager has nothing left) are skipped
    for (int i = m_stack.size() - 1; i >= 0; --i) {
        if (!m_stack.at(i).kio)
            return &m_stack.at(i);
        if (KIO::FileUndoManager::self()->isUndoAvailable())
            return nullptr;
    }
    return nullptr;
}

bool PaneroUndo::ownOnTop() const
{
    return ownTop() != nullptr;
}

bool PaneroUndo::isUndoAvailable() const
{
    return ownOnTop() || KIO::FileUndoManager::self()->isUndoAvailable();
}

QString PaneroUndo::undoText() const
{
    if (const Entry *own = ownTop()) {
        if (own->command)
            return own->text;
        return PANERO_TEXT(i18nc("@action undo", "Und&o: Move to Trash"), i18nc("@action undo", "Und&o: Move to Recycle Bin"));
    }
    KIO::FileUndoManager *manager = KIO::FileUndoManager::self();
    return manager->isUndoAvailable() ? manager->undoText() : i18nc("@action", "&Undo");
}

void PaneroUndo::update()
{
    emit nextStepChanged();
    const bool available = isUndoAvailable();
    const QString text = undoText();
    if (available != m_lastAvailable) {
        m_lastAvailable = available;
        emit undoAvailable(available);
    }
    if (text != m_lastText) {
        m_lastText = text;
        emit undoTextChanged(text);
    }
}

void PaneroUndo::undo()
{
    if (isUndoing())
        return; // one at a time: the step before this one would be taken
    dropStaleMarkers();
    if (!m_stack.isEmpty() && !m_stack.last().kio && m_stack.last().command) {
        const auto command = m_stack.takeLast().command;
        update();
        command();
        emit undone();
        return;
    }
    if (!m_stack.isEmpty() && !m_stack.last().kio) {
        const Entry entry = m_stack.takeLast();
        const QList<PaneroRecycleBin::Item> &items = entry.items;
        QStringList errors;
        // newest first, the reverse order of the move
        for (int i = items.size() - 1; i >= 0; --i) {
            const QString error = PaneroRecycleBin::restore(items.at(i));
            if (!error.isEmpty())
                errors << error;
        }
        update();
        emit undone();
        if (errors.isEmpty()) {
            QList<QUrl> restored = entry.trashed;
            if (restored.isEmpty()) {
                for (const PaneroRecycleBin::Item &item : items)
                    restored << QUrl::fromLocalFile(item.originalPath);
            }
            emit stepUndone(QString(), restored);
        } else {
            qWarning() << "Panero: undo of a move to the Recycle Bin:" << errors;
            PaneroMessage::errorList(QApplication::activeWindow(),
                                   PANERO_TEXT(i18n("These items could not be restored from the Trash:"),
                                               i18n("These items could not be restored from the Recycle Bin:")),
                                   errors);
        }
        return;
    }
    KIO::FileUndoManager *manager = KIO::FileUndoManager::self();
    if (!manager->isUndoAvailable())
        return;
    m_undoing = m_stack.isEmpty() ? 0 : m_stack.last().id;
    m_undoingText = manager->undoText();
    m_failed = false;
    m_asking = true;
    manager->undo();
    m_asking = false;
    update();
}
