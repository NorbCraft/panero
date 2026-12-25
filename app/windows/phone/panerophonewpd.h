/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHONEWPD_H
#define PANEROPHONEWPD_H

#include "panerophone.h"

#include <memory>

/// The phones and cameras that Windows knows ("Windows Portable Devices", as Explorer
/// shows them under This PC): Android phones, iPhones' photos, cameras (D-077 W6).
namespace PaneroPhoneWpd
{
struct Phone {
    QString id;
    QString name; ///< as it calls itself: "X300"; two of one name are "X300" and "X300 (2)"
};

/// Those that are plugged in. Quick (no phone is asked), but not for the GUI thread.
QVector<Phone> phones();

/// Opens the phone with the @p id of phones(). COM must be ready in this thread
/// (ComReady), for as long as the phone is used.
std::unique_ptr<PaneroPhone> open(const QString &id, PaneroPhone::Result *result);

/// COM for this thread.
class ComReady
{
public:
    ComReady();
    ~ComReady();
    ComReady(const ComReady &) = delete;
    ComReady &operator=(const ComReady &) = delete;

private:
    bool m_ours = false;
};
}

#endif // PANEROPHONEWPD_H
