/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCONVERTMODE_H
#define PANEROCONVERTMODE_H

#include "paneroconvert.h"

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>

class PaneroModeBar;
class PaneroPanelNotice;
class PaneroSegmented;
class QAction;
class QCheckBox;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QMainWindow;
class QSpinBox;
class QTimer;
class QWidget;

/**
 * Convert & Resize (PH-3, TOOLS-SPEC §4.2), a mode of Photos like Edit: the
 * header says what is converted and has Convert…; the panel on the right has
 * the format, the size (Original, E-mail 1600 px, Web 2048 px, Custom), the
 * quality, Remove location and the names (Multi-Rename's pattern). The photo
 * shown gets its result: pixels and about how large the file will be (encoded
 * on a worker). The settings are remembered. The photos are the marked ones,
 * or the one shown; the window does the asking and the program the work.
 */
class PaneroConvertMode : public QObject
{
    Q_OBJECT

public:
    explicit PaneroConvertMode(QMainWindow *window);
    ~PaneroConvertMode() override;

    void begin(const QStringList &photos, const QString &current);
    void end();
    bool active() const
    {
        return m_active;
    }
    /// The marks changed, or the photo shown.
    void setPhotos(const QStringList &photos);
    void setCurrent(const QString &path);
    QStringList photos() const
    {
        return m_photos;
    }
    PaneroConvert::Settings settings() const
    {
        return m_settings;
    }

Q_SIGNALS:
    void leaveRequested();
    void convertRequested();

private:
    QWidget *buildPanel();
    void load();
    void settingsChanged();
    void updateTexts();
    void scheduleEstimate();
    void estimate();

    QMainWindow *m_window;
    PaneroModeBar *m_bar = nullptr;
    QLabel *m_title = nullptr;
    QAction *m_go = nullptr;
    QWidget *m_goButton = nullptr;
    QDockWidget *m_dock = nullptr;
    QComboBox *m_format = nullptr;
    QLabel *m_formatNote = nullptr;
    PaneroSegmented *m_size = nullptr;
    QWidget *m_customRow = nullptr;
    QSpinBox *m_custom = nullptr;
    QComboBox *m_unit = nullptr;
    QWidget *m_qualityBox = nullptr;
    QSpinBox *m_quality = nullptr;
    QCheckBox *m_location = nullptr;
    QLineEdit *m_names = nullptr;
    QLabel *m_namesNote = nullptr;
    QLabel *m_result = nullptr;
    PaneroPanelNotice *m_notice = nullptr;
    QTimer *m_estimateTimer = nullptr;

    struct Estimate {
        int revision = 0;
        QString path;
        QSize pixels;
        qint64 bytes = -1;
    };
    QFutureWatcher<Estimate> m_estimate;
    int m_revision = 0;
    bool m_estimating = false;
    bool m_loading = false;
    bool m_active = false;
    PaneroConvert::Settings m_settings;
    QStringList m_photos;
    QString m_current;
    Estimate m_shown;
};

#endif // PANEROCONVERTMODE_H
