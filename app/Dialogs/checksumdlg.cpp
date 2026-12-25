/*
    SPDX-FileCopyrightText: 2005 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2007-2008 Csaba Karai <cskarai@freemail.hu>
    SPDX-FileCopyrightText: 2008 Jonas Bähr <jonas.baehr@web.de>
    SPDX-FileCopyrightText: 2005-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "checksumdlg.h"

#include "paneromessage.h"
#include "paneropopup.h"
#include "paneropopupparts.h"

#include "../krglobal.h"
#include "../krservices.h"
#include "../paneroenglish.h"

#include <QApplication>
#include <QAtomicInt>
#include <QCheckBox>
#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QSharedPointer>
#include <QTextDocument>
#include <QTextStream>
#include <QtConcurrent/QtConcurrentRun> // krazy:exclude=includes

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KCoreAddons/KFileUtils>
#include <KI18n/KLocalizedString>

#include <cstdio>

namespace
{
struct Method {
    QString key;   ///< the file extension: md5, sha256
    QString tool;  ///< md5sum, sha256sum
    QString label; ///< MD5, SHA-256
};

QList<Method> methods()
{
    return {{QStringLiteral("md5"), QStringLiteral("md5sum"), QStringLiteral("MD5")},
            {QStringLiteral("sha1"), QStringLiteral("sha1sum"), QStringLiteral("SHA-1")},
            {QStringLiteral("sha256"), QStringLiteral("sha256sum"), QStringLiteral("SHA-256")},
            {QStringLiteral("sha512"), QStringLiteral("sha512sum"), QStringLiteral("SHA-512")},
            {QStringLiteral("sha224"), QStringLiteral("sha224sum"), QStringLiteral("SHA-224")},
            {QStringLiteral("sha384"), QStringLiteral("sha384sum"), QStringLiteral("SHA-384")}};
}

bool hasTool(const QString &tool)
{
#ifdef Q_OS_WIN
    Q_UNUSED(tool) // (one from Git or Cygwin writes its lines in its own way)
    return false;
#else
    return KrServices::cmdExist(tool);
#endif
}

QString toolFor(const QString &key)
{
    for (const Method &m : methods()) {
        if (m.key == key)
            return m.tool;
    }
    return QString();
}

bool trace()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// the files to check, folders gone through (in a worker thread; @p stop ends it early)
QStringList listFiles(const QString &path, const QStringList &fileNames, QSharedPointer<QAtomicInt> stop)
{
    const QDir baseDir(path);
    QStringList allFiles;
    for (const QString &fileName : fileNames) {
        if (stop->loadAcquire())
            return QStringList();
        QDir subDir(baseDir.filePath(fileName));
        if (subDir.exists()) {
            subDir.setFilter(QDir::Files);
            QDirIterator it(subDir, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
            while (it.hasNext()) {
                if (stop->loadAcquire())
                    return QStringList();
                allFiles << baseDir.relativeFilePath(it.next());
            }
        } else {
            allFiles << fileName;
        }
    }
    return allFiles;
}

QPlainTextEdit *resultView(QWidget *parent)
{
    auto *view = new QPlainTextEdit(parent);
    view->setObjectName(QStringLiteral("paneroChecksumResult"));
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    view->hide();
    return view;
}

/// shows @p lines, as tall as they need (up to seven, then it scrolls)
void showLines(QPlainTextEdit *view, const QStringList &lines)
{
    view->setPlainText(lines.join(QLatin1Char('\n')));
    view->setVisible(!lines.isEmpty());
    if (lines.isEmpty())
        return;
    // the box takes its width in the pop-up first (the pop-up's width does not change),
    // then scrolls sideways only when a line is wider; up to 7 lines show without a scroll bar
    view->setVerticalScrollBarPolicy(lines.size() > 7 ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    if (QLayout *layout = view->window()->layout())
        layout->activate();
    int widest = 0;
    for (const QString &line : lines)
        widest = qMax(widest, view->fontMetrics().horizontalAdvance(line));
    const int margin = 2 * int(view->document()->documentMargin()) + 2;
    const bool sideways = widest + margin > view->viewport()->width();
    view->setHorizontalScrollBarPolicy(sideways ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
    const int shown = qBound(1, int(lines.size()), 7);
    view->setFixedHeight(view->fontMetrics().lineSpacing() * shown + 2 * view->frameWidth() + margin
                         + (sideways ? view->horizontalScrollBar()->sizeHint().height() : 0));
}

/// a name in @p dir that is not taken ("a.sha256", else "a (1).sha256")
QString freeName(const QString &dir, const QString &name)
{
    if (!QFileInfo::exists(QDir(dir).filePath(name)))
        return name;
    return KFileUtils::suggestName(QUrl::fromLocalFile(dir + QLatin1Char('/')), name);
}

bool writeLines(QWidget *parent, const QString &filePath, const QStringList &lines)
{
    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly)) {
        QTextStream stream(&file);
        stream.setCodec("UTF-8"); // names, on both systems
        for (const QString &line : lines)
            stream << line << "\n";
        file.close();
    }
    if (file.error() != QFile::NoError) {
        PaneroMessage::detailedError(parent, i18n("Panero cannot save “%1”.", filePath), file.errorString());
        return false;
    }
    return true;
}
} // namespace

void Checksum::countCheck(const QStringList &output, int *checked, int *differ)
{
    int all = 0;
    int bad = 0;
    for (const QString &line : output) {
        const int colon = line.lastIndexOf(QLatin1String(": "));
        if (colon < 0)
            continue;
        const QString verdict = line.mid(colon + 2).trimmed();
        if (verdict == QLatin1String("OK")) {
            ++all;
        } else if (verdict.startsWith(QLatin1String("FAILED"))) {
            ++all;
            ++bad;
        }
    }
    if (checked)
        *checked = all;
    if (differ)
        *differ = bad;
}

void Checksum::create(const QString &path, const QStringList &fileNames)
{
    if (fileNames.isEmpty())
        return;
    const QList<Method> offered = methods().mid(0, 4);
    QStringList labels;
    for (const Method &m : offered)
        labels << m.label;
    KConfigGroup config(krConfig, "Checksums");
    const QString lastKey = config.readEntry("Method", QStringLiteral("sha256"));
    int current = 0;
    for (int i = 0; i < offered.size(); ++i) {
        if (offered[i].key == lastKey)
            current = i;
    }

    enum { Save = 1, Close };
    const QString heading = fileNames.size() == 1 ? i18n("Checksums of “%1”", fileNames.first())
                                                  : i18np("Checksums of %1 item", "Checksums of %1 items", fileNames.size());
    PaneroPopup popup(krMainWindow, PaneroPopup::Information, heading);
    popup.setObjectName(QStringLiteral("paneroChecksums"));
    popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("document-edit-sign")));
    popup.setMinimumWidth(760); // one width for every method: a SHA-256 line fits
    popup.setMaximumWidth(760);
    auto *method = new PaneroSegments(labels, current, &popup);
    popup.addContent(PaneroPopupParts::form(&popup, {{i18n("Method"), method}}));
    QPlainTextEdit *view = resultView(&popup);
    popup.addContent(view);
    auto *statusRow = new QWidget(&popup);
    auto *statusBox = new QHBoxLayout(statusRow);
    statusBox->setContentsMargins(0, 0, 0, 0);
    QLabel *status = PaneroPopupParts::note(i18n("Calculating…"), statusRow);
    auto *copy = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy"), statusRow);
    copy->setObjectName(QStringLiteral("paneroChecksumCopy"));
    copy->setAutoDefault(false);
    copy->setFlat(true);
    copy->hide();
    statusBox->addWidget(status, 1);
    statusBox->addWidget(copy);
    popup.addContent(statusRow);
    QLabel *problem = PaneroPopupParts::problemLine(&popup);
    popup.addContent(problem);
    QCheckBox *perFile = popup.addCheckBox(i18n("A checksum file for each file"));
    perFile->hide();
    popup.addButton(i18n("Close"), QIcon(), Close, PaneroPopup::Cancel);
    QPushButton *save = popup.addButton(i18n("Save"), QIcon::fromTheme(QStringLiteral("document-save")), Save, PaneroPopup::Primary);
    save->setEnabled(false);
    popup.setInitialFocus(method->button(current));

    // the work: list the files (worker thread), then run the tool (process)
    auto stop = QSharedPointer<QAtomicInt>::create(0);
    QPointer<ChecksumRun> run;
    QFutureWatcher<QStringList> lister;
    QStringList lines;
    QString key = offered[current].key;
    auto saveName = [&]() {
        return freeName(path, (fileNames.size() > 1 ? QStringLiteral("checksum") : fileNames.first()) + QLatin1Char('.') + key);
    };
    auto showSaveNote = [&]() {
        if (perFile->isVisible() && perFile->isChecked())
            status->setText(i18np("One checksum: Save writes it next to its file.",
                                  "%1 checksums: Save writes each next to its file.", lines.size()));
        else
            status->setText(i18np("One checksum: Save writes “%2” here.", "%1 checksums: Save writes “%2” here.", lines.size(), saveName()));
        popup.updateSize();
    };
    auto start = [&]() {
        stop->storeRelease(1); // an earlier listing ends
        delete run;
        stop = QSharedPointer<QAtomicInt>::create(0);
        key = offered[method->current()].key;
        lines.clear();
        view->clear();
        view->hide();
        copy->hide();
        perFile->hide();
        save->setEnabled(false);
        PaneroPopupParts::setProblem(problem, QString());
        status->setText(i18n("Calculating…"));
        popup.updateSize();
        lister.setFuture(QtConcurrent::run(listFiles, path, fileNames, stop));
    };
    QObject::connect(&lister, &QFutureWatcher<QStringList>::finished, &popup, [&]() {
        const QStringList files = lister.result();
        if (files.isEmpty()) {
            status->setText(QString());
            PaneroPopupParts::setProblem(problem, i18n("There are no files to calculate."));
            return;
        }
        run = new ChecksumRun(&popup, path);
        QObject::connect(run.data(), &ChecksumRun::resultReady, &popup, [&]() {
            lines = run->result().lines;
            const QStringList errors = run->result().errors;
            showLines(view, lines);
            copy->setVisible(!lines.isEmpty());
            perFile->setVisible(lines.size() > 1);
            save->setEnabled(!lines.isEmpty());
            PaneroPopupParts::setProblem(problem, errors.isEmpty() ? QString() : errors.join(QLatin1Char('\n')));
            if (lines.isEmpty())
                status->setText(QString());
            else
                showSaveNote();
            if (trace())
                fprintf(stderr, "ui: checksums method=%s lines=%d errors=%d\n", qPrintable(key), int(lines.size()), int(errors.size()));
        });
        run->calculate(key, files);
    });
    QObject::connect(method, &PaneroSegments::currentChanged, &popup, start);
    QObject::connect(perFile, &QCheckBox::toggled, &popup, showSaveNote);
    QObject::connect(copy, &QPushButton::clicked, &popup, [&]() {
        QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        status->setText(i18n("Copied."));
    });
    start();

    const int answer = popup.run();
    stop->storeRelease(1);
    lister.waitForFinished(); // the worker only lists names; it ends at once
    if (trace())
        fprintf(stderr, "ui: checksums answer=%d\n", answer);
    if (answer != Save || lines.isEmpty())
        return;
    config.writeEntry("Method", key);
    if (perFile->isVisible() && perFile->isChecked()) {
        for (const QString &line : qAsConst(lines)) {
            const QString file = line.mid(line.indexOf(QLatin1Char(' ')) + 2);
            const QFileInfo info(QDir(path).filePath(file));
            if (!writeLines(krMainWindow, QDir(info.path()).filePath(freeName(info.path(), info.fileName() + QLatin1Char('.') + key)), {line}))
                return;
        }
    } else {
        const QString name = saveName();
        if (writeLines(krMainWindow, QDir(path).filePath(name), lines) && trace())
            fprintf(stderr, "ui: checksums saved %s\n", qPrintable(name));
    }
}

void Checksum::verify(const QString &path, const QString &checksumFile)
{
    const QFileInfo info(checksumFile);
    const QString key = info.suffix().toLower();
    if (!info.isFile() || toolFor(key).isEmpty()) {
        PaneroMessage::information(krMainWindow, i18n("Put the cursor on a checksum file (.md5, .sha1, .sha256, .sha512 …) to check the "
                                                      "files it lists."));
        return;
    }
    Q_UNUSED(path)

    PaneroPopup popup(krMainWindow, PaneroPopup::Information, i18n("Check “%1”", info.fileName()));
    popup.setObjectName(QStringLiteral("paneroChecksumCheck"));
    popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("document-edit-verify")));
    popup.setMinimumWidth(540);
    popup.setMaximumWidth(760);
    QLabel *summary = new QLabel(i18n("Checking…"), &popup);
    summary->setWordWrap(true);
    popup.addContent(summary);
    QPlainTextEdit *view = resultView(&popup);
    popup.addContent(view);
    popup.addButton(i18n("Close"), QIcon(), 1, PaneroPopup::Cancel);

    // the files are listed relative to the checksum file
    auto *run = new ChecksumRun(&popup, info.absolutePath());
    QObject::connect(run, &ChecksumRun::resultReady, &popup, [&]() {
        const QStringList output = run->result().lines;
        const QStringList errors = run->result().errors;
        int checked = 0;
        int differ = 0;
        Checksum::countCheck(output, &checked, &differ);
        const bool fine = run->result().good && errors.isEmpty() && differ == 0 && checked > 0;
        if (fine)
            summary->setText(i18np("The file is as recorded.", "All %1 files are as recorded.", checked));
        else if (differ > 0)
            summary->setText(i18np("One of %2 files is different or missing.", "%1 of %2 files are different or missing.", differ, checked));
        else
            summary->setText(i18n("The files could not be checked."));
        popup.setBadgeIcon(QIcon::fromTheme(fine ? QStringLiteral("dialog-ok") : QStringLiteral("dialog-error")));
        // what is wrong first
        QStringList shown;
        for (const QString &line : output) {
            if (!line.endsWith(QLatin1String(": OK")))
                shown << line;
        }
        shown << errors;
        for (const QString &line : output) {
            if (line.endsWith(QLatin1String(": OK")))
                shown << line;
        }
        showLines(view, shown);
        popup.updateSize();
        if (trace())
            fprintf(stderr, "ui: checksum check checked=%d differ=%d fine=%d\n", checked, differ, int(fine));
    });
    run->check(key, info.fileName());
    popup.run();
}

// ------------- One calculation or check

ChecksumRun::ChecksumRun(QObject *parent, const QString &folder)
    : QObject(parent)
    , m_folder(folder)
    , m_stop(QSharedPointer<QAtomicInt>::create(0))
{
}

ChecksumRun::~ChecksumRun()
{
    m_stop->storeRelease(1); // the worker ends by itself; a tool goes with its ChecksumProcess
}

void ChecksumRun::calculate(const QString &method, const QStringList &files)
{
    const QString tool = toolFor(method);
    if (hasTool(tool)) {
        startTool(tool, QStringList{QStringLiteral("--")} + files); // (a file can be named "-c")
        return;
    }
    const QString folder = m_folder;
    startOwn([folder, method, files](const QAtomicInt &stop) { return PaneroHash::calculate(folder, method, files, stop); });
}

void ChecksumRun::check(const QString &method, const QString &checksumFile)
{
    const QString tool = toolFor(method);
    if (hasTool(tool)) {
        startTool(tool, {QStringLiteral("--strict"), QStringLiteral("-c"), QStringLiteral("--"), checksumFile});
        return;
    }
    const QString folder = m_folder;
    startOwn([folder, method, checksumFile](const QAtomicInt &stop) { return PaneroHash::check(folder, method, checksumFile, stop); });
}

void ChecksumRun::startTool(const QString &tool, const QStringList &arguments)
{
    auto *process = new ChecksumProcess(this, m_folder);
    process->setProgram(KrServices::fullPathName(tool), arguments);
    connect(process, &ChecksumProcess::resultReady, this, [this, process]() {
        m_result.lines = process->stdOutput();
        m_result.errors = process->errOutput();
        m_result.good = process->exitCode() == 0;
        emit resultReady();
    });
    process->start();
}

void ChecksumRun::startOwn(const std::function<PaneroHash::Result(const QAtomicInt &)> &work)
{
    auto *watcher = new QFutureWatcher<PaneroHash::Result>(this);
    connect(watcher, &QFutureWatcher<PaneroHash::Result>::finished, this, [this, watcher]() {
        m_result = watcher->result();
        emit resultReady();
    });
    const auto stop = m_stop;
    watcher->setFuture(QtConcurrent::run([work, stop]() { return work(*stop); }));
}

// ------------- Checksum Process

ChecksumProcess::ChecksumProcess(QObject *parent, const QString &path)
    : KProcess(parent)
    , m_tmpOutFile(QDir::tempPath() + QLatin1String("/panero_XXXXXX.stdout"))
    , m_tmpErrFile(QDir::tempPath() + QLatin1String("/panero_XXXXXX.stderr"))
{
    m_tmpOutFile.open(); // necessary to create the filename
    m_tmpErrFile.open(); // necessary to create the filename

    setOutputChannelMode(KProcess::SeparateChannels); // without this the next 2 lines have no effect!
    setStandardOutputFile(m_tmpOutFile.fileName());
    setStandardErrorFile(m_tmpErrFile.fileName());
    setWorkingDirectory(path);
    setProcessEnvironment(paneroEnglishEnvironment()); // countCheck() reads "OK" and "FAILED"
    connect(this, &ChecksumProcess::errorOccurred, this, &ChecksumProcess::slotError);
    connect(this, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), this, &ChecksumProcess::slotFinished);
}

ChecksumProcess::~ChecksumProcess()
{
    disconnect(this, nullptr, this, nullptr); // QProcess emits finished() on destruction
    close();
}

void ChecksumProcess::slotError(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart) {
        m_failure = i18n("%1 could not start.", program().value(0));
        m_errorLines = QStringList(m_failure);
        emit resultReady();
    }
}

void ChecksumProcess::slotFinished(int, QProcess::ExitStatus exitStatus)
{
    if (exitStatus != QProcess::NormalExit) {
        m_failure = i18n("%1 stopped with an error.", program().value(0));
        m_errorLines = QStringList(m_failure);
        emit resultReady();
        return;
    }
    // parse result files
    if (!KrServices::fileToStringList(&m_tmpOutFile, m_outputLines) || !KrServices::fileToStringList(&m_tmpErrFile, m_errorLines)) {
        m_failure = i18n("The checksum tool's output could not be read.");
        m_errorLines = QStringList(m_failure);
    }
    emit resultReady();
}
