/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerochooserpreview.h"

#include <QCoreApplication>
#include <QVariant>

// kept by the application object: each tool plugin has its own copy of this file
static const char *const previewProperty = "panero_chooser_preview";

PaneroChooserPreview::~PaneroChooserPreview()
{
    if (instance() == this)
        setInstance(nullptr);
}

PaneroChooserPreview *PaneroChooserPreview::instance()
{
    return qApp ? static_cast<PaneroChooserPreview *>(qApp->property(previewProperty).value<void *>()) : nullptr;
}

void PaneroChooserPreview::setInstance(PaneroChooserPreview *preview)
{
    if (qApp)
        qApp->setProperty(previewProperty, QVariant::fromValue(static_cast<void *>(preview)));
}
