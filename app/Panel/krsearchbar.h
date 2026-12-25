/*
    SPDX-FileCopyrightText: 2010 Jan Lepper <dehtris@yahoo.de>
    SPDX-FileCopyrightText: 2010-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef KRSEARCHBAR_H
#define KRSEARCHBAR_H

#include <QComboBox>
#include <QToolButton>
#include <QUrl>
#include <QWidget>

#include <KCompletion/KComboBox>

class KrView;
class PaneroChip;
class PaneroFindSession;
class QHBoxLayout;
class QLabel;

/**
 * @brief Search, select or filter files by search string
 *
 * The search bar can be used in three different modes:
 *    search: cursor jumpes with up/down arrow keys to previous/next matching file
 *    select: all files in model matching an expression are selected
 *    filter: all files in model not matching an expression are filtered (hidden)
 *
 * These actions are implemented in KrView and KrViewOperator.
 *
 * NOTE: some key events in KrView are filtered here.
 */
class KrSearchBar : public QWidget
{
    Q_OBJECT

public:
    enum SearchMode {
        MODE_DEFAULT = -1,
        // NOTE: values used for combobox index
        MODE_SEARCH = 0,
        MODE_SELECT = 1,
        MODE_FILTER = 2,
    };

public:
    KrSearchBar(KrView *view, QWidget *parent);
    /**
     * Set another KrView, old one must not be deleted yet!
     */
    void setView(KrView *view);
    /**
     * Hide the search bar if its mode was the search one.
     *
     * This function is normally used to hide bar after a user has quicksearched for something and found it.
     */
    void hideBarIfSearching();

    /**
     * Panero (FM-2, TOOLS-SPEC §5.2): the Find state (Ctrl+F). The field searches
     * the panel's folder and, by default, its subfolders when Enter is pressed;
     * the chips (Type, Date, Size) and "Inside Documents" narrow it. The results
     * replace the panel's list (its own virtual folder, with the Folder column);
     * Esc or × returns to the folder. Typing still jumps to a name in the list.
     */
    void showFind();
    /// True in the Find state.
    bool isFinding() const
    {
        return _find;
    }
    /// True in the Find state while its field has the keyboard.
    bool isTypingWords() const;
    /// The panel's folder changed: the bar closes, unless the panel now shows
    /// this bar's results.
    void folderChanged(const QUrl &url);
    /// The panel read its folder again: how many results are left is counted anew.
    void resultsRead();

signals:
    /// The panel should open @p url (the results, or the folder to go back to).
    void openRequested(const QUrl &url);
    /// The panel should read @p url again if it shows it (new results).
    void refreshRequested(const QUrl &url);
    /// The Find state began or ended (the panel places the bar on top for it).
    void findStateChanged(bool find);

public slots:
    void showBar(SearchMode mode = MODE_DEFAULT);
    void hideBar();
    /**
     * Reset search to empty string.
     */
    void resetSearch();

protected slots:
    void onModeChange();
    void onSearchChange();
    /**
     * Save current search string to settings
     */
    void saveSearchString();

protected:
    void keyPressEvent(QKeyEvent *) override;
    /**
     * Filter key events from view widget and text combo box
     */
    bool eventFilter(QObject *, QEvent *) override;

private:
    /**
     * Handle events when search bar is open or open it.
     */
    bool handleKeyPressEvent(QKeyEvent *ke);
    bool handleUpDownKeyPress(bool);
    bool handleLeftRightKeyPress(QKeyEvent *ke);
    /**
     * Set color of line edit to highlight if anything matches.
     */
    void indicateMatch(bool);
    static bool caseSensitive();

    // Panero (FM-2): the Find state
    /// The chips' row; the Subfolders and Inside Documents toggles go to @p top (the field's row).
    QWidget *createFindRow(QHBoxLayout *top);
    void setFindState(bool find);
    /// Esc or ×: stops the search, goes back to the folder when the panel shows the results.
    void closeFind();
    void runFind();
    /// Runs the search again when the chips or toggles change after a search.
    void findOptionsChanged();
    void chooseFromChip(PaneroChip *chip, const QStringList &items, int *current, const QString &name);
    void updateChips();
    void updateFindStatus();
    QString folderName(const QUrl &url) const;
    void traceFind(const QString &message) const;

private:
    KrView *_view;
    QComboBox *_modeBox;
    KComboBox *_textBox;
    QToolButton *_openSelectDialogBtn;
    SearchMode _currentMode;
    bool _rightArrowEntersDirFlag;

    // Panero (FM-2): the Find state
    QToolButton *_saveSearchBtn = nullptr;
    QWidget *_findRow = nullptr;
    PaneroChip *_subfoldersChip = nullptr;
    PaneroChip *_insideChip = nullptr;
    PaneroChip *_typeChip = nullptr;
    PaneroChip *_dateChip = nullptr;
    PaneroChip *_sizeChip = nullptr;
    QLabel *_findStatus = nullptr;
    QToolButton *_stopButton = nullptr;
    PaneroFindSession *_session = nullptr;
    bool _find = false;
    bool _ran = false;       ///< a search ran in this Find state (chips then run it again)
    QUrl _folder;            ///< the panel's folder
    QUrl _origin;            ///< where the search started (Esc goes back there)
    QString _hint;           ///< a hint instead of the status (a cloud folder …)
    int _type = 0;           ///< index in the Type chip's menu
    int _date = 0;
    int _size = 0;
};

#endif // KRSEARCHBAR_H
