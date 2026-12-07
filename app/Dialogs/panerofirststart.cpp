/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofirststart.h"

#include "panerosettings.h"
#include "../Panel/paneroappearance.h"
#include "../krglobal.h"
#include "../paneroimport.h"
#include "../paneroonepanel.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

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
            // Krusader's settings decide the way of working; the chosen appearance stays
            const int theme = welcome.m_theme->checkedId();
            if (PaneroImport::importFromWelcomePage(nullptr)) {
                krConfig = KSharedConfig::openConfig().data();
                PaneroSettings::setTheme(theme);
            }
        } else {
            welcome.save();
        }
        krConfig->sync();
        PaneroAppearance::instance()->apply(); // the main window is created with the new look
    }
    KConfigGroup panero(krConfig, "Panero");
    panero.writeEntry("First Start Assistant Shown", true);
    panero.writeEntry("Krusader Import Offered", true);
    krConfig->sync();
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
}

PaneroFirstStart::PaneroFirstStart(QWidget *parent, bool offerKrusaderImport)
    : QDialog(parent)
{
    setWindowTitle(i18n("Welcome to Panero"));
    setObjectName(QStringLiteral("PaneroFirstStart"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 18);
    layout->setSpacing(12);

    auto *heading = new QLabel(i18n("Welcome to Panero"), this);
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    headingFont.setPointSizeF(headingFont.pointSizeF() * 1.6);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    layout->addWidget(hint(i18n("How do you want to work? You can change this at any time in Quick Settings (the gear button)."),
                           this));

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
        auto *card = new PaneroChoiceCard(c.kind, c.title, c.text, this);
        m_cards->addButton(card, int(c.kind));
        cards->addWidget(card);
    }
    layout->addLayout(cards);
    if (parent) {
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

    // ---- appearance
    auto *themeRow = new QHBoxLayout;
    themeRow->setSpacing(16);
    auto *themeLabel = new QLabel(i18n("Appearance:"), this);
    QFont bold = themeLabel->font();
    bold.setBold(true);
    themeLabel->setFont(bold);
    themeRow->addWidget(themeLabel);
    m_theme = new QButtonGroup(this);
    const QPair<int, QString> themes[] = {{0, i18n("System")}, {1, i18n("Light")}, {2, i18n("Dark")}};
    for (const auto &t : themes) {
        auto *radio = new QRadioButton(t.second, this);
        radio->setChecked(PaneroSettings::theme() == t.first);
        m_theme->addButton(radio, t.first);
        themeRow->addWidget(radio);
    }
    themeRow->addStretch(1);
    layout->addLayout(themeRow);

    // ---- Krusader settings (D-045 B08: a checkbox here instead of a message box before)
    if (offerKrusaderImport) {
        m_import = new QCheckBox(i18n("Copy my Krusader settings, bookmarks and user actions "
                                      "(Krusader's own files are not changed)"),
                                 this);
        layout->addWidget(m_import);
        connect(m_import, &QCheckBox::toggled, this, &PaneroFirstStart::updateState);
    }

    // ---- more options (the former pages: look, icons, drives, cloud)
    m_more = new QWidget(this);
    auto *more = new QFormLayout(m_more);
    more->setContentsMargins(0, 0, 0, 0);
    m_paneroStyle = new QCheckBox(i18n("Panero look"), m_more);
    m_paneroStyle->setChecked(PaneroSettings::paneroStyle());
    m_paneroStyle->setToolTip(i18n("Panero's colors and controls. Off: your desktop's style."));
    more->addRow(QString(), m_paneroStyle);
    auto *iconTheme = new QComboBox(m_more);
    if (PaneroSettings::fillIconThemeCombo(iconTheme)) {
        m_iconTheme = iconTheme;
        m_iconTheme->setCurrentIndex(qMax(0, m_iconTheme->findData(PaneroSettings::iconTheme())));
        more->addRow(i18n("File icons:"), m_iconTheme);
    } else {
        delete iconTheme;
    }
    m_driveButtons = new QCheckBox(i18n("Drive buttons above each panel (as in Total Commander)"), m_more);
    m_driveButtons->setChecked(PaneroSettings::showDriveButtons());
    more->addRow(QString(), m_driveButtons);
    m_cloud = new QCheckBox(i18n("Cloud section in the sidebar (Google Drive, OneDrive, Dropbox, servers)"), m_more);
    m_cloud->setChecked(PaneroSettings::showCloud());
    more->addRow(QString(), m_cloud);
    m_more->hide();
    layout->addWidget(m_more);

    layout->addStretch(1);
    auto *buttons = new QHBoxLayout;
    m_moreButton = new QPushButton(i18n("More Options…"), this);
    m_moreButton->setCheckable(true);
    connect(m_moreButton, &QPushButton::toggled, this, [this](bool on) {
        m_more->setVisible(on);
        m_moreButton->setText(on ? i18n("Fewer Options") : i18n("More Options…"));
        adjustSize();
    });
    buttons->addWidget(m_moreButton);
    buttons->addStretch(1);
    if (parent) {
        auto *cancel = new QPushButton(i18n("Cancel"), this);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        buttons->addWidget(cancel);
    }
    m_start = new QPushButton(parent ? i18n("Apply") : i18n("Start Panero"), this);
    m_start->setDefault(true);
    connect(m_start, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(m_start);
    layout->addLayout(buttons);

    connect(m_cards, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this, &PaneroFirstStart::updateState);
    updateState();
    setMinimumWidth(780);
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
    m_moreButton->setEnabled(!importing);
    // Start needs a way of working, unless the Krusader settings bring theirs
    m_start->setEnabled(importing || m_cards->checkedButton());
    m_start->setToolTip(m_start->isEnabled() ? QString() : i18n("Choose how you want to work first"));
}

void PaneroFirstStart::save()
{
    PaneroSettings::setTheme(m_theme->checkedId());
    PaneroSettings::setPaneroStyle(m_paneroStyle->isChecked());
    if (m_iconTheme)
        PaneroSettings::setIconTheme(m_iconTheme->currentData().toString());
    PaneroSettings::setShowDriveButtons(m_driveButtons->isChecked());
    PaneroSettings::setShowCloud(m_cloud->isChecked());
    const int kind = m_cards->checkedId();
    if (kind >= 0) {
        const bool commander = kind == PaneroChoiceCard::Commander || (kind == PaneroChoiceCard::OnePanel && m_keepCommanderMarking);
        PaneroSettings::setMouseSelection(commander ? CommanderMouse : ClassicMouse);
        PaneroOnePanel::apply(kind == PaneroChoiceCard::OnePanel); // the running window too (Help menu)
    }
    krConfig->sync();
}
