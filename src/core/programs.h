// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QString>
#include <QStringList>

namespace Programs {

struct Placeholders
{
    QString url;        // %f
    QString targetPath; // ** (complete path incl. file name)
    QString dir;        // %a
    QString fileName;   // %b
    QString website;    // %w
};

// Splits a command line (respecting quotes) and replaces the placeholders in every argument.
QStringList expandArguments(const QString &commandLine, const Placeholders &p);

// Program and arguments for playing a web address or a local file.
QStringList playerCommand(const QString &commandLine, const QString &urlOrPath);

// Starts the configured player detached. The first token is the program.
// If the command contains no %f, the URL is appended. Returns false with an error message on failure.
bool startPlayer(const QString &commandLine, const QString &url, QString *error = nullptr);

// Looks for an executable in PATH (and a few common locations).
QString findExecutable(const QString &name);

} // namespace Programs
