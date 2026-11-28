// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QIcon>
#include <QSize>
#include <QString>

// Small coloured badges with the channel's short name, painted at runtime.
// They are deliberately generic labels, not the broadcasters' trademarked logos.
namespace SenderIcons {

// Logical size of a badge; use it as iconSize of views and combo boxes.
QSize badgeSize();

// Badge for a channel name from the film list (e.g. "ARD", "ARTE.DE"). Cached.
QIcon icon(const QString &sender);

// Play button for toolbars, readable on light and dark themes.
QIcon playIcon();

// Short text shown on the badge.
QString shortLabel(const QString &sender);

} // namespace SenderIcons
