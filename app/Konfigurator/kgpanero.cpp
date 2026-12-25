/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kgpanero.h"
#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"
#include <KWidgetsAddons/KMessageBox>
#ifndef Q_OS_WIN
#include "../panerodefaultfilemanager.h"
#include "../panerodefaultprograms.h"
#include "../Portal/paneroportalconfig.h"
#endif

#include "../Dialogs/panerosettings.h"
#include "../Panel/paneroappearance.h"
#include "../Panel/panerodrivebar.h"
#include "../Panel/panerotheme.h"
#include "../defaults.h"
#include "../krglobal.h"
#include "../krusader.h"
#include "../panerorecent.h"
#include "../panerowording.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#ifdef Q_OS_WIN
#include <QDesktopServices>
#include <QSettings>
#endif
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <KConfigCore/KConfigGroup>
#include <KConfigWidgets/KStandardAction>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KColorButton>
#include <KXmlGui/KActionCollection>

namespace
{
QString colorLabel(const QString &key)
{
    if (key == QLatin1String("Background"))
        return i18n("Row background");
    if (key == QLatin1String("Alternate Background"))
        return i18n("Alternate row background");
    if (key == QLatin1String("Text"))
        return i18n("Text");
    if (key == QLatin1String("Mark Foreground"))
        return i18n("Marked text");
    if (key == QLatin1String("Mark Background"))
        return i18n("Marked background");
    if (key == QLatin1String("Current Background"))
        return i18n("Cursor row fill");
    if (key == QLatin1String("Current Frame"))
        return i18n("Cursor frame (active panel)");
    if (key == QLatin1String("Inactive Current Frame"))
        return i18n("Cursor frame (inactive panel)");
    if (key == QLatin1String("Accent"))
        return i18n("Active panel and selection");
    return key;
}

QAction *menubarAction()
{
    return krApp ? krApp->actionCollection()->action(KStandardAction::name(KStandardAction::ShowMenubar)) : nullptr;
}
} // namespace

// ============================================================================ base

KgPaneroPage::KgPaneroPage(bool first, QWidget *parent)
    : KonfiguratorPage(first, parent)
{
    auto *inner = new QWidget(this);
    setWidget(inner);
    setWidgetResizable(true);
    m_layout = new QVBoxLayout(inner);
}

QGroupBox *KgPaneroPage::addGroup(const QString &title, QFormLayout **form)
{
    auto *box = new QGroupBox(title, widget());
    *form = new QFormLayout(box);
    (*form)->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    m_layout->addWidget(box);
    return box;
}

QLabel *KgPaneroPage::addNote(const QString &html, QWidget *parent)
{
    QLabel *label = createSettingsLink(html, parent ? parent : widget());
    if (!parent)
        m_layout->addWidget(label);
    return label;
}

void KgPaneroPage::finishSetup()
{
    m_layout->addStretch(1);
    loadInitialValues();
    // every own input marks the page as changed (Konfigurator items do this themselves)
    for (QComboBox *combo : widget()->findChildren<QComboBox *>())
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KgPaneroPage::markChanged);
    for (QSpinBox *spin : widget()->findChildren<QSpinBox *>())
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, &KgPaneroPage::markChanged);
    for (QAbstractButton *button : widget()->findChildren<QAbstractButton *>()) {
        if (button->isCheckable())
            connect(button, &QAbstractButton::toggled, this, &KgPaneroPage::markChanged);
    }
    for (KColorButton *button : widget()->findChildren<KColorButton *>())
        connect(button, &KColorButton::changed, this, &KgPaneroPage::markChanged);
}

void KgPaneroPage::markChanged()
{
    if (m_loading)
        return;
    m_changed = true;
    emit sigChanged();
}

bool KgPaneroPage::isChanged()
{
    return m_changed || KonfiguratorPage::isChanged();
}

bool KgPaneroPage::apply()
{
    if (!isChanged())
        return false;
    const QString restartBefore = PaneroSettings::restartSignature();
    bool recreate = KonfiguratorPage::apply(); // Konfigurator items (restart = recreate the panels)
    if (m_changed)
        recreate = save() || recreate;
    m_changed = false;
    krConfig->sync();
    PaneroSettings::applyLive(changesLook());
    emit sigChanged();
    if (PaneroSettings::restartSignature() != restartBefore && PaneroSettings::askRestart(this))
        return false;
    return recreate;
}

void KgPaneroPage::setDefaults()
{
    KonfiguratorPage::setDefaults();
    defaults();
}

void KgPaneroPage::loadInitialValues()
{
    KonfiguratorPage::loadInitialValues();
    m_loading = true;
    load();
    m_loading = false;
    m_changed = false;
    emit sigChanged();
}

// ====================================================================== Appearance

KgPaneroAppearance::KgPaneroAppearance(bool first, QWidget *parent)
    : KgPaneroPage(first, parent)
{
    QFormLayout *form;
    QGroupBox *lookBox = addGroup(i18n("Look"), &form);
    m_theme = new QComboBox(lookBox);
    PaneroSettings::fillThemeCombo(m_theme);
    form->addRow(i18n("Appearance:"), m_theme);
    m_paneroStyle = new QCheckBox(i18n("Use Panero's look (Fusion style with Panero colors)"), lookBox);
    m_paneroStyle->setToolTip(i18n("If unchecked, Panero uses the system Qt style and palette."));
    form->addRow(QString(), m_paneroStyle);
    m_font = new QComboBox(lookBox);
    if (PaneroSettings::fillFontCombo(m_font)) {
        form->addRow(i18n("Font:"), m_font);
        // Panero's font belongs to Panero's look
        connect(m_paneroStyle, &QCheckBox::toggled, m_font, &QWidget::setEnabled);
    } else {
        m_font->hide();
    }
    m_iconSet = new QComboBox(lookBox);
    m_iconSet->addItem(i18n("Panero Line"), QStringLiteral("line"));
    m_iconSet->addItem(i18n("From the icon theme"), QStringLiteral("system"));
    m_iconSet->setToolTip(PANERO_TEXT(i18n("Panero Line: thin line icons for the toolbar, sidebar and menus. File and folder icons "
                                           "come from the icon theme below."),
                                      i18n("Panero Line: thin line icons for the toolbar, sidebar and menus. File and folder icons "
                                           "are Windows' own.")));
    form->addRow(i18n("Toolbar and menu icons:"), m_iconSet);
    m_iconTheme = new QComboBox(lookBox);
    if (PaneroSettings::fillIconThemeCombo(m_iconTheme))
        form->addRow(i18n("Icon theme:"), m_iconTheme);
    else
        m_iconTheme->hide();
    m_folderColor = new QComboBox(lookBox);
    PaneroSettings::fillFolderColorCombo(m_folderColor, this);
    form->addRow(i18n("Folder color:"), m_folderColor);
    // a new icon theme shows its own folder colour (D-022); a colour can be chosen again
    connect(m_iconTheme, QOverload<int>::of(&QComboBox::activated), this, [this]() {
        m_folderColor->setCurrentIndex(0);
    });
    m_menuMode = new QComboBox(lookBox);
    m_menuMode->addItem(i18n("Menu button (at the end of the toolbar)"), false);
    m_menuMode->addItem(i18n("Menu bar (Alt+letter works)"), true);
    form->addRow(i18n("Menus:"), m_menuMode);
    // the owner's choice on 0.6.0~dev.4: B, C and D, C by default (paneroactivitylooks.h)
    m_activityButton = new QComboBox(lookBox);
    m_activityButton->addItem(i18nc("Activity button look", "Ring with the percentage"), QStringLiteral("ring"));
    m_activityButton->addItem(i18nc("Activity button look", "Percentage and time left"), QStringLiteral("progress"));
    m_activityButton->addItem(i18nc("Activity button look", "Small card: what runs, a bar, percentage and time"), QStringLiteral("card"));
    m_activityButton->setToolTip(i18n("How the Activity button at the end of the toolbar shows a copy, move, pack or delete "
                                      "while it runs. When nothing runs it is the round button."));
    form->addRow(i18n("Activity button:"), m_activityButton);
    // Panero (D-045 B06): English unless the user wants the incomplete translations
    form->addRow(i18n("Language:"),
                 createCheckBox(QStringLiteral("Panero Appearance"), QStringLiteral("Use System Language"), false,
                                i18n("Use the system language (translations are incomplete)"), lookBox, true,
                                i18n("Panero's own texts are not translated yet, so a translated interface is partly "
                                     "English. Takes effect after a restart.")));

    // ---- colours of the file list (light and dark sets)
    auto *colorBox = new QGroupBox(i18n("File list colors"), widget());
    auto *colorLayout = new QVBoxLayout(colorBox);
    auto *tabs = new QTabWidget(colorBox);
    for (bool dark : {false, true}) {
        auto *page = new QWidget(tabs);
        auto *grid = new QGridLayout(page);
        int row = 0;
        for (const PaneroTheme::ColorKey &k : PaneroTheme::colorKeys()) {
            const QString key = QString::fromLatin1(k.key);
            const QString configKey = PaneroTheme::keyPrefix(dark) + key;
            auto *button = new KColorButton(page);
            button->setDefaultColor(PaneroTheme::suggestedColor(dark, k.member));
            auto *label = new QLabel(colorLabel(key) + QLatin1Char(':'), page);
            label->setBuddy(button);
            grid->addWidget(label, row / 2, (row % 2) * 2);
            if (PaneroTheme::canBeTransparent(k.member)) {
                // "Transparent": the row keeps its background (cursor: only the frame shows)
                auto *cell = new QWidget(page);
                auto *cellLayout = new QHBoxLayout(cell);
                cellLayout->setContentsMargins(0, 0, 0, 0);
                cellLayout->addWidget(button, 1);
                auto *transparent = new QCheckBox(i18n("Transparent"), cell);
                transparent->setToolTip(k.member == &PaneroTheme::Scheme::currentBackground
                                            ? i18n("No fill: only the frame shows the cursor row")
                                            : i18n("No fill: marked files are shown by their text color only"));
                connect(transparent, &QCheckBox::toggled, button, &QWidget::setDisabled);
                cellLayout->addWidget(transparent);
                m_transparent.insert(configKey, transparent);
                grid->addWidget(cell, row / 2, (row % 2) * 2 + 1);
            } else {
                grid->addWidget(button, row / 2, (row % 2) * 2 + 1);
            }
            m_colorButtons.insert(configKey, button);
            ++row;
        }
        tabs->addTab(page, dark ? i18n("Dark appearance") : i18n("Light appearance"));
    }
    tabs->setCurrentIndex(PaneroTheme::isDark() ? 1 : 0);
    colorLayout->addWidget(tabs);
    m_classicColors = new QCheckBox(i18n("Use the classic Krusader color settings instead"), colorBox);
    m_classicColors->setToolTip(i18n("Uses the colors from Settings > Advanced > Colors."));
    colorLayout->addWidget(m_classicColors);
    colorLayout->addWidget(addNote(i18n("The classic colors are in <a href=\"settings:colors\">Advanced › Colors</a>."), colorBox));
    connect(m_classicColors, &QCheckBox::toggled, tabs, &QWidget::setDisabled);
    m_layout->addWidget(colorBox);

    finishSetup();
}

void KgPaneroAppearance::load()
{
    const KConfigGroup g(krConfig, PaneroTheme::GROUP);
    m_theme->setCurrentIndex(PaneroSettings::theme());
    m_paneroStyle->setChecked(PaneroSettings::paneroStyle());
    m_iconSet->setCurrentIndex(qMax(0, m_iconSet->findData(PaneroSettings::iconSet())));
    m_iconTheme->setCurrentIndex(qMax(0, m_iconTheme->findData(PaneroSettings::iconTheme())));
    m_font->setCurrentIndex(qMax(0, m_font->findData(PaneroSettings::font())));
    m_font->setEnabled(m_paneroStyle->isChecked());
    PaneroSettings::setFolderColor(m_folderColor, PaneroSettings::storedFolderColor());
    bool menubar = KConfigGroup(krConfig, "Startup").readEntry("Show menubar", false);
    if (QAction *action = menubarAction())
        menubar = action->isChecked();
    m_menuMode->setCurrentIndex(menubar ? 1 : 0);
    m_activityButton->setCurrentIndex(qMax(0, m_activityButton->findData(g.readEntry("Activity Button", QStringLiteral("progress")))));
    m_classicColors->setChecked(!g.readEntry("Use Panero Colors", true));
    for (const PaneroTheme::ColorKey &k : PaneroTheme::colorKeys()) {
        for (bool dark : {false, true}) {
            const QString configKey = PaneroTheme::keyPrefix(dark) + QLatin1String(k.key);
            QColor c = PaneroTheme::readColor(g.readEntry(configKey, QString()));
            if (!c.isValid())
                c = PaneroTheme::defaultScheme(dark).*(k.member);
            const bool transparent = c.alpha() == 0;
            KColorButton *button = m_colorButtons.value(configKey);
            button->setColor(transparent ? button->defaultColor() : c);
            if (QCheckBox *box = m_transparent.value(configKey))
                box->setChecked(transparent);
        }
    }
}

bool KgPaneroAppearance::save()
{
    KConfigGroup g(krConfig, PaneroTheme::GROUP);
    PaneroSettings::setTheme(m_theme->currentIndex());
    PaneroSettings::setPaneroStyle(m_paneroStyle->isChecked());
    PaneroSettings::setIconSet(m_iconSet->currentData().toString());
    if (m_iconTheme->count() > 1)
        PaneroSettings::setIconTheme(m_iconTheme->currentData().toString());
    if (m_font->count() > 1)
        PaneroSettings::setFont(m_font->currentData().toString());
    PaneroSettings::setStoredFolderColor(PaneroSettings::folderColor(m_folderColor));
    if (QAction *action = menubarAction()) {
        if (action->isChecked() != m_menuMode->currentData().toBool())
            action->trigger();
    }
    g.writeEntry("Use Panero Colors", !m_classicColors->isChecked());
    g.writeEntry("Activity Button", m_activityButton->currentData().toString());
    for (const PaneroTheme::ColorKey &k : PaneroTheme::colorKeys()) {
        for (bool dark : {false, true}) {
            const QString configKey = PaneroTheme::keyPrefix(dark) + QLatin1String(k.key);
            const QColor def = PaneroTheme::defaultScheme(dark).*(k.member);
            QCheckBox *transparent = m_transparent.value(configKey);
            KColorButton *button = m_colorButtons.value(configKey);
            // store only real customisations so later default improvements still apply
            if (transparent && transparent->isChecked()) {
                if (def.alpha() == 0)
                    g.deleteEntry(configKey);
                else
                    g.writeEntry(configKey, QStringLiteral("transparent"));
            } else if (def.alpha() > 0 && button->color() == def) {
                g.deleteEntry(configKey);
            } else {
                g.writeEntry(configKey, button->color().name());
            }
        }
    }
    return false;
}

void KgPaneroAppearance::defaults()
{
    m_theme->setCurrentIndex(0);
    m_paneroStyle->setChecked(true);
    m_iconSet->setCurrentIndex(0); // Panero Line (D-045 B18)
    m_iconTheme->setCurrentIndex(qMax(0, m_iconTheme->findData(PaneroAppearance::defaultIconTheme())));
    m_font->setCurrentIndex(0);
    m_folderColor->setCurrentIndex(0);
    m_menuMode->setCurrentIndex(0);
    m_activityButton->setCurrentIndex(1); // Percentage and time left
    m_classicColors->setChecked(false);
    for (auto it = m_colorButtons.constBegin(); it != m_colorButtons.constEnd(); ++it)
        it.value()->setColor(it.value()->defaultColor());
    for (const PaneroTheme::ColorKey &k : PaneroTheme::colorKeys()) {
        for (bool dark : {false, true}) {
            if (QCheckBox *box = m_transparent.value(PaneroTheme::keyPrefix(dark) + QLatin1String(k.key)))
                box->setChecked((PaneroTheme::defaultScheme(dark).*(k.member)).alpha() == 0);
        }
    }
}

// ========================================================================== Panels

KgPaneroPanels::KgPaneroPanels(bool first, QWidget *parent)
    : KgPaneroPage(first, parent)
{
    QFormLayout *form;
    QGroupBox *listBox = addGroup(i18n("File list"), &form);
    m_density = new QComboBox(listBox);
    PaneroSettings::fillDensityCombo(m_density);
    form->addRow(i18n("Density:"), m_density);
    m_rowHeight = new QSpinBox(listBox);
    m_rowHeight->setRange(PaneroTheme::MinRowHeight, PaneroTheme::MaxRowHeight);
    m_rowHeight->setSuffix(i18nc("pixels", " px"));
    m_rowHeight->setToolTip(i18n("Row height in the details view. Rows never get smaller than the "
                                 "font and icon need, so nothing is clipped."));
    form->addRow(i18n("Row height:"), m_rowHeight);
    m_iconSize = new QComboBox(listBox);
    for (int size : PaneroSettings::iconSizes())
        m_iconSize->addItem(i18nc("icon size in pixels", "%1 px", size), size);
    form->addRow(i18n("Icon size:"), m_iconSize);
    form->addRow(QString(), createCheckBox(QString::fromLatin1(PaneroTheme::GROUP), QStringLiteral("Alternating Rows"), true,
                                           i18n("Alternating row backgrounds"), listBox));
    form->addRow(QString(), createCheckBox(QString::fromLatin1(PaneroTheme::GROUP), QStringLiteral("Mark Indicator"), false,
                                           i18n("Show a check badge on marked files"), listBox));
    m_showHidden = new QCheckBox(i18n("Show hidden files"), listBox);
    m_showHidden->setToolTip(i18n("Also View > Show Hidden Files (Alt+.)"));
    form->addRow(QString(), m_showHidden);
    m_previews = new QCheckBox(i18n("Thumbnails instead of icons in the details view"), listBox);
    m_previews->setToolTip(i18n("Pictures and documents show a small preview. The Thumbnails view "
                                "(toolbar: Details / Thumbnails) always shows previews."));
    form->addRow(QString(), m_previews);
    addNote(i18n("Fonts, sorting, columns, tabs and the path bar: <a href=\"settings:panel\">Advanced › Panel</a>."));

    connect(m_density, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KgPaneroPanels::densityChanged);
    connect(m_rowHeight, QOverload<int>::of(&QSpinBox::valueChanged), this, &KgPaneroPanels::sizesEdited);
    connect(m_iconSize, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KgPaneroPanels::sizesEdited);
    finishSetup();
}

void KgPaneroPanels::densityChanged(int index)
{
    if (m_updatingDensity)
        return;
    int height, size;
    if (!PaneroSettings::densityValues(index, &height, &size))
        return;
    m_updatingDensity = true;
    m_rowHeight->setValue(height);
    m_iconSize->setCurrentIndex(qMax(0, m_iconSize->findData(size)));
    m_updatingDensity = false;
}

void KgPaneroPanels::sizesEdited()
{
    if (m_updatingDensity)
        return;
    m_updatingDensity = true;
    m_density->setCurrentIndex(PaneroSettings::densityIndex(m_rowHeight->value(), m_iconSize->currentData().toInt()));
    m_updatingDensity = false;
}

void KgPaneroPanels::load()
{
    const int size = PaneroSettings::iconSize();
    if (m_iconSize->findData(size) < 0 && size > 0) // a size set elsewhere (Advanced > Panel, zoom)
        m_iconSize->addItem(i18nc("icon size in pixels", "%1 px", size), size);
    m_updatingDensity = true;
    m_iconSize->setCurrentIndex(qMax(0, m_iconSize->findData(size)));
    m_rowHeight->setValue(PaneroSettings::rowHeight());
    m_updatingDensity = false;
    sizesEdited();
    m_showHidden->setChecked(PaneroSettings::showHidden());
    m_previews->setChecked(PaneroSettings::detailsPreviews());
}

bool KgPaneroPanels::save()
{
    PaneroSettings::setRowHeightAndIconSize(m_rowHeight->value(), m_iconSize->currentData().toInt());
    PaneroSettings::applyShowHidden(m_showHidden->isChecked());
    if (m_previews->isChecked() != PaneroSettings::detailsPreviews())
        PaneroSettings::applyDetailsPreviews(m_previews->isChecked());
    return false;
}

void KgPaneroPanels::defaults()
{
    m_density->setCurrentIndex(1); // comfortable: sets row height and icon size
    m_showHidden->setChecked(_ShowHidden);
    m_previews->setChecked(false);
}

// ==================================================================== Mouse & keys

KgPaneroMouse::KgPaneroMouse(bool first, QWidget *parent)
    : KgPaneroPage(first, parent)
{
    QFormLayout *form;
    QGroupBox *mouseBox = addGroup(i18n("Mouse"), &form);
    m_selection = new QComboBox(mouseBox);
    PaneroSettings::fillSelectionCombo(m_selection, PaneroSettings::mouseSelection());
    form->addRow(i18n("Selection:"), m_selection);
    m_holdFeedback = new QComboBox(mouseBox);
    PaneroSettings::fillHoldFeedbackCombo(m_holdFeedback);
    form->addRow(i18n("Hold feedback:"), m_holdFeedback);
    form->addRow(addNote(i18n("Total Commander, Konqueror and custom modes, and the hold time: "
                                         "<a href=\"settings:panel-mouse\">Advanced › Panel › Selection Mode</a>."),
                                    mouseBox));
    form->addRow(QString(), createCheckBox(QStringLiteral("Image Viewer"), QStringLiteral("Middle Click Full Screen"), true,
                                           i18n("Middle-click in Photos switches full screen"), mouseBox, false,
                                           i18n("A double-click on the photo goes back to Panero.")));

    QGroupBox *keysBox = addGroup(i18n("Keyboard"), &form);
    auto *shortcuts = new QPushButton(QIcon::fromTheme(QStringLiteral("configure-shortcuts")), i18n("Keyboard Shortcuts…"), keysBox);
    connect(shortcuts, &QPushButton::clicked, this, []() {
        if (QAction *keys = krApp->actionCollection()->action(KStandardAction::name(KStandardAction::KeyBindings)))
            keys->trigger();
    });
    form->addRow(i18n("Shortcuts:"), shortcuts);
    form->addRow(addNote(i18n("The function key bar and the command line: "
                                         "<a href=\"settings:startup\">Advanced › Startup</a>."),
                                    keysBox));
    finishSetup();
}

void KgPaneroMouse::load()
{
    const QString mode = PaneroSettings::mouseSelection();
    if (m_selection->findData(mode) < 0)
        m_selection->addItem(i18n("Other (set in Advanced > Panel)"), mode);
    m_selection->setCurrentIndex(m_selection->findData(mode));
    m_holdFeedback->setCurrentIndex(qMax(0, m_holdFeedback->findData(
        KConfigGroup(krConfig, "Look&Feel").readEntry("Hold Indicator", QStringLiteral("pie")))));
}

bool KgPaneroMouse::save()
{
    KConfigGroup(krConfig, "Look&Feel").writeEntry("Hold Indicator", m_holdFeedback->currentData().toString());
    const QString mode = m_selection->currentData().toString();
    if (mode == PaneroSettings::mouseSelection())
        return false;
    PaneroSettings::setMouseSelection(mode);
    PaneroSettings::recreatePanels();
    return false;
}

void KgPaneroMouse::defaults()
{
    m_selection->setCurrentIndex(m_selection->findData(QString::number(_MouseSelection)));
    m_holdFeedback->setCurrentIndex(0);
}

// =================================================================== Drives & cloud

KgPaneroDrives::KgPaneroDrives(bool first, QWidget *parent)
    : KgPaneroPage(first, parent)
{
    QFormLayout *form;
    QGroupBox *drivesBox = addGroup(i18n("Drives"), &form);
    m_showDrives = new QCheckBox(i18n("Show drive buttons above each panel"), drivesBox);
    m_showDrives->setToolTip(i18n("System, Home, USB drives, network shares and cloud drives as buttons; "
                                  "a click opens the drive in that panel. Alt+F1 / Alt+F2 open the drive list."));
    form->addRow(QString(), m_showDrives);
    // D-024: icon size and text of the buttons (replaces "Icon and name / Icon only")
    m_driveIconSize = new QComboBox(drivesBox);
    for (const auto &option : PaneroDriveBar::iconSizeOptions())
        m_driveIconSize->addItem(option.second, option.first);
    connect(m_showDrives, &QCheckBox::toggled, m_driveIconSize, &QWidget::setEnabled);
    form->addRow(i18n("Icon size:"), m_driveIconSize);
    m_driveText = new QComboBox(drivesBox);
    for (const auto &option : PaneroDriveBar::textOptions())
        m_driveText->addItem(option.second, option.first);
    m_driveText->setToolTip(i18n("The full name is always in the button's tooltip."));
    connect(m_showDrives, &QCheckBox::toggled, m_driveText, &QWidget::setEnabled);
    form->addRow(i18n("Text:"), m_driveText);
    form->addRow(QString(), createCheckBox(QStringLiteral("Look&Feel"), QStringLiteral("Media Button Visible"), true,
                                           i18n("Show the drive list button next to the path"), drivesBox, true,
                                           i18n("A button left of the path with all drives (Alt+F1 / Alt+F2)")));

    QGroupBox *cloudBox = addGroup(i18n("Sidebar"), &form);
    m_showRecent = new QCheckBox(i18n("Show the Recent section in the sidebar"), cloudBox);
    m_showRecent->setToolTip(i18n("The folders and files you used lately, in Panero and in other programs. "
                                  "Its menu clears it; nothing is deleted."));
    form->addRow(QString(), m_showRecent);
    m_showCloud = new QCheckBox(i18n("Show the Cloud section in the sidebar"), cloudBox);
#ifdef Q_OS_WIN
    m_showCloud->setToolTip(i18n("The cloud apps' folders found on this PC (OneDrive, Google Drive, Dropbox…)."));
#else
    m_showCloud->setToolTip(i18n("Cloud drives and servers you added (Add Cloud…, Connect to Server…)."));
#endif
    form->addRow(QString(), m_showCloud);
#ifndef Q_OS_WIN
    addNote(i18n("Which drives the drive list shows (sizes, file systems, hidden mount points): "
                 "<a href=\"settings:panel-media\">Advanced › Panel › Media Menu</a>."));
#endif
    finishSetup();
}

void KgPaneroDrives::load()
{
    m_showDrives->setChecked(PaneroSettings::showDriveButtons());
    m_driveIconSize->setCurrentIndex(qMax(0, m_driveIconSize->findData(PaneroDriveBar::iconSizeInSettings())));
    m_driveText->setCurrentIndex(qMax(0, m_driveText->findData(PaneroDriveBar::textInSettings())));
    m_driveIconSize->setEnabled(m_showDrives->isChecked());
    m_driveText->setEnabled(m_showDrives->isChecked());
    m_showCloud->setChecked(PaneroSettings::showCloud());
    m_showRecent->setChecked(PaneroSettings::showRecent());
}

bool KgPaneroDrives::save()
{
    PaneroSettings::setShowDriveButtons(m_showDrives->isChecked());
    PaneroDriveBar::saveAppearance(m_driveIconSize->currentData().toInt(), m_driveText->currentData().toString());
    PaneroSettings::setShowCloud(m_showCloud->isChecked());
    PaneroRecent::setShown(m_showRecent->isChecked());
    return false;
}

void KgPaneroDrives::defaults()
{
    m_showDrives->setChecked(true); // Panero: on by default (D-046)
    m_driveIconSize->setCurrentIndex(m_driveIconSize->findData(22));
    m_driveText->setCurrentIndex(m_driveText->findData(QStringLiteral("beside")));
    m_showCloud->setChecked(PANERO_CLOUD_DEFAULT);
    m_showRecent->setChecked(true);
}

// ============================================================== Desktop integration (Linux)

#ifndef Q_OS_WIN
KgPaneroDesktop::KgPaneroDesktop(bool first, QWidget *parent)
    : KgPaneroPage(first, parent)
{
    QFormLayout *form;
    QGroupBox *box = addGroup(i18n("Default file manager"), &form);
    m_defaultFileManager = new QCheckBox(i18n("Open folders from other applications in Panero"), box);
    m_defaultFileManager->setObjectName(QStringLiteral("paneroDefaultFileManager"));
    form->addRow(m_defaultFileManager);
    const QString other = PaneroDefaultFileManager::otherFileManagerName();
    form->addRow(addNote(i18n("“Show in folder” in a browser or a mail program, and folders opened from the desktop or "
                              "another application, open in a Panero tab.")
                             + QStringLiteral("<br>")
                             + (other.isEmpty() ? i18n("Turn it off to give them back to the desktop's file manager.")
                                                : i18n("Turn it off to give them back to %1.", other.toHtmlEscaped()))
                             + QStringLiteral("<br>")
                             // dev.4 (owner): Files kept answering until the next login
                             + i18n("Log out and back in (or restart the computer) after switching: until then, "
                                    "applications that are already open may keep using the previous file manager."),
                         box));

    // F2 (D-055): the tools as the default programs for their files, each off by default
    const auto programs = PaneroDefaultPrograms::programs();
    if (!programs.isEmpty()) {
        QFormLayout *programForm;
        QGroupBox *programBox = addGroup(i18n("Default programs"), &programForm);
        for (const auto &program : programs) {
            auto *check = new QCheckBox(program.text, programBox);
            check->setObjectName(QStringLiteral("paneroDefaultProgram-") + program.id);
            programForm->addRow(check);
            m_defaultPrograms.insert(program.id, check);
            const QString other = PaneroDefaultPrograms::otherProgramName(program.id);
            if (!other.isEmpty())
                programForm->addRow(addNote(i18n("Turn it off to give them back to %1.", other.toHtmlEscaped()), programBox));
        }
        programForm->addRow(addNote(i18n("Files opened from the desktop, a browser or another application then open in the "
                                         "Panero tool. In Panero, F3 opens them there either way."),
                                    programBox));
    }

    // FM-8 (D-057): other applications' Open and Save dialogs, off by default
    QFormLayout *dialogForm;
    QGroupBox *dialogBox = addGroup(i18n("Open and Save dialogs"), &dialogForm);
    m_portalDialogs = new QCheckBox(i18n("Show Panero's dialog when other applications open or save files"), dialogBox);
    m_portalDialogs->setObjectName(QStringLiteral("paneroPortalDialogs"));
    dialogForm->addRow(m_portalDialogs);
    QString dialogNote = i18n("For applications that use the desktop's portal: Firefox, Chromium, Flatpak applications and newer "
                              "GTK applications. Others keep the desktop's dialog. When Panero's dialog cannot open, the desktop's "
                              "dialog opens instead.")
        + QStringLiteral("<br>") + i18n("The desktop reads the setting when its portal starts: Panero offers to restart it after switching, "
                                        "otherwise it works after the next sign-in.");
    if (!PaneroPortalConfig::isInstalled()) {
        m_portalDialogs->setEnabled(false);
        dialogNote += QStringLiteral("<br>") + i18n("Not in this installation: it comes with Panero's package.");
    }
    dialogForm->addRow(addNote(dialogNote, dialogBox));
    finishSetup();
}

void KgPaneroDesktop::showEvent(QShowEvent *event)
{
    KgPaneroPage::showEvent(event);
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    // after the layout settles: the switch moves when other groups add rows (the Player's switch)
    QTimer::singleShot(600, this, [this]() {
        if (!m_portalDialogs->isVisible())
            return;
        const QPoint centre = m_portalDialogs->mapToGlobal(QPoint(m_portalDialogs->height() / 2 + 40, m_portalDialogs->height() / 2));
        qInfo("ui: settings portal switch at %d,%d", centre.x(), centre.y());
    });
}

void KgPaneroDesktop::load()
{
    m_defaultFileManager->setChecked(PaneroDefaultFileManager::isEnabled());
    m_portalDialogs->setChecked(PaneroPortalConfig::isEnabled());
    for (auto it = m_defaultPrograms.constBegin(); it != m_defaultPrograms.constEnd(); ++it)
        it.value()->setChecked(PaneroDefaultPrograms::isEnabled(it.key()));
}

bool KgPaneroDesktop::save()
{
    for (auto it = m_defaultPrograms.constBegin(); it != m_defaultPrograms.constEnd(); ++it) {
        const bool wanted = it.value()->isChecked();
        if (wanted == PaneroDefaultPrograms::isEnabled(it.key()))
            continue;
        const QString error = PaneroDefaultPrograms::setEnabled(it.key(), wanted);
        if (!error.isEmpty()) {
            PaneroMessage::error(this, error, i18n("Default Programs"));
            it.value()->setChecked(PaneroDefaultPrograms::isEnabled(it.key()));
        }
    }
    const bool dialogs = m_portalDialogs->isChecked();
    if (dialogs != PaneroPortalConfig::isEnabled()) {
        const QString error = PaneroPortalConfig::setEnabled(dialogs);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: portal switch on=%d error=%s", int(dialogs), qPrintable(error));
        if (!error.isEmpty()) {
            PaneroMessage::error(this, error, i18n("Open and Save Dialogs"));
            m_portalDialogs->setChecked(PaneroPortalConfig::isEnabled());
        } else {
            askPortalRestart(dialogs);
        }
    }
    const bool on = m_defaultFileManager->isChecked();
    if (on == PaneroDefaultFileManager::isEnabled())
        return false;
    const QString error = PaneroDefaultFileManager::setEnabled(on);
    if (!error.isEmpty()) {
        PaneroMessage::error(this, error, i18n("Default File Manager"));
        m_defaultFileManager->setChecked(PaneroDefaultFileManager::isEnabled());
    }
    return false;
}

void KgPaneroDesktop::askPortalRestart(bool on)
{
    // the owner's test of 0.11.0~dev.1: after the switch the dialogs stayed GNOME's until the
    // next sign-in, which the note under the switch said, but too quietly
    PaneroPopup popup(this, PaneroPopup::Question,
                      on ? i18n("Show Panero's dialog from now on?") : i18n("Show the desktop's dialog again from now on?"),
                      i18n("The desktop reads this setting when its portal starts: at the next sign-in, or now if Panero restarts "
                           "the portal. Open programs keep running; an Open or Save dialog that is open now closes, and a screen "
                           "share stops."));
    popup.addButton(i18n("At the Next Sign-In"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(i18n("&Restart the Portal Now"), QIcon(), 1, PaneroPopup::Primary);
    const bool now = popup.run() == 1;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: portal restart asked now=%d", int(now));
    if (!now)
        return;
    QPointer<QWidget> owner(this);
    PaneroPortalConfig::restartPortal(this, [owner](const QString &error) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: portal restart error=%s", qPrintable(error.isEmpty() ? QStringLiteral("none") : error));
        if (!error.isEmpty() && owner)
            PaneroMessage::error(owner, i18n("The portal could not be restarted (%1). The setting works after the next sign-in.", error),
                                 i18n("Open and Save Dialogs"));
    });
}

void KgPaneroDesktop::defaults()
{
    m_defaultFileManager->setChecked(false);
    m_portalDialogs->setChecked(false);
    for (QCheckBox *check : qAsConst(m_defaultPrograms))
        check->setChecked(false);
}
#endif

// ============================================================== Windows integration

#ifdef Q_OS_WIN
KgPaneroWindows::KgPaneroWindows(bool first, QWidget *parent)
    : KgPaneroPage(first, parent)
{
    QFormLayout *form;
    QGroupBox *menuBox = addGroup(i18n("Right-click menu"), &form);
    m_rightClickMenu = new QComboBox(menuBox);
    PaneroSettings::fillRightClickMenuCombo(m_rightClickMenu);
    form->addRow(i18n("Right-click menu:"), m_rightClickMenu);
    form->addRow(addNote(i18n("The Explorer menu shows Explorer's items (Open with, Send to, "
                                         "the cloud apps...) with Panero's own items on top."),
                                    menuBox));

    QGroupBox *appsBox = addGroup(i18n("Programs"), &form);
    auto *terminalLabel = new QLabel(i18n("Terminal:"), appsBox);
    form->addRow(terminalLabel, createURLRequester(QStringLiteral("General"), QStringLiteral("Terminal"), QStringLiteral(_Terminal),
                                                   terminalLabel, appsBox, false, i18n("%d is replaced by the folder.")));
    auto *editorLabel = new QLabel(i18n("Editor (F4):"), appsBox);
    form->addRow(editorLabel, createURLRequester(QStringLiteral("General"), QStringLiteral("Editor"), QStringLiteral(_Editor),
                                                 editorLabel, appsBox, false,
                                                 i18n("'internal editor' uses Panero's own: Panero Text for text files.")));

    // Windows lets only the user choose what opens a file (D-077, W10): the installer offers the
    // tools, a button opens the page of Windows' settings with the types of one of them
    QGroupBox *openBox = addGroup(i18n("Default programs"), &form);
    const QString apps = QStringLiteral("Software\\RegisteredApplications");
    const QSettings ownApps(QStringLiteral("HKEY_CURRENT_USER\\") + apps, QSettings::NativeFormat);
    const QSettings allApps(QStringLiteral("HKEY_LOCAL_MACHINE\\") + apps, QSettings::NativeFormat);
    bool offered = false;
    for (const QString &name : {QStringLiteral("Panero Photos"), QStringLiteral("Panero PDF"), QStringLiteral("Panero Player"), QStringLiteral("Panero Text")}) {
        const bool own = ownApps.contains(name);
        if (!own && !allApps.contains(name))
            continue;
        offered = true;
        auto *button = new QPushButton(i18n("Choose in Windows Settings…"), openBox);
        connect(button, &QPushButton::clicked, this, [name, own]() {
            QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:defaultapps?%1=%2")
                                               .arg(own ? QStringLiteral("registeredAppUser") : QStringLiteral("registeredAppMachine"),
                                                    QString::fromLatin1(QUrl::toPercentEncoding(name)))));
        });
        form->addRow(i18nc("a program and what opens in it", "%1:", name), button);
    }
    form->addRow(addNote(offered ? i18n("Windows lets only you choose which program opens a file by a double-click. In Explorer, "
                                        "Panero's tools are also under “Open with”. In Panero, F3 opens them either way.")
                                 : i18n("Panero's installer offers the tools to Windows; this Panero was not installed with it."),
                         openBox));

    QGroupBox *filesBox = addGroup(i18n("Files"), &form);
    form->addRow(QString(), createCheckBox(QStringLiteral("Look&Feel"), QStringLiteral("Rename Selects Extension"),
                                           _RenameSelectsExtension, i18n("Rename (F2) selects the extension too"), filesBox,
                                           false, i18n("Off: only the name is selected, as in Explorer.")));
    finishSetup();
}

void KgPaneroWindows::load()
{
    m_rightClickMenu->setCurrentIndex(PaneroSettings::explorerMenu() ? 0 : 1);
}

bool KgPaneroWindows::save()
{
    PaneroSettings::setExplorerMenu(m_rightClickMenu->currentData().toBool());
    return false;
}

void KgPaneroWindows::defaults()
{
    m_rightClickMenu->setCurrentIndex(0);
}
#endif

// ======================================================================= Advanced

KgPaneroAdvancedIntro::KgPaneroAdvancedIntro(bool first, QWidget *parent)
    : KonfiguratorPage(first, parent)
{
    auto *inner = new QWidget(this);
    setWidget(inner);
    setWidgetResizable(true);
    auto *layout = new QVBoxLayout(inner);
    auto *text = createSettingsLink(
        i18n("<p>Krusader's original settings, for everything Panero's own pages do not cover: "
             "<a href=\"settings:startup\">Startup</a>, <a href=\"settings:panel\">Panel</a>, "
             "<a href=\"settings:colors\">Colors</a>, <a href=\"settings:general\">General</a>, "
             "<a href=\"settings:fine-tuning\">Fine-Tuning</a>, <a href=\"settings:archives\">Archives</a>, "
             "<a href=\"settings:dependencies\">Dependencies</a>, <a href=\"settings:useractions\">User Actions</a> "
             "and <a href=\"settings:protocols\">Protocols</a>.</p>"
             "<p>Options that Panero sets on its own pages (look, colors, drives) are hidden there "
             "or point to the Panero page.</p>"),
        inner);
    layout->addWidget(text);
    layout->addStretch(1);
}
