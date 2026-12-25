/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofirststart.h"

#include "paneromessage.h"
#include "paneropopup.h"
#include "panerosettings.h"
#include "../Help/paneroguide.h"
#include "../Panel/paneroappearance.h"
#include "../krglobal.h"
#include "../paneroimport.h"
#include "../paneronavigation.h"
#include "../paneroonepanel.h"
#include "../panerorecent.h"
#ifndef Q_OS_WIN
#include "../panerodefaultfilemanager.h"
#include "../panerodefaultprograms.h"
#endif

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <cstdio>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>

namespace
{
QLabel *hint(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    QPalette pal = label->palette();
    // readable secondary text (the disabled colour was too faint, D-045 FS-3)
    QColor muted = pal.color(QPalette::WindowText);
    muted.setAlphaF(0.72);
    pal.setColor(QPalette::WindowText, muted);
    label->setPalette(pal);
    return label;
}

/// mouse selection modes as stored in Look&Feel/Mouse Selection
const QString ClassicMouse = QStringLiteral("0");
const QString CommanderMouse = QStringLiteral("5");
} // namespace

// ---------------------------------------------------------------- PaneroChoiceCard

PaneroChoiceCard::PaneroChoiceCard(Kind kind, const QString &title, const QString &text, QWidget *parent)
    : QAbstractButton(parent), m_kind(kind), m_text(text)
{
    setText(title);
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(title);
    setAccessibleDescription(text);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize PaneroChoiceCard::sizeHint() const
{
    const QFontMetrics fm(font());
    QFont titleFont = font();
    titleFont.setBold(true);
    // drawing 86 + title + four lines of text + the paddings
    return QSize(fm.horizontalAdvance(QLatin1Char('x')) * 27, 14 + 86 + 10 + QFontMetrics(titleFont).lineSpacing() + 4 + fm.lineSpacing() * 4 + 14);
}

void PaneroChoiceCard::enterEvent(PaneroQt::EnterEvent *event)
{
    m_hover = true;
    update();
    QAbstractButton::enterEvent(event);
}

void PaneroChoiceCard::leaveEvent(QEvent *event)
{
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void PaneroChoiceCard::paintDiagram(QPainter &p, const QRectF &area) const
{
    const QPalette pal = palette();
    const QColor frame = pal.color(QPalette::Mid);
    const QColor paper = pal.color(QPalette::Base);
    const QColor accent = pal.color(QPalette::Highlight);
    const QColor mark(0xc6, 0x28, 0x28);
    p.setPen(QPen(frame, 1));
    p.setBrush(pal.color(QPalette::AlternateBase));
    p.drawRoundedRect(area, 5, 5);
    const QRectF inner = area.adjusted(7, 7, -7, -7);
    const bool two = m_kind != OnePanel;
    const qreal gap = 6;
    const qreal paneWidth = two ? (inner.width() - gap) / 2 : inner.width();
    for (int pane = 0; pane < (two ? 2 : 1); ++pane) {
        const QRectF r(inner.left() + pane * (paneWidth + gap), inner.top(), paneWidth, inner.height());
        p.setPen(QPen(frame, 1));
        p.setBrush(paper);
        p.drawRect(r);
        const qreal rowH = r.height() / 6.0;
        for (int row = 0; row < 5; ++row) {
            const QRectF line(r.left() + 5, r.top() + 5 + row * rowH, r.width() - 10, rowH - 3);
            QColor text = pal.color(QPalette::Text);
            text.setAlphaF(0.22);
            if (pane == 0 && m_kind == Commander && (row == 1 || row == 2)) {
                QColor fill = mark;
                fill.setAlphaF(0.16);
                p.fillRect(line, fill);
                text = mark;
                // the check badge of a marked row
                p.setPen(QPen(mark, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const qreal cy = line.center().y();
                p.drawPolyline(QVector<QPointF>{{line.left() + 2, cy}, {line.left() + 4, cy + 2}, {line.left() + 8, cy - 2.5}});
            } else if (pane == 0 && m_kind != Commander && row == 1) {
                QColor fill = accent;
                fill.setAlphaF(0.30);
                p.fillRect(line, fill);
            }
            if (pane == 1 && m_kind == Commander && row == 0) {
                p.setPen(QPen(accent, 1.2));
                p.setBrush(Qt::NoBrush);
                p.drawRect(line.adjusted(0.5, 0.5, -0.5, -0.5));
            }
            p.setPen(Qt::NoPen);
            p.setBrush(text);
            p.drawRect(QRectF(line.left() + 11, line.center().y() - 1, line.width() * (0.55 - 0.08 * (row % 3)), 2.2));
        }
    }
}

void PaneroChoiceCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
    const bool on = isChecked();
    QColor border = on ? pal.color(QPalette::Highlight) : pal.color(QPalette::Mid);
    if (!on && m_hover && isEnabled())
        border = pal.color(QPalette::Highlight).lighter(130);
    p.setPen(QPen(border, on ? 2.2 : 1.2));
    p.setBrush(pal.color(QPalette::Base));
    p.drawRoundedRect(card, 9, 9);
    if (hasFocus()) {
        QPen focus(pal.color(QPalette::Highlight), 1, Qt::DotLine);
        p.setPen(focus);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(card.adjusted(3, 3, -3, -3), 7, 7);
    }
    if (!isEnabled())
        p.setOpacity(0.45);

    const qreal pad = 14;
    paintDiagram(p, QRectF(card.left() + pad, card.top() + pad, card.width() - 2 * pad, 86));

    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(font().pointSizeF() * 1.08);
    p.setFont(titleFont);
    p.setPen(pal.color(QPalette::Text));
    const QRectF titleRect(card.left() + pad, card.top() + pad + 96, card.width() - 2 * pad, QFontMetrics(titleFont).lineSpacing());
    // KDE adds an accelerator "&" to button texts; the card draws its own text
    p.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, KLocalizedString::removeAcceleratorMarker(text()));

    p.setFont(font());
    QColor body = pal.color(QPalette::Text);
    body.setAlphaF(0.75);
    p.setPen(body);
    const QRectF textRect(card.left() + pad, titleRect.bottom() + 4, card.width() - 2 * pad, card.bottom() - titleRect.bottom() - pad);
    p.drawText(textRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_text);
}

// ---------------------------------------------------------------- PaneroFirstStart

void PaneroFirstStart::runOnFirstStart()
{
    if (!krConfig)
        krConfig = KSharedConfig::openConfig().data();
    const KConfigGroup top(krConfig, QString());
    if (!top.readEntry("First Time", true))
        return; // an existing user (or imported Krusader settings)
    if (qEnvironmentVariableIsSet("PANERO_NO_FIRST_START_ASSISTANT"))
        return; // automated runs that start with an empty profile
    PaneroFirstStart welcome(nullptr, PaneroImport::canOfferOnWelcomePage());
    if (welcome.exec() == QDialog::Accepted) {
        if (welcome.importKrusader()) {
            // Krusader's settings decide the way of working; the other steps' choices stay
            if (PaneroImport::importFromWelcomePage(nullptr))
                krConfig = KSharedConfig::openConfig().data();
        }
        welcome.save();
        krConfig->sync();
        PaneroAppearance::instance()->apply(); // the main window is created with the new look
    }
    KConfigGroup panero(krConfig, "Panero");
    panero.writeEntry("First Start Assistant Shown", true);
    panero.writeEntry("Krusader Import Offered", true);
    krConfig->sync();
}

void PaneroFirstStart::afterStart(QWidget *window)
{
#ifndef Q_OS_WIN
    KConfigGroup panero(krConfig, "Panero");
    if (!panero.readEntry("Connect Cloud After Start", false))
        return;
    panero.deleteEntry("Connect Cloud After Start");
    krConfig->sync();
    // once the window is on screen: Add Cloud… as from the sidebar's + menu
    QTimer::singleShot(600, window, []() {
        if (PaneroNavigationDock *sidebar = PaneroNavigationDock::instance())
            sidebar->addCloud();
    });
#else
    Q_UNUSED(window)
#endif
}

void PaneroFirstStart::showFromHelp(QWidget *parent)
{
    PaneroFirstStart welcome(parent);
    if (welcome.exec() != QDialog::Accepted)
        return;
    const QString restartBefore = PaneroSettings::restartSignature();
    const QString selectionBefore = PaneroSettings::mouseSelection();
    welcome.save();
    PaneroSettings::applyLive(PaneroSettings::restartSignature() != restartBefore);
    if (PaneroSettings::mouseSelection() != selectionBefore)
        PaneroSettings::recreatePanels();
    if (PaneroSettings::restartSignature() != restartBefore)
        PaneroSettings::askRestart(parent);
    afterStart(parent); // Add Cloud… when asked for
}

namespace
{
QLabel *stepHeading(const QString &text, QWidget *parent)
{
    auto *heading = new QLabel(text, parent);
    QFont font = heading->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.6);
    heading->setFont(font);
    return heading;
}

QLabel *rowLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont bold = label->font();
    bold.setBold(true);
    label->setFont(bold);
    return label;
}

QVBoxLayout *stepLayout(QWidget *page)
{
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    return layout;
}
} // namespace

PaneroFirstStart::PaneroFirstStart(QWidget *parent, bool offerKrusaderImport)
    : QDialog(parent)
    , m_fromHelp(parent != nullptr)
{
    setWindowTitle(i18n("Welcome to Panero"));
    setObjectName(QStringLiteral("PaneroFirstStart"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 18);
    layout->setSpacing(12);

    m_stepLabel = hint(QString(), this);
    layout->addWidget(m_stepLabel);
    m_pages = new QStackedWidget(this);
    layout->addWidget(m_pages, 1);

    addStep(WorkingStep, createWorkingStep(offerKrusaderImport));
    addStep(LookStep, createLookStep());
    addStep(FoldersStep, createFoldersStep());
#ifndef Q_OS_WIN
    addStep(CloudStep, createCloudStep());
    addStep(OpenWithStep, createOpenWithStep());
#endif
    addStep(ReadyStep, createReadyStep());

    auto *buttons = new QHBoxLayout;
    m_later = new QPushButton(m_fromHelp ? i18n("Cancel") : i18n("Set Up &Later"), this);
    m_later->setToolTip(m_fromHelp ? QString() : i18n("Start Panero with the default settings for the steps not done yet"));
    connect(m_later, &QPushButton::clicked, this, [this]() {
        trace(QStringLiteral("later step=%1").arg(m_pages->currentIndex() + 1));
        if (m_fromHelp)
            reject();
        else
            accept(); // the steps confirmed so far are saved, the rest keeps the defaults
    });
    buttons->addWidget(m_later);
    buttons->addStretch(1);
    m_back = new QPushButton(i18n("&Back"), this);
    connect(m_back, &QPushButton::clicked, this, [this]() { goTo(m_pages->currentIndex() - 1); });
    buttons->addWidget(m_back);
    m_skip = new QPushButton(i18n("&Skip This Step"), this);
    m_skip->setToolTip(i18n("Keep the defaults of this step"));
    connect(m_skip, &QPushButton::clicked, this, &PaneroFirstStart::skip);
    buttons->addWidget(m_skip);
    m_next = new QPushButton(i18n("Next"), this);
    m_next->setDefault(true);
    m_next->setAutoDefault(true);
    connect(m_next, &QPushButton::clicked, this, &PaneroFirstStart::next);
    buttons->addWidget(m_next);
    // the pop-ups' look: the step's verb is the accent button (found on the owner page's pictures)
    PaneroPopup::styleButton(m_later, PaneroPopup::Secondary);
    PaneroPopup::styleButton(m_back, PaneroPopup::Secondary);
    PaneroPopup::styleButton(m_skip, PaneroPopup::Secondary);
    PaneroPopup::styleButton(m_next, PaneroPopup::Primary);
    layout->addLayout(buttons);

    connect(m_cards, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this, &PaneroFirstStart::updateState);
    goTo(0);
    setMinimumWidth(780);
}

void PaneroFirstStart::addStep(Step step, QWidget *page)
{
    m_steps << step;
    m_pages->addWidget(page);
}

QWidget *PaneroFirstStart::createWorkingStep(bool offerKrusaderImport)
{
    auto *page = new QWidget(this);
    auto *layout = stepLayout(page);
    layout->addWidget(stepHeading(i18n("Welcome to Panero"), page));
    layout->addWidget(hint(i18n("How do you want to work? You can change this at any time in Quick Settings (the gear button)."), page));

    // ---- the three ways of working (D-045 B08); nothing preselected for a new user (B09)
    auto *cards = new QHBoxLayout;
    cards->setSpacing(12);
    m_cards = new QButtonGroup(this);
    m_cards->setExclusive(true);
    const struct {
        PaneroChoiceCard::Kind kind;
        QString title;
        QString text;
    } choices[] = {
        {PaneroChoiceCard::TwoPanels, i18n("Two panels"),
         i18n("Click selects a file. Right-click opens the menu. F5 copies to the other side.")},
        {PaneroChoiceCard::Commander, i18n("Two panels, commander"),
         i18n("Right-click marks files; hold it for the menu. Like Total Commander.")},
        {PaneroChoiceCard::OnePanel, i18n("One panel"),
         i18n("Like Files or Explorer. Copy, Cut and Paste on the bottom bar.")},
    };
    for (const auto &c : choices) {
        auto *card = new PaneroChoiceCard(c.kind, c.title, c.text, page);
        m_cards->addButton(card, int(c.kind));
        cards->addWidget(card);
    }
    layout->addLayout(cards);
    if (m_fromHelp) {
        // from Help: show the current way of working
        const bool onePanel = PaneroOnePanel::saved();
        const bool classic = PaneroSettings::mouseSelection() == ClassicMouse;
        const int current = onePanel ? PaneroChoiceCard::OnePanel
                                     : (classic ? PaneroChoiceCard::TwoPanels : PaneroChoiceCard::Commander);
        // one panel with commander marking (D-047, chosen in Quick Settings) keeps its marking here
        m_keepCommanderMarking = onePanel && !classic;
        if (QAbstractButton *b = m_cards->button(current))
            b->setChecked(true);
    }

    // ---- Krusader settings (D-045 B08: a checkbox here instead of a message box before)
    if (offerKrusaderImport) {
        m_import = new QCheckBox(i18n("Copy my Krusader settings, bookmarks and user actions "
                                      "(Krusader's own files are not changed)"),
                                 page);
        layout->addWidget(m_import);
        connect(m_import, &QCheckBox::toggled, this, &PaneroFirstStart::updateState);
    }
    layout->addStretch(1);
    return page;
}

QWidget *PaneroFirstStart::createLookStep()
{
    auto *page = new QWidget(this);
    auto *layout = stepLayout(page);
    layout->addWidget(stepHeading(i18n("How Panero looks"), page));
    layout->addWidget(hint(i18n("Settings › Appearance has more: fonts, colors, folder colors."), page));
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);

    auto *themeRow = new QHBoxLayout;
    themeRow->setSpacing(16);
    m_theme = new QButtonGroup(this);
    const QPair<int, QString> themes[] = {{0, i18n("System")}, {1, i18n("Light")}, {2, i18n("Dark")}};
    for (const auto &t : themes) {
        auto *radio = new QRadioButton(t.second, page);
        radio->setChecked(PaneroSettings::theme() == t.first);
        m_theme->addButton(radio, t.first);
        themeRow->addWidget(radio);
    }
    themeRow->addStretch(1);
    form->addRow(rowLabel(i18n("Appearance:"), page), themeRow);

    m_paneroStyle = new QCheckBox(i18n("Panero look"), page);
    m_paneroStyle->setChecked(PaneroSettings::paneroStyle());
    m_paneroStyle->setToolTip(i18n("Panero's colors and controls. Off: your desktop's style."));
    form->addRow(QString(), m_paneroStyle);

    auto *iconTheme = new QComboBox(page);
    if (PaneroSettings::fillIconThemeCombo(iconTheme)) {
        m_iconTheme = iconTheme;
        m_iconTheme->setCurrentIndex(qMax(0, m_iconTheme->findData(PaneroSettings::iconTheme())));
        form->addRow(rowLabel(i18n("File icons:"), page), m_iconTheme);
    } else {
        delete iconTheme;
    }

    auto *densityRow = new QHBoxLayout;
    densityRow->setSpacing(16);
    m_density = new QButtonGroup(this);
    const int density = PaneroSettings::densityIndex(PaneroSettings::rowHeight(), PaneroSettings::iconSize());
    const QString sizes[] = {i18n("Compact"), i18n("Comfortable"), i18n("Spacious")};
    for (int i = 0; i < 3; ++i) {
        auto *radio = new QRadioButton(sizes[i], page);
        radio->setChecked(density == i);
        m_density->addButton(radio, i);
        densityRow->addWidget(radio);
    }
    densityRow->addStretch(1);
    form->addRow(rowLabel(i18n("List rows:"), page), densityRow);

    m_driveButtons = new QCheckBox(i18n("Drive buttons above each panel (as in Total Commander)"), page);
    m_driveButtons->setChecked(PaneroSettings::showDriveButtons());
    form->addRow(QString(), m_driveButtons);
    layout->addLayout(form);
    layout->addStretch(1);
    return page;
}

QWidget *PaneroFirstStart::createFoldersStep()
{
    auto *page = new QWidget(this);
    auto *layout = stepLayout(page);
    layout->addWidget(stepHeading(i18n("Your folders"), page));
    if (m_fromHelp) {
        layout->addWidget(hint(i18n("The sidebar's Pinned section keeps the folders you use most: pin one from a folder's "
                                    "right-click menu, unpin it from the sidebar's."),
                               page));
    } else {
        layout->addWidget(hint(i18n("The sidebar's Pinned section starts with these folders. Pin more from a folder's "
                                    "right-click menu."),
                               page));
        auto *pins = new QGridLayout;
        pins->setHorizontalSpacing(24);
        const QList<QPair<QUrl, QString>> defaults = PaneroNavigationDock::defaultPins();
        for (int i = 0; i < defaults.size(); ++i) {
            auto *box = new QCheckBox(defaults.at(i).second, page);
            box->setChecked(true);
            box->setToolTip(QDir::toNativeSeparators(defaults.at(i).first.toLocalFile()));
            pins->addWidget(box, i / 3, i % 3);
            m_pins << qMakePair(defaults.at(i).first, box);
        }
        layout->addLayout(pins);
    }
    m_recent = new QCheckBox(i18n("Recent folders and files in the sidebar"), page);
    m_recent->setChecked(PaneroSettings::showRecent());
    layout->addWidget(m_recent);
    m_hidden = new QCheckBox(i18n("Show hidden files (their names start with a dot)"), page);
#ifdef Q_OS_WIN
    m_hidden->setText(i18n("Show hidden files"));
#endif
    m_hidden->setChecked(PaneroSettings::showHidden());
    m_hidden->setToolTip(i18n("Alt+. shows or hides them at any time"));
    layout->addWidget(m_hidden);
    layout->addStretch(1);
    return page;
}

QWidget *PaneroFirstStart::createCloudStep()
{
    auto *page = new QWidget(this);
    auto *layout = stepLayout(page);
    layout->addWidget(stepHeading(i18n("Cloud drives"), page));
    layout->addWidget(hint(i18n("Panero opens OneDrive, Google Drive, Dropbox and other cloud drives as folders in the sidebar. "
                                "A cloud file is read only when you open it, and nothing is kept on this computer unless "
                                "you make it available offline."),
                           page));
    m_cloud = new QCheckBox(i18n("Cloud section in the sidebar (Google Drive, OneDrive, Dropbox, servers)"), page);
    m_cloud->setChecked(PaneroSettings::showCloud());
    layout->addWidget(m_cloud);
    m_connectCloud = new QCheckBox(m_fromHelp ? i18n("Connect a cloud drive now") : i18n("Connect a cloud drive when Panero opens"), page);
    m_connectCloud->setToolTip(i18n("Later: the + in the sidebar's Cloud section"));
    layout->addWidget(m_connectCloud);
    connect(m_cloud, &QCheckBox::toggled, m_connectCloud, [this](bool on) {
        m_connectCloud->setEnabled(on);
        if (!on)
            m_connectCloud->setChecked(false);
    });
    m_connectCloud->setEnabled(m_cloud->isChecked());
    layout->addStretch(1);
    return page;
}

QWidget *PaneroFirstStart::createOpenWithStep()
{
    auto *page = new QWidget(this);
    auto *layout = stepLayout(page);
    layout->addWidget(stepHeading(i18n("Open with Panero"), page));
    // Panero's tools open their files from the first start (D-063, D-064): their boxes
    // are on then; folders stay with the desktop's file manager until turned on
    layout->addWidget(hint(i18n("Choose what other applications open in Panero. Settings › Desktop Integration changes it again later."),
                           page));
#ifndef Q_OS_WIN
    m_fileManager = new QCheckBox(i18n("Open folders from other applications in Panero"), page);
    m_fileManager->setChecked(PaneroDefaultFileManager::isEnabled());
    const QString other = PaneroDefaultFileManager::otherFileManagerName();
    if (!other.isEmpty())
        m_fileManager->setToolTip(i18n("Instead of %1", other));
    layout->addWidget(m_fileManager);
    for (const PaneroDefaultPrograms::Program &program : PaneroDefaultPrograms::programs()) {
        auto *box = new QCheckBox(program.text, page);
        box->setChecked(PaneroDefaultPrograms::isEnabled(program.id) || PaneroDefaultPrograms::madeDefaultAtFirstStart(program.id));
        const QString instead = PaneroDefaultPrograms::otherProgramName(program.id);
        if (!instead.isEmpty())
            box->setToolTip(i18n("Instead of %1", instead));
        layout->addWidget(box);
        m_programs << qMakePair(program.id, box);
    }
#endif
    layout->addStretch(1);
    return page;
}

QWidget *PaneroFirstStart::createReadyStep()
{
    auto *page = new QWidget(this);
    auto *layout = stepLayout(page);
    layout->addWidget(stepHeading(m_fromHelp ? i18n("Ready") : i18n("Panero is ready"), page));
    layout->addWidget(hint(i18n("Three keys to start with:"), page));
    m_keys = new QLabel(page);
    m_keys->setTextFormat(Qt::RichText);
    layout->addWidget(m_keys);
    auto *more = new QLabel(QStringLiteral("%1<br><a href=\"guide\">%2</a>")
                                .arg(i18n("F1 lists every shortcut; Quick Settings (the gear button) changes the way of working.").toHtmlEscaped(),
                                     i18n("Open the user guide").toHtmlEscaped()),
                            page);
    more->setTextFormat(Qt::RichText);
    more->setTextInteractionFlags(Qt::TextBrowserInteraction);
    connect(more, &QLabel::linkActivated, this, []() { PaneroGuide::open(); });
    layout->addWidget(more);
    layout->addStretch(1);
    return page;
}

void PaneroFirstStart::updateReadyKeys()
{
    if (!m_keys)
        return;
    const int kind = importKrusader() ? -1 : m_cards->checkedId();
    QStringList keys;
    if (kind == PaneroChoiceCard::Commander)
        keys << i18n("<b>Right-click</b> or <b>Insert</b> marks a file");
    else if (kind == PaneroChoiceCard::OnePanel)
        keys << i18n("<b>Ctrl+C</b> and <b>Ctrl+V</b> copy and paste");
    if (kind != PaneroChoiceCard::OnePanel)
        keys << i18n("<b>F5</b> copies to the other panel");
    keys << i18n("<b>Ctrl+Q</b> shows the file under the cursor (Quick View)");
    keys << i18n("<b>Ctrl+F</b> finds files in this folder and its subfolders");
    while (keys.size() > 3)
        keys.removeAt(keys.size() - 2); // three: the way of working's, Quick View, Find
    m_keys->setText(QStringLiteral("<ul style=\"margin-left: -20px\"><li>%1</li></ul>").arg(keys.join(QStringLiteral("</li><li>"))));
}

void PaneroFirstStart::goTo(int index)
{
    if (index < 0 || index >= m_pages->count())
        return;
    m_pages->setCurrentIndex(index);
    const bool last = index == m_pages->count() - 1;
    m_stepLabel->setText(i18n("Step %1 of %2", index + 1, m_pages->count()));
    m_back->setVisible(index > 0);
    m_skip->setVisible(!last);
    m_later->setVisible(m_fromHelp || !last);
    m_next->setText(last ? (m_fromHelp ? i18n("Apply") : i18n("Start Panero")) : i18n("Next"));
    if (last)
        updateReadyKeys();
    updateState();
    // the first control of the step has the focus (not its heading); Enter is Next
    QWidget *page = m_pages->currentWidget();
    for (QWidget *w = page->nextInFocusChain(); w && w != page && page->isAncestorOf(w); w = w->nextInFocusChain()) {
        if ((w->focusPolicy() & Qt::TabFocus) && w->isVisibleTo(page) && w->isEnabled()) {
            w->setFocus(Qt::TabFocusReason);
            break;
        }
    }
    if (index == 0 && m_cards->buttons().size() > 0 && !m_cards->checkedButton())
        m_cards->buttons().first()->setFocus();
    trace(QStringLiteral("step %1 of %2").arg(index + 1).arg(m_pages->count()));
    if (m_steps.value(index) == OpenWithStep)
        trace(QStringLiteral("open with %1").arg(openWithState()));
}

QString PaneroFirstStart::openWithState() const
{
    QString state = QStringLiteral("folders=%1").arg(m_fileManager && m_fileManager->isChecked() ? 1 : 0);
    for (const auto &program : m_programs)
        state += QStringLiteral(" %1=%2").arg(program.first).arg(program.second->isChecked() ? 1 : 0);
    return state;
}

void PaneroFirstStart::next()
{
    const int index = m_pages->currentIndex();
    if (index == m_pages->count() - 1) {
        accept();
        return;
    }
    m_confirmed.insert(m_steps.at(index));
    goTo(index + 1);
}

void PaneroFirstStart::skip()
{
    const int index = m_pages->currentIndex();
    m_confirmed.remove(m_steps.at(index));
    trace(QStringLiteral("skipped step=%1").arg(index + 1));
    goTo(index + 1);
}

bool PaneroFirstStart::importKrusader() const
{
    return m_import && m_import->isChecked();
}

void PaneroFirstStart::updateState()
{
    const bool importing = importKrusader();
    for (QAbstractButton *card : m_cards->buttons())
        card->setEnabled(!importing);
    // the first step's Next needs a way of working, unless the Krusader settings bring theirs (Skip keeps the default)
    const bool working = m_pages->currentIndex() == 0;
    m_next->setEnabled(!working || importing || m_cards->checkedButton());
    m_next->setToolTip(m_next->isEnabled() ? QString() : i18n("Choose how you want to work first, or Skip This Step"));
}

void PaneroFirstStart::save()
{
    trace(QStringLiteral("saved steps=%1").arg([this]() {
        QStringList done;
        for (int i = 0; i < m_steps.size(); ++i) {
            if (m_confirmed.contains(m_steps.at(i)))
                done << QString::number(i + 1);
        }
        return done.isEmpty() ? QStringLiteral("none") : done.join(QLatin1Char(','));
    }()));
    if (m_confirmed.contains(WorkingStep) && !importKrusader()) {
        const int kind = m_cards->checkedId();
        if (kind >= 0) {
            const bool commander = kind == PaneroChoiceCard::Commander || (kind == PaneroChoiceCard::OnePanel && m_keepCommanderMarking);
            PaneroSettings::setMouseSelection(commander ? CommanderMouse : ClassicMouse);
            PaneroOnePanel::apply(kind == PaneroChoiceCard::OnePanel); // the running window too (Help menu)
        }
    } else if (!m_fromHelp && !importKrusader()) {
        // Q6 of the owner's test of 0.11.0~dev.1: the first step skipped (Skip, Set Up
        // Later) gives "Two panels" (a click selects, right-click opens the menu), what
        // most people know; commander marking is a choice in step 1
        PaneroSettings::setMouseSelection(ClassicMouse);
    }
    if (m_confirmed.contains(LookStep)) {
        PaneroSettings::setTheme(m_theme->checkedId());
        PaneroSettings::setPaneroStyle(m_paneroStyle->isChecked());
        if (m_iconTheme)
            PaneroSettings::setIconTheme(m_iconTheme->currentData().toString());
        int rowHeight = 0;
        int iconSize = 0;
        if (PaneroSettings::densityValues(m_density->checkedId(), &rowHeight, &iconSize))
            PaneroSettings::setRowHeightAndIconSize(rowHeight, iconSize);
        PaneroSettings::setShowDriveButtons(m_driveButtons->isChecked());
    }
    if (m_confirmed.contains(FoldersStep)) {
        QStringList leftOut;
        for (const auto &pin : qAsConst(m_pins)) {
            if (!pin.second->isChecked())
                leftOut << pin.first.toString();
        }
        if (!leftOut.isEmpty())
            KConfigGroup(krConfig, "Panero Pins").writeEntry("Left Out Defaults", leftOut);
        PaneroRecent::setShown(m_recent->isChecked());
        if (m_fromHelp)
            PaneroSettings::applyShowHidden(m_hidden->isChecked());
        else
            KConfigGroup(krConfig, "Look&Feel").writeEntry("Show Hidden", m_hidden->isChecked()); // read when the window is made
    }
#ifndef Q_OS_WIN
    if (m_confirmed.contains(CloudStep) && m_cloud) {
        PaneroSettings::setShowCloud(m_cloud->isChecked());
        if (m_connectCloud->isChecked())
            KConfigGroup(krConfig, "Panero").writeEntry("Connect Cloud After Start", true);
    }
    if (m_confirmed.contains(OpenWithStep)) {
        trace(QStringLiteral("open with saved %1").arg(openWithState()));
        QStringList errors;
        if (m_fileManager && m_fileManager->isChecked() != PaneroDefaultFileManager::isEnabled()) {
            const QString error = PaneroDefaultFileManager::setEnabled(m_fileManager->isChecked());
            if (!error.isEmpty())
                errors << error;
        }
        for (const auto &program : qAsConst(m_programs)) {
            // unchanged: recorded as the user's answer, so the first start's defaults
            // (makeToolsDefaultOnce) do not turn on a box left off here
            if (program.second->isChecked() == PaneroDefaultPrograms::isEnabled(program.first)) {
                PaneroDefaultPrograms::keep(program.first);
                continue;
            }
            const QString error = PaneroDefaultPrograms::setEnabled(program.first, program.second->isChecked());
            if (!error.isEmpty())
                errors << error;
        }
        if (!errors.isEmpty())
            PaneroMessage::error(m_fromHelp ? parentWidget() : nullptr, errors.join(QLatin1Char('\n')));
    }
#endif
    krConfig->sync();
}

void PaneroFirstStart::trace(const QString &message) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: first start %s\n", qPrintable(message));
        fflush(stderr);
    }
}
