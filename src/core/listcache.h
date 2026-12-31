// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "filmstore.h"

#include <QByteArray>
#include <QString>

// The indexed film list as it was in memory. Reading it back at the next start is many times
// faster than unpacking, parsing and sorting the original list again. The file can be deleted at
// any time. It is only used if the key is the one it was written with.
namespace ListCache {

// Both are thread-safe and blocking.
bool write(const QString &path, const FilmData &data, const QByteArray &key);
bool read(const QString &path, const QByteArray &key, FilmData *data);

} // namespace ListCache
