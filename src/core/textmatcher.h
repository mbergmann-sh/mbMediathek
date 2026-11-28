// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>

// Matches text the way MediathekView filters do:
//  - empty pattern matches everything
//  - "#:<regex>" is a case-insensitive regular expression that must match the whole text
//  - otherwise a comma separated list of words; any word contained (case-insensitive) matches
class TextMatcher
{
public:
    TextMatcher() = default;
    explicit TextMatcher(const QString &pattern);

    bool isEmpty() const { return m_empty; }
    bool isValid() const { return m_valid; }
    bool matches(const QString &text) const;
    bool matches(const QByteArray &utf8) const { return m_empty || matches(QString::fromUtf8(utf8)); }

    static bool isRegex(const QString &pattern) { return pattern.startsWith(QLatin1String("#:")); }

private:
    bool m_empty = true;
    bool m_valid = true;
    bool m_regex = false;
    QRegularExpression m_re;
    QStringList m_words;
};
