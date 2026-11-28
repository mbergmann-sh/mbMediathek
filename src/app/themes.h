// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
//
// Appearance: the platform's Qt styles plus the "Dark" and "Visual Studio Code Dark"
// themes from Michael Bergmann's AmigaED 4.0 / Vivia applications.
#pragma once

#include <QString>
#include <QStringList>

namespace Themes {

inline QString darkId()   { return QStringLiteral("Dark"); }
inline QString vscodeId() { return QStringLiteral("Visual Studio Code Dark"); }
inline QString systemId() { return QStringLiteral("System"); }
inline QString defaultId() { return vscodeId(); }

void init();                  // at startup: remember the platform style, apply the saved theme
QStringList available();      // "System", all QStyleFactory::keys(), "Dark", "Visual Studio Code Dark"
QString displayName(const QString &id);
QString current();
void apply(const QString &id);   // takes effect immediately and is saved
bool isDark();

} // namespace Themes
