# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Design mockups for decision pages (branch mockup/txt only, never merged):
# Panero Text (Phase 31) from Kate's editor component in the tool kit's window.
add_library(PaneroTextMockup STATIC panerotextmockup.cpp)
target_link_libraries(PaneroTextMockup PUBLIC Qt5::Widgets PRIVATE ToolKit KF5::Parts KF5::XmlGui KF5::I18n KF5::CoreAddons)
