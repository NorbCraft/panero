/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowinprinter.h"

#include <KLocalizedString>

#include <QDir>
#include <QWidget>

#include <qt_windows.h>
#include <winspool.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
constexpr double mmPerInch = 25.4;

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

/// A name in a field of fixed length, which need not end with a zero.
QString fixed(const wchar_t *text, int length)
{
    int used = 0;
    while (used < length && text[used])
        ++used;
    return QString::fromWCharArray(text, used).trimmed();
}

DEVMODEW *devMode(QByteArray &bytes)
{
    return reinterpret_cast<DEVMODEW *>(bytes.data());
}

const DEVMODEW *devMode(const QByteArray &bytes)
{
    return reinterpret_cast<const DEVMODEW *>(bytes.constData());
}

class Handle
{
public:
    explicit Handle(const QString &printer)
    {
        if (!OpenPrinterW(const_cast<wchar_t *>(wide(printer)), &m_handle, nullptr))
            m_handle = nullptr;
    }
    ~Handle()
    {
        if (m_handle)
            ClosePrinter(m_handle);
    }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    HANDLE get() const { return m_handle; }

private:
    HANDLE m_handle = nullptr;
};

/// @p mode as the driver sees it, after @p owner's user may have changed it (with @p ask).
/// Empty when the driver refuses, or the window was left without OK.
QByteArray documentProperties(HWND owner, const QString &printer, const QByteArray &mode, bool ask, bool *cancelled = nullptr)
{
    const Handle handle(printer);
    if (!handle.get())
        return QByteArray();
    auto *name = const_cast<wchar_t *>(wide(printer));
    const LONG size = DocumentPropertiesW(owner, handle.get(), name, nullptr, nullptr, 0);
    if (size < LONG(sizeof(DEVMODEW)))
        return QByteArray();
    // (some drivers write more than they said)
    QByteArray out(size + 1024, '\0');
    QByteArray in = mode;
    const DWORD flags = DM_OUT_BUFFER | (in.isEmpty() ? 0 : DM_IN_BUFFER) | (ask ? DM_IN_PROMPT : 0);
    const LONG answer = DocumentPropertiesW(owner, handle.get(), name, devMode(out), in.isEmpty() ? nullptr : devMode(in), flags);
    if (cancelled)
        *cancelled = answer == IDCANCEL;
    return answer == IDOK ? out : QByteArray();
}

int capability(const QString &printer, WORD what, void *out = nullptr)
{
    return int(DeviceCapabilitiesW(wide(printer), nullptr, what, static_cast<wchar_t *>(out), nullptr));
}

QSizeF paperOf(HDC dc)
{
    return QSizeF(GetDeviceCaps(dc, PHYSICALWIDTH) * mmPerInch / std::max(1, GetDeviceCaps(dc, LOGPIXELSX)),
                  GetDeviceCaps(dc, PHYSICALHEIGHT) * mmPerInch / std::max(1, GetDeviceCaps(dc, LOGPIXELSY)));
}

QRectF printableOf(HDC dc)
{
    const double x = mmPerInch / std::max(1, GetDeviceCaps(dc, LOGPIXELSX));
    const double y = mmPerInch / std::max(1, GetDeviceCaps(dc, LOGPIXELSY));
    return QRectF(GetDeviceCaps(dc, PHYSICALOFFSETX) * x, GetDeviceCaps(dc, PHYSICALOFFSETY) * y, GetDeviceCaps(dc, HORZRES) * x,
                  GetDeviceCaps(dc, VERTRES) * y);
}

/// What the printer leaves white; an edge of nothing is really none (rounding).
QMarginsF marginsOf(const QSizeF &paper, const QRectF &reached)
{
    const auto edge = [](double mm) { return mm < 0.1 ? 0 : mm; };
    return QMarginsF(edge(reached.left()), edge(reached.top()), edge(paper.width() - reached.right()), edge(paper.height() - reached.bottom()));
}

/// What a row of the picture is made of: nothing to print, black and white, or colours.
enum class Ink { None, Grey, Colour };

Ink inkOf(const QRgb *row, int width)
{
    Ink ink = Ink::None;
    for (int x = 0; x < width; ++x) {
        const QRgb pixel = row[x] | 0xff000000u;
        if (pixel == 0xffffffffu)
            continue;
        if (qRed(pixel) != qGreen(pixel) || qGreen(pixel) != qBlue(pixel))
            return Ink::Colour;
        ink = Ink::Grey;
    }
    return ink;
}
}

namespace PaneroWinPrinter
{
Printer read(const QString &name, bool margins)
{
    Printer printer;
    printer.name = name;
    printer.twoSided = capability(name, DC_DUPLEX) == 1;
    const int count = capability(name, DC_PAPERS);
    const int names = capability(name, DC_PAPERNAMES);
    const int sizes = capability(name, DC_PAPERSIZE);
    if (count <= 0 || names != count || sizes != count)
        return printer;
    constexpr int NameLength = 64;
    // (room for more than was said: a driver may count again)
    std::vector<WORD> ids(size_t(count) + 16);
    std::vector<wchar_t> texts((size_t(count) + 16) * NameLength);
    std::vector<POINT> tenths(size_t(count) + 16);
    if (capability(name, DC_PAPERS, ids.data()) != count || capability(name, DC_PAPERNAMES, texts.data()) != count
        || capability(name, DC_PAPERSIZE, tenths.data()) != count)
        return printer;

    HDC dc = nullptr;
    QByteArray mode = documentProperties(nullptr, name, QByteArray(), false);
    if (!mode.isEmpty() && (devMode(mode)->dmFields & DM_PAPERSIZE))
        printer.defaultPaper = WORD(devMode(mode)->dmPaperSize);
    if (margins && !mode.isEmpty()) {
        devMode(mode)->dmFields |= DM_ORIENTATION;
        devMode(mode)->dmOrientation = DMORIENT_PORTRAIT;
        dc = CreateICW(L"WINSPOOL", wide(name), nullptr, devMode(mode));
    }
    for (int i = 0; i < count; ++i) {
        Paper paper;
        paper.id = ids[size_t(i)];
        paper.name = fixed(&texts[size_t(i) * NameLength], NameLength);
        paper.mm = QSizeF(tenths[size_t(i)].x / 10.0, tenths[size_t(i)].y / 10.0);
        if (paper.name.isEmpty() || paper.mm.width() < 10 || paper.mm.height() < 10)
            continue; // "User defined size" and the like
        if (dc) {
            DEVMODEW *asked = devMode(mode);
            asked->dmFields = (asked->dmFields | DM_PAPERSIZE) & ~DWORD(DM_PAPERLENGTH | DM_PAPERWIDTH | DM_FORMNAME);
            asked->dmPaperSize = short(paper.id);
            if (ResetDCW(dc, asked)) {
                const QSizeF whole = paperOf(dc);
                // the driver may have kept another paper
                if (std::fabs(whole.width() - paper.mm.width()) < 3 && std::fabs(whole.height() - paper.mm.height()) < 3)
                    paper.margins = marginsOf(whole, printableOf(dc));
            }
        }
        printer.papers.append(paper);
    }
    if (dc)
        DeleteDC(dc);
    return printer;
}

Settings Settings::of(const QString &printer)
{
    Settings settings;
    settings.m_printer = printer;
    settings.m_mode = documentProperties(nullptr, printer, QByteArray(), false);
    return settings;
}

int Settings::paper() const
{
    return isEmpty() || !(devMode(m_mode)->dmFields & DM_PAPERSIZE) ? 0 : WORD(devMode(m_mode)->dmPaperSize);
}

void Settings::setPaper(int id)
{
    if (isEmpty() || id <= 0 || id == paper())
        return;
    DEVMODEW *mode = devMode(m_mode);
    // the paper is told by its number: a length, a width or a form's name would say something else
    mode->dmFields = (mode->dmFields | DM_PAPERSIZE) & ~DWORD(DM_PAPERLENGTH | DM_PAPERWIDTH | DM_FORMNAME);
    mode->dmPaperSize = short(id);
    check();
}

int Settings::copies() const
{
    return isEmpty() || !(devMode(m_mode)->dmFields & DM_COPIES) ? 1 : std::max(1, int(devMode(m_mode)->dmCopies));
}

void Settings::setCopies(int copies)
{
    if (isEmpty())
        return;
    devMode(m_mode)->dmFields |= DM_COPIES;
    devMode(m_mode)->dmCopies = short(qBound(1, copies, 999));
}

Settings::Sides Settings::sides() const
{
    if (isEmpty() || !(devMode(m_mode)->dmFields & DM_DUPLEX))
        return Sides::One;
    const short duplex = devMode(m_mode)->dmDuplex;
    return duplex == DMDUP_VERTICAL ? Sides::LongEdge : duplex == DMDUP_HORIZONTAL ? Sides::ShortEdge : Sides::One;
}

void Settings::setSides(Sides sides)
{
    if (isEmpty() || sides == this->sides())
        return;
    devMode(m_mode)->dmFields |= DM_DUPLEX;
    devMode(m_mode)->dmDuplex = sides == Sides::LongEdge ? DMDUP_VERTICAL : sides == Sides::ShortEdge ? DMDUP_HORIZONTAL : DMDUP_SIMPLEX;
    check();
}

void Settings::check()
{
    const QByteArray checked = documentProperties(nullptr, m_printer, m_mode, false);
    if (!checked.isEmpty())
        m_mode = checked;
}

bool Settings::ask(QWidget *window, QString *error)
{
    bool cancelled = false;
    const HWND owner = window ? reinterpret_cast<HWND>(window->window()->winId()) : nullptr;
    const QByteArray chosen = documentProperties(owner, m_printer, m_mode, true, &cancelled);
    if (chosen.isEmpty()) {
        if (!cancelled && error)
            *error = i18n("The printer's settings could not be shown.");
        return false;
    }
    m_mode = chosen;
    return true;
}

Job::Job(const Settings &settings, const QString &title, int pages)
    : m_title(title.isEmpty() ? QStringLiteral("Panero") : title)
{
    if (settings.isEmpty()) {
        m_error = i18n("The printer did not answer.");
        return;
    }
    QByteArray bytes = settings.m_mode;
    DEVMODEW *mode = devMode(bytes);
    // Panero turns the pages itself, onto upright paper (D-058 L1)
    mode->dmFields |= DM_ORIENTATION;
    mode->dmOrientation = DMORIENT_PORTRAIT;
    const int copies = settings.copies();
    if (copies > 1) {
        // one whole document after the other: by the printer when it can, else by Panero
        const bool counts = capability(settings.m_printer, DC_COPIES) >= copies;
        const bool sorts = pages <= 1 || capability(settings.m_printer, DC_COLLATE) == 1;
        if (counts && sorts) {
            mode->dmFields |= DM_COLLATE;
            mode->dmCollate = pages > 1 ? DMCOLLATE_TRUE : DMCOLLATE_FALSE;
        } else {
            mode->dmCopies = 1;
            m_repeats = copies;
        }
    }
    const QByteArray checked = documentProperties(nullptr, settings.m_printer, bytes, false);
    if (!checked.isEmpty())
        bytes = checked;
    const HDC dc = CreateDCW(L"WINSPOOL", wide(settings.m_printer), nullptr, devMode(bytes));
    if (!dc) {
        failed();
        return;
    }
    m_dc = dc;
    m_dpiX = std::max(1, GetDeviceCaps(dc, LOGPIXELSX));
    m_dpiY = std::max(1, GetDeviceCaps(dc, LOGPIXELSY));
    m_offsetX = GetDeviceCaps(dc, PHYSICALOFFSETX);
    m_offsetY = GetDeviceCaps(dc, PHYSICALOFFSETY);
    m_paper = paperOf(dc);
    m_printable = printableOf(dc);
    SetStretchBltMode(dc, COLORONCOLOR); // each pixel is a square of dots
}

Job::~Job()
{
    stop();
    if (m_dc)
        DeleteDC(static_cast<HDC>(m_dc));
}

bool Job::failed()
{
    const DWORD code = GetLastError();
    if (code == ERROR_CANCELLED || code == ERROR_PRINT_CANCELLED) {
        m_cancelled = true;
        m_error = i18n("Cancelled.");
    } else {
        const QString reason = code ? qt_error_string(int(code)).trimmed() : QString();
        m_error = reason.isEmpty() ? i18n("The printer did not take the pages.") : i18n("The printer did not take the pages: %1", reason);
    }
    return false;
}

QMarginsF Job::marginsMm() const
{
    return marginsOf(m_paper, m_printable);
}

double Job::dpi(double most) const
{
    const double own = std::min(m_dpiX, m_dpiY);
    return own <= most || most <= 0 ? own : own / std::ceil(own / most);
}

bool Job::start()
{
    if (!m_dc || m_started)
        return false;
    DOCINFOW info = {};
    info.cbSize = sizeof(info);
    info.lpszDocName = wide(m_title);
    // tests print into a file: a printer such as "Microsoft Print to PDF" asks for its name otherwise
    const QString file = QDir::toNativeSeparators(qEnvironmentVariable("PANERO_PRINT_TEST_FILE"));
    if (!file.isEmpty())
        info.lpszOutput = wide(file);
    SetLastError(0);
    m_started = StartDocW(static_cast<HDC>(m_dc), &info) > 0;
    return m_started || failed();
}

bool Job::startPage()
{
    SetLastError(0);
    return (m_started && StartPage(static_cast<HDC>(m_dc)) > 0) || failed();
}

void Job::draw(const QImage &image, const QRectF &mm)
{
    if (!m_started || image.isNull())
        return;
    const QImage picture = image.format() == QImage::Format_RGB32 || image.format() == QImage::Format_ARGB32 ? image : image.convertToFormat(QImage::Format_RGB32);
    const double left = mm.left() / mmPerInch * m_dpiX - m_offsetX;
    const double top = mm.top() / mmPerInch * m_dpiY - m_offsetY;
    const double perRow = mm.height() / mmPerInch * m_dpiY / picture.height();
    const int x = int(std::lround(left));
    const int width = int(std::lround(left + mm.width() / mmPerInch * m_dpiX)) - x;
    const auto device = [top, perRow](int row) { return int(std::lround(top + row * perRow)); };

    // In strips, and only where there is something: white paper costs nothing, black text on it a third
    constexpr int StripRows = 128;
    std::vector<Ink> inks(size_t(picture.height()));
    for (int row = 0; row < picture.height(); ++row)
        inks[size_t(row)] = inkOf(reinterpret_cast<const QRgb *>(picture.constScanLine(row)), picture.width());
    int from = 0;
    while (from < picture.height()) {
        const Ink ink = inks[size_t(from)];
        if (ink == Ink::None) {
            ++from;
            continue;
        }
        int to = from + 1;
        while (to < picture.height() && to - from < StripRows && inks[size_t(to)] == ink)
            ++to;
        const QImage strip = picture.copy(0, from, picture.width(), to - from)
                                 .convertToFormat(ink == Ink::Grey ? QImage::Format_Grayscale8 : QImage::Format_BGR888);
        struct {
            BITMAPINFOHEADER header;
            RGBQUAD colours[256];
        } info = {};
        info.header.biSize = sizeof(info.header);
        info.header.biWidth = strip.width();
        info.header.biHeight = -strip.height(); // from the top
        info.header.biPlanes = 1;
        info.header.biBitCount = ink == Ink::Grey ? 8 : 24;
        info.header.biCompression = BI_RGB;
        if (ink == Ink::Grey) {
            for (int i = 0; i < 256; ++i)
                info.colours[i] = {BYTE(i), BYTE(i), BYTE(i), 0};
        }
        const int y = device(from);
        SetLastError(0);
        const int rows = StretchDIBits(static_cast<HDC>(m_dc), x, y, width, device(to) - y, 0, 0, strip.width(), strip.height(), strip.constBits(),
                                       reinterpret_cast<const BITMAPINFO *>(&info), DIB_RGB_COLORS, SRCCOPY);
        if (rows == int(GDI_ERROR)) { // the disk is full, or the job is gone: endPage() says it
            failed();
            return;
        }
        from = to;
    }
}

bool Job::endPage()
{
    if (!m_error.isEmpty())
        return false;
    SetLastError(0);
    return (m_started && EndPage(static_cast<HDC>(m_dc)) > 0) || failed();
}

bool Job::finish()
{
    if (!m_started)
        return false;
    SetLastError(0);
    const bool taken = EndDoc(static_cast<HDC>(m_dc)) > 0;
    m_started = false;
    return taken || failed();
}

void Job::stop()
{
    if (m_started)
        AbortDoc(static_cast<HDC>(m_dc));
    m_started = false;
}
}
