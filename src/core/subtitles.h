// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QByteArray>
#include <QString>

namespace Subtitles {

// Converts TTML/EBU-TT (as used by ARD/ZDF/...) to SubRip. Returns an empty
// string if the input is not TTML or contains no cues.
QString ttmlToSrt(const QByteArray &ttml);

// Guesses the subtitle file suffix ("ttml", "vtt", "srt") from URL or content.
QString guessSuffix(const QString &url, const QByteArray &content);

} // namespace Subtitles
