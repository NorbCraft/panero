/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERBENCH_H
#define PANEROVIEWERBENCH_H

class QString;

/// Measures decode time and peak memory for each photo in @p folder, then
/// browsing through @p folder/browse with prefetch. Prints Markdown tables.
int runDecoderBench(const QString &folder);

#endif // PANEROVIEWERBENCH_H
