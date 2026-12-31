// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QString>

// Season/episode detection in film titles ("(S01/E05)", "S2025E12", "Staffel 2, Folge 3", "3. Staffel, 12. …").
struct SeasonEpisode
{
    int season = 0;
    int episode = 0;
    bool isValid() const { return episode > 0; }
    QString toString() const;   // "S01E05", empty if invalid

    static SeasonEpisode parse(const QString &title);
};
