/*
    SPDX-FileCopyrightText: 2010 Jan Lepper <dehtris@yahoo.de>
    SPDX-FileCopyrightText: 2010-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krsearchbar.h"

#include "panerocloudscope.h"
#include "panerofindsession.h"
#include "PanelView/krview.h"
#include "PanelView/krviewitem.h"
#include "../FileSystem/dirlisterinterface.h"
#include "../defaults.h"
#include "../krglobal.h"
#include "../icon.h"
#include "../ToolKit/paneromodebar.h"

#include <QActionGroup>
#include <QDate>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QStyle>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <cstdio>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>


namespace
{
// the chips' menus (Title Case: menu items); the first item is "any"
QStringList typeItems()
{
    return {i18n("Any Type"), i18n("Photos"), i18n("Documents"), i18n("Music"), i18n("Videos"), i18n("Archives")};
}
QStringList dateItems()
{
    return {i18n("Any Time"), i18n("Today"), i18n("This Week"), i18n("This Month"), i18n("This Year")};
}
QStringList sizeItems()
{
    return {i18n("Any Size"), i18n("Over 10 MB"), i18n("Over 100 MB"), i18n("Over 1 GB")};
}
int kindsFor(int type)
{
    static const int kinds[] = {PaneroSearch::AnyKind, PaneroSearch::Photos, PaneroSearch::Documents,
                                PaneroSearch::Music, PaneroSearch::Videos, PaneroSearch::Archives};
    return type > 0 && type < 6 ? kinds[type] : PaneroSearch::AnyKind;
}
QDateTime sinceFor(int date)
{
    const QDate today = QDate::currentDate();
    switch (date) {
    case 1:
        return QDateTime(today, QTime(0, 0));
    case 2: {
        const int firstDay = int(QLocale().firstDayOfWeek());
        return QDateTime(today.addDays(-((today.dayOfWeek() - firstDay + 7) % 7)), QTime(0, 0));
    }
    case 3:
        return QDateTime(QDate(today.year(), today.month(), 1), QTime(0, 0));
    case 4:
        return QDateTime(QDate(today.year(), 1, 1), QTime(0, 0));
    default:
        return QDateTime();
    }
}
/// A label that shortens its text with "…" instead of growing (the status of Find)
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        const QRect box = contentsRect();
        const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, box.width());
        style()->drawItemText(&painter, box, int(alignment()), palette(), isEnabled(), shown, foregroundRole());
    }
};

qint64 sizeFor(int size)
{
    static const qint64 sizes[] = {0, 10LL * 1024 * 1024, 100LL * 1024 * 1024, 1024LL * 1024 * 1024};
    return size > 0 && size < 4 ? sizes[size] : 0;
}
}

KrSearchBar::KrSearchBar(KrView *view, QWidget *parent)
    : QWidget(parent), _view(nullptr), _rightArrowEntersDirFlag(true)
{
    // close button
    auto *closeButton = new QToolButton(this);
    closeButton->setAutoRaise(true);
    closeButton->setIcon(Icon(QStringLiteral("dialog-close")));
    closeButton->setToolTip(i18n("Close the search bar"));
    connect(closeButton, &QToolButton::clicked, this, [this]() {
        if (_find)
            closeFind();
        else
            hideBar();
    });

    // combo box for changing search mode
    _modeBox = new QComboBox(this);
    _modeBox->addItems(QStringList() << i18n("Search") << i18n("Select") << i18n("Filter"));
    _modeBox->setToolTip(i18n("Change the search mode"));
    connect(_modeBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &KrSearchBar::onModeChange);

    _currentMode = static_cast<SearchMode>(_modeBox->currentIndex());

    // combo box for entering search string
    _textBox = new KComboBox(this);
    _textBox->setEditable(true);
    _modeBox->setToolTip(i18n("Enter or select search string"));
    QStringList savedSearches = KConfigGroup(krConfig, "Private")
                      .readEntry("Predefined Selections", QStringList());
    if (savedSearches.count() > 0)
        _textBox->addItems(savedSearches);
    _textBox->setCurrentText("");
    _textBox->setSizePolicy(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred));
    connect(_textBox, &KComboBox::currentTextChanged, this, &KrSearchBar::onSearchChange);

    auto *saveSearchBtn = new QToolButton(this);
    _saveSearchBtn = saveSearchBtn;
    saveSearchBtn->setIcon(Icon("document-save"));
    saveSearchBtn->setFixedSize(20, 20);
    saveSearchBtn->setToolTip(i18n("Save the current search string"));
    connect(saveSearchBtn, &QToolButton::clicked, this, &KrSearchBar::saveSearchString);

    _openSelectDialogBtn = new QToolButton(this);
    _openSelectDialogBtn->setIcon(Icon("configure"));
    _openSelectDialogBtn->setFixedSize(20, 20);
    _openSelectDialogBtn->setToolTip(i18n("Open selection dialog"));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(2);
    auto *layout = new QHBoxLayout;
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(closeButton);
    layout->addWidget(_modeBox);
    layout->addWidget(_textBox);
    layout->addWidget(saveSearchBtn);
    layout->addWidget(_openSelectDialogBtn);
    outer->addLayout(layout);

    // Panero (FM-2): the Find state's toggles (beside the field), its second row and its search
    _session = new PaneroFindSession(this);
    _findRow = createFindRow(layout);
    _findRow->hide();
    outer->addWidget(_findRow);
    connect(_session, &PaneroFindSession::resultsChanged, this, [this]() { emit refreshRequested(_session->resultsUrl()); });
    connect(_session, &PaneroFindSession::statusChanged, this, &KrSearchBar::updateFindStatus);

    _textBox->installEventFilter(this);
    _textBox->lineEdit()->installEventFilter(this); // Find: its Tab (ShortcutOverride)

    setView(view);
}

void KrSearchBar::setView(KrView *view)
{
    if (_view) {
        _view->widget()->removeEventFilter(this);
        disconnect(_openSelectDialogBtn, &QToolButton::clicked, nullptr, nullptr);
    }

    _view = view;

    connect(_openSelectDialogBtn, &QToolButton::clicked, this, [this](){ _view->customSelection(true); });
    _view->widget()->installEventFilter(this);
}

void KrSearchBar::hideBarIfSearching()
{
    if (_currentMode == MODE_SEARCH && !_find) // Find stays while its results are used
        hideBar();
}

// #### public slots

void KrSearchBar::showBar(SearchMode mode)
{
    if (_find) { // Mark or Filter in the results: the search ends, its list stays
        _session->stop();
        setFindState(false);
    }
    int index = mode == MODE_DEFAULT ?
                    KConfigGroup(krConfig, "Look&Feel")
                        .readEntry("Default Search Mode", QString::number(KrSearchBar::MODE_SEARCH))
                        .toInt() :
                    mode;
    _modeBox->setCurrentIndex(index);

    show();
    _textBox->setFocus();
    _rightArrowEntersDirFlag = true;
}

void KrSearchBar::hideBar()
{
    if (_find) {
        _session->stop();
        setFindState(false);
    }
    resetSearch();
    if (_textBox->hasFocus())
        _view->widget()->setFocus();
    hide();
}

void KrSearchBar::resetSearch()
{
    _textBox->clearEditText();
    indicateMatch(true);
}

// #### protected slots

void KrSearchBar::onModeChange()
{
    if (_currentMode == MODE_FILTER) {
        _view->op()->filterSearch(QString(), true); // reset filter
    }
    _currentMode = static_cast<SearchMode>(_modeBox->currentIndex());

    onSearchChange();
}

void KrSearchBar::onSearchChange()
{
    const QString text = _textBox->currentText();

    switch(_currentMode) {
        case MODE_SEARCH: {
            const bool anyMatch = _view->op()->searchItem(text, caseSensitive());
            if (_find) { // no red field: the search has not run yet
                _hint.clear();
                updateFindStatus();
            } else {
                indicateMatch(anyMatch);
            }
            break;
        }
        case MODE_SELECT: {
            _view->unselectAll();
            if (!text.isEmpty()) {
                const bool anyMatch = _view->changeSelection(KrQuery(text, caseSensitive()), true);
                indicateMatch(anyMatch);
            }
            break;
        }
        case MODE_FILTER: {
            const bool anyMatch =_view->op()->filterSearch(text, caseSensitive());
            indicateMatch(anyMatch);
            break;
        }
        default:
            qWarning() << "unexpected search mode: " << _currentMode;
    }

    _textBox->setFocus();
}

void KrSearchBar::saveSearchString()
{
    KConfigGroup group(krConfig, "Private");
    QStringList lst = group.readEntry("Predefined Selections", QStringList());
    QString searchString = _textBox->currentText();
    if (lst.indexOf(searchString) != -1) {
        // already saved
        return;
    }

    lst.append(searchString);
    group.writeEntry("Predefined Selections", lst);

    _textBox->addItem(searchString);
    QToolTip::showText(QCursor::pos(), i18n("Saved search text to history"));
}

// #### protected

void KrSearchBar::keyPressEvent(QKeyEvent *event)
{
    const bool handled = handleKeyPressEvent(static_cast<QKeyEvent*>(event));
    if (handled) {
        return;
    }

    QWidget::keyPressEvent(event);
}

bool KrSearchBar::eventFilter(QObject *watched, QEvent *event)
{
    // Panero (FM-2): in Find, Tab and Shift+Tab move between the field and the chips
    // (elsewhere Tab is the window's shortcut that switches panels)
    if (event->type() == QEvent::ShortcutOverride && _find) {
        auto *ke = static_cast<QKeyEvent *>(event);
        auto *widget = qobject_cast<QWidget *>(watched);
        const bool tab = ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab;
        if (tab && widget && widget != _view->widget() && (widget == _textBox || isAncestorOf(widget))) {
            ke->accept();
            return true;
        }
        return false;
    }
    // only handle KeyPress events in this method
    if (event->type() != QEvent::KeyPress) {
        return false;
    }

    qDebug() << "key press event=" << event;

    auto *ke = static_cast<QKeyEvent *>(event);
    auto modifiers = ke->modifiers();

    if (watched == _view->widget()) {
        KConfigGroup grpSv(krConfig, "Look&Feel");
        const bool autoShow = grpSv.readEntry("New Style Quicksearch", _NewStyleQuicksearch);

        if (isHidden() && !autoShow) {
            return false;
        }

        if (!isHidden()) {
            // view widget has focus but search bar is open and may wants to steal key events
            const bool handled = handleKeyPressEvent(ke);
            if (handled) {
                return true;
            }
        }

        if (isHidden() ||
            // view can handle its own event if user does not want to remove text or...
            !((ke->key() == Qt::Key_Backspace && !_textBox->currentText().isEmpty()) ||
              // ...insert space in search bar (even if not focused)
              (ke->key() == Qt::Key_Space && _currentMode == KrSearchBar::MODE_SEARCH))) {
            const bool handled = _view->handleKeyEvent(ke);
            if (handled) {
                return true;
            }
        }

        if (ke->text().isEmpty() || (modifiers != Qt::NoModifier &&
                                     modifiers != Qt::ShiftModifier &&
                                     modifiers != Qt::KeypadModifier)) {
            return false;
        }

        // start searching if bar is hidden?
        if (isHidden()) {
            if (autoShow) {
                showBar();
            } else {
                return false;
            }
        }

        // bar is visible and gets the key input
        _textBox->setFocus();
        if (ke->key() == Qt::Key_Backspace) {
            _textBox->lineEdit()->backspace();
        } else {
            _textBox->setEditText(_textBox->currentText().append(ke->text()));
        }
        return true;
    } else if (watched == _textBox) {
        if (_find && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && (modifiers == Qt::NoModifier || modifiers == Qt::KeypadModifier)) {
            runFind();
            return true;
        }
        const bool handled = handleKeyPressEvent(ke);
        if (handled) {
             _view->widget()->setFocus();
            return true;
        }
        // allow the view to handle (most) key events from the text box
        if ((modifiers == Qt::NoModifier || modifiers == Qt::KeypadModifier) &&
            ke->key() != Qt::Key_Space &&
            ke->key() != Qt::Key_Backspace &&
            ke->key() != Qt::Key_Left &&
            ke->key() != Qt::Key_Right &&
            // these change the text (in the list Del moves files to the Trash, "`" goes home)
            ke->key() != Qt::Key_Delete &&
            ke->key() != Qt::Key_Insert &&
            ke->key() != Qt::Key_QuoteLeft &&
            // Find: Home and End stay in the field, Tab goes on to the chips
            !(_find && (ke->key() == Qt::Key_Home || ke->key() == Qt::Key_End || ke->key() == Qt::Key_Tab))) {
            const bool handled = _view->handleKeyEvent(ke);
            if (handled) {
                _view->widget()->setFocus();
                return true;
            }
        }
    }
    return false;
}

// #### private

bool KrSearchBar::handleKeyPressEvent(QKeyEvent *ke)
{
    auto modifiers = ke->modifiers();
    if (!(modifiers == Qt::NoModifier || modifiers == Qt::KeypadModifier)) {
        return false;
    }

    if (_find) {
        // Find: Esc closes; the other keys belong to the list (Enter opens, arrows move)
        if (ke->key() == Qt::Key_Escape) {
            closeFind();
            return true;
        }
        return false;
    }

    switch (ke->key()) {
    case Qt::Key_Escape: {
        hideBar();
        return true;
    }

    case Qt::Key_Enter:
    case Qt::Key_Return: {
        hideBarIfSearching();
        return false;
    }

    case Qt::Key_Up:
        return handleUpDownKeyPress(true);
    case Qt::Key_Down:
        return handleUpDownKeyPress(false);
    case Qt::Key_Left:
    case Qt::Key_Right:
        return handleLeftRightKeyPress(ke);
    case Qt::Key_Insert: {
        // select current item and jump to next search result
        KrViewItem * item = _view->getCurrentKrViewItem();
        if (item) {
            item->setSelected(!item->isSelected());
            _view->op()->searchItem(_textBox->currentText(), caseSensitive(), 1);
        }
        return true;
    }
    case Qt::Key_Home: {
        // jump to first search result
        KrViewItem * item = _view->getLast();
        if (item) {
            _view->setCurrentKrViewItem(_view->getLast());
            _view->op()->searchItem(_textBox->currentText(), caseSensitive(), 1);
        }
        return true;
    }
    case Qt::Key_End: {
        // jump to last search result
        KrViewItem * item = _view->getFirst();
        if (item) {
            _view->setCurrentKrViewItem(_view->getFirst());
            _view->op()->searchItem(_textBox->currentText(), caseSensitive(), -1);
        }
        return true;
    }
    }
    return false;
}

bool KrSearchBar::handleUpDownKeyPress(bool up)
{
    if (_currentMode != MODE_SEARCH) {
        return false;
    }

    const bool updownCancel = KConfigGroup(krConfig, "Look&Feel")
                        .readEntry("Up/Down Cancels Quicksearch", false);
    if (updownCancel) {
        hideBar();
        return false;
    }

    const bool anyMatch = _view->op()->searchItem(_textBox->currentText(), caseSensitive(), up ? -1 : 1);
    indicateMatch(anyMatch);
    return true;
}

bool KrSearchBar::handleLeftRightKeyPress(QKeyEvent *ke)
{
    const bool useQuickDirectoryNavigation = KConfigGroup(krConfig, "Look&Feel")
        .readEntry("Navigation with Right Arrow Quicksearch", true);
    if (!useQuickDirectoryNavigation)
        return false;

    const bool isRight = ke->key() == Qt::Key_Right;

    if (isRight && _rightArrowEntersDirFlag) {
        // in case the Right Arrow has been pressed when cursor is in the end of the line
        if (_textBox->cursorPosition() == _textBox->currentText().length())
            // we let the view enter the directory if it's selected
            return _view->handleKeyEvent(ke);
    } else {
        _rightArrowEntersDirFlag = false;
    }

    return false;
}

void KrSearchBar::indicateMatch(bool anyMatch)
{
    KConfigGroup gc(krConfig, "Colors");
    QPalette p = QGuiApplication::palette();
    QString foreground, background;
    if (anyMatch) {
        foreground = "Quicksearch Match Foreground";
        background = "Quicksearch Match Background";
    } else {
        foreground = "Quicksearch Non-match Foreground";
        background = "Quicksearch Non-match Background";
    }

    QColor fore = Qt::black;
    QString foreSetting = gc.readEntry(foreground, QString());
    if (foreSetting == "KDE default") {
        fore = p.color(QPalette::Active, QPalette::Text);
    } else if (!foreSetting.isEmpty()) {
        fore = gc.readEntry(foreground, fore);
    }

    QColor back = anyMatch ? QColor(192, 255, 192) : QColor(255, 192, 192);
    QString backSetting = gc.readEntry(background, QString());
    if (backSetting == "KDE default") {
        back = p.color(QPalette::Active, QPalette::Base);
    } else if (!backSetting.isEmpty()) {
        back = gc.readEntry(background, back);
    }

    QPalette pal = palette();
    pal.setColor(QPalette::Base, back);
    pal.setColor(QPalette::Text, fore);
    _textBox->lineEdit()->setPalette(pal);
}

bool KrSearchBar::caseSensitive()
{
    KConfigGroup grpSvr(krConfig, "Look&Feel");
    return grpSvr.readEntry("Case Sensitive Quicksearch", _CaseSensitiveQuicksearch);
}

// #### Panero (FM-2): the Find state

QWidget *KrSearchBar::createFindRow(QHBoxLayout *top)
{
    auto *row = new QWidget(this);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    const KConfigGroup group(krConfig, "Panero Search");

    _subfoldersChip = new PaneroChip(i18n("Subfolders"), this);
    _subfoldersChip->setToolTip(i18n("Search the subfolders too"));
    _subfoldersChip->setChecked(group.readEntry("Subfolders", true));
    connect(_subfoldersChip, &QToolButton::toggled, this, [this](bool on) {
        KConfigGroup(krConfig, "Panero Search").writeEntry("Subfolders", on);
        traceFind(QStringLiteral("subfolders=%1").arg(on ? 1 : 0));
        findOptionsChanged();
    });
    _insideChip = new PaneroChip(i18n("Inside Documents"), this);
    _insideChip->setToolTip(i18n("Find the words in the text of documents too: text, PDF and office files"));
    _insideChip->setChecked(group.readEntry("Inside Documents", false));
    connect(_insideChip, &QToolButton::toggled, this, [this](bool on) {
        KConfigGroup(krConfig, "Panero Search").writeEntry("Inside Documents", on);
        traceFind(QStringLiteral("inside=%1").arg(on ? 1 : 0));
        findOptionsChanged();
    });

    _typeChip = new PaneroChip(QString(), row);
    _typeChip->setToolTip(i18n("Only files of one type"));
    connect(_typeChip, &QToolButton::clicked, this, [this]() { chooseFromChip(_typeChip, typeItems(), &_type, QStringLiteral("type")); });
    _dateChip = new PaneroChip(QString(), row);
    _dateChip->setToolTip(i18n("Only files changed since then"));
    connect(_dateChip, &QToolButton::clicked, this, [this]() { chooseFromChip(_dateChip, dateItems(), &_date, QStringLiteral("date")); });
    _sizeChip = new PaneroChip(QString(), row);
    _sizeChip->setToolTip(i18n("Only files of at least this size"));
    connect(_sizeChip, &QToolButton::clicked, this, [this]() { chooseFromChip(_sizeChip, sizeItems(), &_size, QStringLiteral("size")); });
    updateChips();

    _findStatus = new ElidedLabel(row);
    _findStatus->setTextFormat(Qt::PlainText);
    _findStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // never widens the panel
    _findStatus->setMinimumWidth(40);
    _stopButton = new QToolButton(row);
    _stopButton->setAutoRaise(true);
    _stopButton->setIcon(Icon(QStringLiteral("process-stop")));
    _stopButton->setText(i18n("Stop"));
    _stopButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    _stopButton->setToolTip(i18n("Stop the search; what was found stays"));
    _stopButton->hide();
    connect(_stopButton, &QToolButton::clicked, this, [this]() {
        traceFind(QStringLiteral("stop"));
        _session->stop();
    });

    top->addWidget(_subfoldersChip);
    top->addWidget(_insideChip);
    _subfoldersChip->hide();
    _insideChip->hide();
    layout->addWidget(_typeChip);
    layout->addWidget(_dateChip);
    layout->addWidget(_sizeChip);
    layout->addSpacing(8);
    layout->addWidget(_findStatus, 1);
    layout->addWidget(_stopButton);
    for (QWidget *w : {static_cast<QWidget *>(_subfoldersChip), static_cast<QWidget *>(_insideChip), static_cast<QWidget *>(_typeChip),
                       static_cast<QWidget *>(_dateChip), static_cast<QWidget *>(_sizeChip), static_cast<QWidget *>(_stopButton)})
        w->installEventFilter(this); // Tab stays in the bar
    return row;
}

void KrSearchBar::showFind()
{
    if (!_find) {
        setFindState(true);
        _modeBox->setCurrentIndex(MODE_SEARCH);
    }
    updateChips();
    updateFindStatus();
    show();
    _textBox->setFocus();
    _textBox->lineEdit()->selectAll();
    traceFind(QStringLiteral("opened folder=%1").arg(folderName(_session->isResults(_folder) ? _origin : _folder)));
}

bool KrSearchBar::isTypingWords() const
{
    return _find && isVisible() && _textBox->hasFocus();
}

void KrSearchBar::folderChanged(const QUrl &url)
{
    _folder = url;
    if (_session->isResults(url)) { // the results stay with the bar
        if (_find)
            updateFindStatus();
        return;
    }
    if (_find)
        traceFind(QStringLiteral("left"));
    hideBar();
}

void KrSearchBar::setFindState(bool find)
{
    if (_find == find)
        return;
    _find = find;
    if (!find) {
        _ran = false;
        _hint.clear();
    }
    _modeBox->setVisible(!find);
    _saveSearchBtn->setVisible(!find);
    _openSelectDialogBtn->setVisible(!find);
    _findRow->setVisible(find);
    _subfoldersChip->setVisible(find);
    _insideChip->setVisible(find);
    _textBox->lineEdit()->setPlaceholderText(find ? i18n("Find files by name; Enter searches") : QString());
    if (find)
        _textBox->lineEdit()->setPalette(_textBox->palette()); // no match colors in Find
    emit findStateChanged(find);
}

void KrSearchBar::closeFind()
{
    _session->stop();
    const bool back = _session->isResults(_folder) && _origin.isValid();
    traceFind(QStringLiteral("closed back=%1").arg(back ? 1 : 0));
    const QUrl origin = _origin;
    hideBar(); // ends the Find state
    if (back)
        emit openRequested(origin);
}

void KrSearchBar::runFind()
{
    PaneroSearch::Query query;
    query.words = _textBox->currentText().trimmed();
    query.kinds = kindsFor(_type);
    query.since = sinceFor(_date);
    query.minSize = sizeFor(_size);
    if (query.isEmpty()) {
        _hint = i18n("Type a name or choose a type, a date or a size.");
        updateFindStatus();
        traceFind(QStringLiteral("refused empty"));
        return;
    }
    // a search from the results searches the folder of the first one again
    if (!_session->isResults(_folder))
        _origin = _folder;
    if (!_origin.isLocalFile()) {
        _hint = i18n("Searching works in the folders of this computer.");
        updateFindStatus();
        traceFind(QStringLiteral("refused remote"));
        return;
    }
    const QString root = QDir::cleanPath(_origin.toLocalFile());
    const QStringList cloud = PaneroCloudScope::folders();
    const bool inCloud = PaneroCloudScope::contains(root, cloud);
    query.roots = QStringList{root};
    // a cloud folder: only its own names, as the panel lists them (D-018)
    query.subfolders = _subfoldersChip->isChecked() && !inCloud;
    query.insideDocuments = _insideChip->isChecked() && !inCloud;
    query.hidden = KConfigGroup(krConfig, "Look&Feel").readEntry("Show Hidden", _ShowHidden);
    query.skip = [cloud](const QString &folder) { return PaneroCloudScope::contains(folder, cloud); };
    _hint = inCloud ? i18n("In a cloud folder only the names in this folder are searched.") : QString();
    _ran = true;
    traceFind(QStringLiteral("started words=\"%1\" subfolders=%2 inside=%3 type=%4 date=%5 size=%6 cloud=%7")
                  .arg(query.words)
                  .arg(query.subfolders ? 1 : 0)
                  .arg(query.insideDocuments ? 1 : 0)
                  .arg(_type)
                  .arg(_date)
                  .arg(_size)
                  .arg(inCloud ? 1 : 0));
    _session->start(query, folderName(_origin));
    if (_session->isResults(_folder))
        emit refreshRequested(_session->resultsUrl());
    else
        emit openRequested(_session->resultsUrl());
    updateFindStatus();
}

void KrSearchBar::findOptionsChanged()
{
    updateFindStatus();
    if (_find && _ran)
        runFind();
}

void KrSearchBar::chooseFromChip(PaneroChip *chip, const QStringList &items, int *current, const QString &name)
{
    QMenu menu(this);
    auto *group = new QActionGroup(&menu);
    QAction *active = nullptr;
    for (int i = 0; i < items.size(); ++i) {
        QAction *action = menu.addAction(items.at(i));
        action->setCheckable(true);
        action->setChecked(i == *current);
        action->setData(i);
        group->addAction(action);
        if (i == *current)
            active = action;
        if (i == 0)
            menu.addSeparator();
    }
    if (active)
        menu.setActiveAction(active);
    traceFind(QStringLiteral("menu %1").arg(name));
    QAction *chosen = menu.exec(chip->mapToGlobal(QPoint(0, chip->height())));
    if (chosen && chosen->data().toInt() != *current) {
        *current = chosen->data().toInt();
        updateChips();
        traceFind(QStringLiteral("chip %1=%2").arg(name).arg(*current));
        findOptionsChanged();
        return;
    }
    updateChips(); // the click toggled the chip
}

void KrSearchBar::updateChips()
{
    const auto set = [](PaneroChip *chip, int current, const QString &name, const QStringList &items) {
        chip->setText((current > 0 && current < items.size() ? items.at(current) : name) + QStringLiteral(" ▾"));
        chip->setChecked(current > 0);
    };
    set(_typeChip, _type, i18n("Type"), typeItems());
    set(_dateChip, _date, i18n("Date"), dateItems());
    set(_sizeChip, _size, i18n("Size"), sizeItems());
}

void KrSearchBar::updateFindStatus()
{
    if (!_find)
        return;
    const PaneroFindSession::Status status = _session->status();
    const QString where = folderName(_ran || _session->isResults(_folder) ? _origin : _folder);
    QString text;
    if (!_ran) {
        text = _subfoldersChip->isChecked() ? i18n("Enter searches %1 and its subfolders", where) : i18n("Enter searches %1", where);
    } else if (status.running) {
        text = i18np("Searching %2… 1 found", "Searching %2… %1 found", status.found, where);
    } else if (status.capped) {
        text = i18n("The first %1 found in %2 · refine the search", QLocale().toString(PaneroFindSession::Limit), where);
    } else if (status.stopped) {
        text = i18np("Stopped · 1 found in %2", "Stopped · %1 found in %2", status.found, where);
    } else if (status.found == 0) {
        text = i18n("Nothing found in %1", where);
    } else {
        text = i18np("Search results in %2 · 1 found", "Search results in %2 · %1 found", status.found, where);
    }
    if (_ran && !status.running && status.skipped > 0)
        text += QStringLiteral(" · ") + i18np("1 cloud folder not searched", "%1 cloud folders not searched", status.skipped);
    if (!_hint.isEmpty())
        text = _ran && status.running ? text : (_ran ? text + QStringLiteral(" · ") + _hint : _hint);
    _stopButton->setVisible(status.running);
    if (_findStatus->text() != text) {
        _findStatus->setText(text);
        _findStatus->setToolTip(text);
        if (!status.running)
            traceFind(QStringLiteral("status %1").arg(text));
    }
}

QString KrSearchBar::folderName(const QUrl &url) const
{
    if (!url.isLocalFile())
        return url.toDisplayString(QUrl::PreferLocalFile);
    const QString path = QDir::cleanPath(url.toLocalFile());
    if (path == QDir::cleanPath(QDir::homePath()))
        return i18n("Home");
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

void KrSearchBar::traceFind(const QString &message) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: search %s\n", qPrintable(message));
        fflush(stderr);
    }
}
