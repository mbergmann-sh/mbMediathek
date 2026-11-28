// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "textmatcher.h"

TextMatcher::TextMatcher(const QString &pattern)
{
    if (pattern.isEmpty())
        return;
    m_empty = false;
    if (isRegex(pattern)) {
        m_regex = true;
        m_re = QRegularExpression(QRegularExpression::anchoredPattern(pattern.mid(2)),
                                  QRegularExpression::CaseInsensitiveOption
                                      | QRegularExpression::DotMatchesEverythingOption
                                      | QRegularExpression::UseUnicodePropertiesOption);
        m_valid = m_re.isValid();
        if (m_valid)
            m_re.optimize();
        return;
    }
    const QStringList parts = pattern.split(QLatin1Char(','));
    for (const QString &p : parts) {
        // MediathekView does not trim; we only drop empty parts to avoid matching everything.
        if (!p.isEmpty())
            m_words.append(p);
    }
    if (m_words.isEmpty())
        m_empty = true;
}

bool TextMatcher::matches(const QString &text) const
{
    if (m_empty)
        return true;
    if (m_regex)
        return m_valid && m_re.match(text).hasMatch();
    for (const QString &w : m_words) {
        if (text.contains(w, Qt::CaseInsensitive))
            return true;
    }
    return false;
}
