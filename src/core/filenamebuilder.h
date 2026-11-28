// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QDateTime>

// Builds target file names from a pattern with MediathekView compatible placeholders:
//  %t Thema   %T Titel   %s Sender   %N Originaldateiname
//  %D Sendedatum yyyyMMdd   %d Sendezeit HHmmss   %H heute yyyyMMdd   %h jetzt HHmmss
//  %1 Tag  %2 Monat  %3 Jahr  %4 Stunde  %5 Minute  %6 Sekunde (der Sendung)
//  %i Zeitstempel (ms)   %q Qualität (HD/H/L)   %S Suffix aus URL
//  %Z Hash der URL (10 Ziffern)   %z Hash + "." + Suffix
namespace FileNameBuilder {

QString build(const QString &pattern, const Film &film, const QString &downloadUrl, int maxFieldLength,
              const QDateTime &now = QDateTime::currentDateTime());

// Replaces characters not allowed in file names.
QString sanitize(const QString &name);

QString suffixFromUrl(const QString &url);
QString urlHash(const QString &url);   // Java String.hashCode compatible, zero padded
QString fileNameFromUrl(const QString &url);

} // namespace FileNameBuilder
