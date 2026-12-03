/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../paneroimagecanvas.h"
#include "../paneroimagedecoder.h"
#include "bench.h"
#include "fixtures.h"

#include <KLocalizedString>
#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QtConcurrentRun>

#include <cstdio>

class ViewerHarness : public QMainWindow
{
public:
    ViewerHarness(const QString &folder, bool verify)
        : m_verify(verify)
    {
        setWindowTitle(i18n("Panero Image Viewer Harness"));
        resize(1000, 700);
        auto *bar = addToolBar(i18n("Image"));
        auto *previous = bar->addAction(i18n("Previous"));
        previous->setShortcut(QKeySequence(Qt::Key_Left));
        connect(previous, &QAction::triggered, this, [this]() { browse(-1); });
        auto *next = bar->addAction(i18n("Next"));
        next->setShortcut(QKeySequence(Qt::Key_Right));
        connect(next, &QAction::triggered, this, [this]() { browse(1); });

        m_pages = new QStackedWidget;
        setCentralWidget(m_pages);
        m_canvas = new PaneroImageCanvas(m_pages, PaneroImageCanvas::WheelMode::Browse);
        m_label = new QLabel(i18n("Opening folder…"), m_pages);
        m_label->setAlignment(Qt::AlignCenter);
        m_label->setWordWrap(true);
        m_pages->addWidget(m_label);
        m_pages->addWidget(m_canvas);
        connect(bar->addAction(i18n("Fit")), &QAction::triggered, m_canvas, &PaneroImageCanvas::setFit);
        connect(bar->addAction(i18n("100%")), &QAction::triggered, m_canvas, &PaneroImageCanvas::setActualSize);
        connect(m_canvas, &PaneroImageCanvas::browseRequested, this, &ViewerHarness::browse);
        connect(&m_decoder, &PaneroImageDecoder::frameReady, this, &ViewerHarness::display);

        auto *listing = new QFutureWatcher<QStringList>(this);
        connect(listing, &QFutureWatcher<QStringList>::finished, this, [this, listing]() {
            m_paths = listing->result();
            listing->deleteLater();
            if (m_paths.isEmpty()) {
                m_label->setText(i18n("No supported images in this folder."));
                if (m_verify)
                    qApp->exit(1);
                return;
            }
            m_clock.start();
            m_heartbeat.setTimerType(Qt::PreciseTimer);
            connect(&m_heartbeat, &QTimer::timeout, this, [this]() {
                m_longestGap = qMax(m_longestGap, m_clock.nsecsElapsed());
                m_clock.restart();
            });
            if (m_verify)
                m_heartbeat.start(4);
            open(0);
        });
        listing->setFuture(QtConcurrent::run([folder]() {
            const QDir dir(folder);
            QStringList paths;
            QStringList filters;
            for (const QByteArray &format : QImageReader::supportedImageFormats())
                filters << QStringLiteral("*.") + QString::fromLatin1(format);
            for (const auto &item : dir.entryList(filters, QDir::Files, QDir::Name | QDir::IgnoreCase))
                paths << dir.absoluteFilePath(item);
            return paths;
        }));
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (m_waiting && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
            open(m_index, true);
            return;
        }
        QMainWindow::keyPressEvent(event);
    }

private:
    void browse(int delta)
    {
        const int candidate = m_index + delta;
        if (candidate >= 0 && candidate < m_paths.size())
            open(candidate);
    }

    void open(int index, bool allowSlowRead = false)
    {
        m_index = index;
        m_waiting = false;
        m_canvas->clear();
        m_label->setText(i18n("Opening image…"));
        m_pages->setCurrentWidget(m_label);
        m_decoder.show(m_paths.at(index), size(), m_paths.value(index + 1), m_paths.value(index - 1), allowSlowRead);
    }

    void display(const QString &path, const PaneroImageFrame &frame)
    {
        const QString name = QFileInfo(path).fileName();
        if (frame.status == PaneroImageFrame::Status::Ready) {
            m_canvas->setImage(frame.image, frame.originalSize);
            m_pages->setCurrentWidget(m_canvas);
            statusBar()->showMessage(i18n("%1 · %2 × %3 · %4 of %5", name, frame.originalSize.width(),
                                         frame.originalSize.height(), m_index + 1, m_paths.size()));
            ++m_decoded;
        } else {
            m_waiting = frame.status == PaneroImageFrame::Status::NeedsExplicitLoad;
            m_label->setText(m_waiting ? i18n("Press Enter to load this remote image.") : frame.error);
            statusBar()->showMessage(name);
            if (name == QLatin1String("truncated.jpg") && !m_waiting) {
                ++m_expectedErrors;
            } else {
                ++m_errors;
                qWarning("%s: %s", qPrintable(name), qPrintable(m_label->text()));
            }
        }

        if (!m_verify)
            return;
        if (m_index + 1 < m_paths.size()) {
            QTimer::singleShot(2, this, [this]() { browse(1); });
        } else {
            printf("Images: %d decoded, %d expected errors, %d other errors. Longest GUI timer gap: %.2f ms\n",
                   m_decoded, m_expectedErrors, m_errors, m_longestGap / 1.0e6);
            qApp->exit(m_errors == 0 && m_expectedErrors == 1 && m_decoded + m_expectedErrors == m_paths.size() ? 0 : 1);
        }
    }

    PaneroImageDecoder m_decoder;
    PaneroImageCanvas *m_canvas = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_label = nullptr;
    QTimer m_heartbeat;
    QElapsedTimer m_clock;
    QStringList m_paths;
    int m_index = 0;
    int m_decoded = 0;
    int m_expectedErrors = 0;
    int m_errors = 0;
    qint64 m_longestGap = 0;
    bool m_verify;
    bool m_waiting = false;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("panero");
    QCommandLineParser parser;
    parser.setApplicationDescription(i18n("Inspect Panero's image decoder and shared canvas."));
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("folder"), i18n("Folder of synthetic images."));
    const QCommandLineOption generate(QStringLiteral("generate"), i18n("Generate 500 fixtures in the folder."));
    const QCommandLineOption verify(QStringLiteral("verify"), i18n("Browse the generated folder and check the decoding results."));
    const QCommandLineOption generateLarge(QStringLiteral("generate-large"), i18n("Generate camera-sized photos for the benchmark in the folder."));
    const QCommandLineOption bench(QStringLiteral("bench"), i18n("Measure decoding and browsing with the photos in the folder."));
    parser.addOptions({generate, verify, generateLarge, bench});
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    if (args.size() != 1)
        parser.showHelp(2);
    if (parser.isSet(generate)) {
        if (generateViewerFixtures(args.first(), 500))
            return 0;
        qCritical() << i18n("Could not generate fixtures. Use an empty folder with all test image codecs installed.");
        return 1;
    }

    if (parser.isSet(generateLarge)) {
        if (generateLargeFixtures(args.first()))
            return 0;
        qCritical() << i18n("Could not generate the photos. Use an empty folder.");
        return 1;
    }
    if (parser.isSet(bench))
        return runDecoderBench(args.first());

    ViewerHarness window(args.first(), parser.isSet(verify));
    window.show();
    return app.exec();
}
