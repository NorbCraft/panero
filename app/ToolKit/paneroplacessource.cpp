/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroplacessource.h"

#include <QCoreApplication>
#include <QVariant>

// kept by the application object: each tool plugin has its own copy of this file
static const char *const sourceProperty = "panero_places_source";

PaneroPlacesSource::~PaneroPlacesSource()
{
    if (instance() == this)
        setInstance(nullptr);
}

PaneroPlacesSource *PaneroPlacesSource::instance()
{
    return qApp ? static_cast<PaneroPlacesSource *>(qApp->property(sourceProperty).value<void *>()) : nullptr;
}

void PaneroPlacesSource::setInstance(PaneroPlacesSource *source)
{
    if (qApp)
        qApp->setProperty(sourceProperty, QVariant::fromValue(static_cast<void *>(source)));
}
