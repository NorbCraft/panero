/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintsavedialog.h"

#include "../FileSystem/paneroslowpaths.h"
#include "../Print/paneroprintrender.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace
{
const char *configGroup = "Panero Print";
const int otherRole = Qt::UserRole + 1;

QString folderName(const QString &path)
{
    const QString name = QDir(path).dirName();
    return name.isEmpty() ? path : name;
}
}

PaneroPrintSaveDialog::PaneroPrintSaveDialog(QWidget *parent, const Request &request)
    : QDialog(parent)
    , m_request(request)
{
    setWindowTitle(request.title);
    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(12);
    auto *top = new QHBoxLayout;
    top->setSpacing(14);
    auto *icon = new QLabel(this);
    icon->setPixmap(QIcon::fromTheme(QStringLiteral("document-save")).pixmap(48, 48));
    icon->setAlignment(Qt::AlignTop);
    top->addWidget(icon);
    auto *texts = new QVBoxLayout;
    auto *heading = new QLabel(request.title, this);
    heading->setTextFormat(Qt::PlainText);
    QFont bold = heading->font();
    bold.setBold(true);
    heading->setFont(bold);
    texts->addWidget(heading);

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 6, 0, 0);
    m_name = new QLineEdit(request.name, this);
    m_name->setMinimumWidth(fontMetrics().averageCharWidth() * 42);
    m_name->setAccessibleName(i18n("Name"));
    form->addRow(i18n("Name:"), m_name);
    m_folder = new QComboBox(this);
    m_folder->setAccessibleName(i18n("Save in"));
    form->addRow(i18n("Save in:"), m_folder);
    texts->addLayout(form);
    m_files = new QLabel(this);
    m_files->setWordWrap(true);
    m_files->setTextFormat(Qt::PlainText);
    m_files->setForegroundRole(QPalette::PlaceholderText);
    texts->addWidget(m_files);
    top->addLayout(texts, 1);
    layout->addLayout(top);

    // The folders: the photos' own, the usual ones, the last used, any other.
    if (!request.startFolder.isEmpty() && request.startFolder != request.photoFolder)
        addFolder(request.startFolder, folderName(request.startFolder));
    if (!request.photoFolder.isEmpty())
        addFolder(request.photoFolder, i18nc("@item folder", "%1 (the photos' folder)", folderName(request.photoFolder)));
    addFolder(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), i18nc("@item folder", "Pictures"));
    addFolder(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), i18nc("@item folder", "Desktop"));
    const QString last = lastFolder();
    if (!last.isEmpty())
        addFolder(last, i18nc("@item folder, %1 its name", "%1 (used last)", folderName(last)));
    m_folder->insertSeparator(m_folder->count());
    m_folder->addItem(QIcon::fromTheme(QStringLiteral("folder-open")), i18nc("@item folder", "Other folder…"));
    m_folder->setItemData(m_folder->count() - 1, true, otherRole);
    const int start = m_folder->findData(QDir::cleanPath(request.startFolder));
    m_folder->setCurrentIndex(start >= 0 ? start : 0);
    m_lastIndex = m_folder->currentIndex();
    connect(m_folder, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        if (m_folder->itemData(index, otherRole).toBool())
            chooseOther();
        else
            m_lastIndex = index;
        refresh();
    });
    connect(m_name, &QLineEdit::textChanged, this, &PaneroPrintSaveDialog::refresh);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(QIcon::fromTheme(QStringLiteral("dialog-cancel")), i18n("Cancel"), this);
    auto *save = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save")), i18n("&Save"), this);
    cancel->setAutoDefault(false);
    save->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &PaneroPrintSaveDialog::accept);
    connect(m_name, &QLineEdit::textChanged, save, [this, save]() { save->setEnabled(!cleanName().isEmpty()); });

    m_name->selectAll();
    m_name->setFocus();
    refresh();
}

void PaneroPrintSaveDialog::addFolder(const QString &path, const QString &label)
{
    const QString clean = QDir::cleanPath(path);
    if (path.isEmpty() || m_folder->findData(clean) >= 0)
        return;
    m_folder->addItem(QIcon::fromTheme(QStringLiteral("folder")), label, clean);
    m_folder->setItemData(m_folder->count() - 1, clean, Qt::ToolTipRole);
}

void PaneroPrintSaveDialog::chooseOther()
{
    const QString chosen = QFileDialog::getExistingDirectory(this, i18n("Save In"), folder());
    if (chosen.isEmpty()) {
        m_folder->setCurrentIndex(m_lastIndex);
        return;
    }
    const QString clean = QDir::cleanPath(chosen);
    int index = m_folder->findData(clean);
    if (index < 0) {
        // Before the separator.
        index = m_folder->count() - 2;
        m_folder->insertItem(index, QIcon::fromTheme(QStringLiteral("folder")), folderName(clean), clean);
        m_folder->setItemData(index, clean, Qt::ToolTipRole);
    }
    m_folder->setCurrentIndex(index);
    m_lastIndex = index;
}

QString PaneroPrintSaveDialog::folder() const
{
    return m_folder->itemData(m_lastIndex).toString();
}

QString PaneroPrintSaveDialog::cleanName() const
{
    QString name = m_name->text().trimmed();
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    // A typed extension is not doubled.
    const QString suffix = QLatin1Char('.') + m_request.suffix;
    if (name.endsWith(suffix, Qt::CaseInsensitive))
        name.chop(suffix.size());
    if (m_request.suffix == QLatin1String("jpg") && name.endsWith(QLatin1String(".jpeg"), Qt::CaseInsensitive))
        name.chop(5);
    return name.trimmed();
}

QStringList PaneroPrintSaveDialog::files() const
{
    return PaneroPrintRender::plannedNames(folder(), cleanName(), m_request.suffix, m_request.count);
}

void PaneroPrintSaveDialog::refresh()
{
    const QStringList planned = files();
    QStringList names;
    for (const QString &file : planned)
        names << QFileInfo(file).fileName();
    QString list = names.join(QStringLiteral(", "));
    if (names.size() > 3)
        list = i18nc("@info first … last file name", "%1 … %2", names.first(), names.last());
    m_files->setText(cleanName().isEmpty() ? i18n("Enter a name.") : i18nc("@info what is saved → file names", "%1 → %2", m_request.what, list));
}

QString PaneroPrintSaveDialog::lastFolder()
{
    return KConfigGroup(KSharedConfig::openConfig(), configGroup).readEntry("Save Folder", QString());
}

void PaneroPrintSaveDialog::accept()
{
    if (cleanName().isEmpty())
        return;
    const QString chosen = folder();
    m_keepExisting = PaneroSlowPaths::isSlowPath(chosen);
    if (!m_keepExisting) {
        if (!QFileInfo(chosen).isDir() || !QFileInfo(chosen).isWritable()) {
            QMessageBox::warning(this, windowTitle(), i18n("Panero cannot save in %1. Choose another folder.", chosen));
            return;
        }
        QStringList existing;
        for (const QString &file : files())
            if (QFileInfo::exists(file))
                existing << QFileInfo(file).fileName();
        if (!existing.isEmpty()) {
            const QString text = existing.size() == 1
                ? i18n("%1 already exists in %2. Replace it?", existing.first(), folderName(chosen))
                : i18np("One file of these names already exists in %2. Replace it?", "%1 files of these names already exist in %2. Replace them?",
                        existing.size(), folderName(chosen));
            QMessageBox box(QMessageBox::Question, windowTitle(), text, QMessageBox::Cancel, this);
            QPushButton *replace = box.addButton(i18n("&Replace"), QMessageBox::AcceptRole);
            box.setDefaultButton(qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)));
            box.exec();
            if (box.clickedButton() != replace)
                return;
        }
    }
    KConfigGroup group(KSharedConfig::openConfig(), configGroup);
    group.writeEntry("Save Folder", chosen);
    group.sync();
    QDialog::accept();
}
