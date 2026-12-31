// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "episodes.h"

#include <cstring>

namespace {

bool isDigit(QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); }

// Reads up to maxDigits digits at pos and moves pos behind them. Returns -1 if there is
// no number or if it is longer than allowed.
int readNumber(const QString &s, int &pos, int maxDigits)
{
    int i = pos, value = 0;
    while (i < s.size() && isDigit(s.at(i)) && i - pos < maxDigits)
        value = value * 10 + s.at(i++).digitValue();
    if (i == pos || (i < s.size() && isDigit(s.at(i))))
        return -1;
    pos = i;
    return value;
}

void skip(const QString &s, int &pos, const char *chars)
{
    while (pos < s.size() && s.at(pos).unicode() < 0x80 && strchr(chars, char(s.at(pos).unicode())))
        ++pos;
}

} // namespace

QString SeasonEpisode::toString() const
{
    if (!isValid())
        return QString();
    return QStringLiteral("S%1E%2").arg(season, 2, 10, QLatin1Char('0')).arg(episode, 2, 10, QLatin1Char('0'));
}

SeasonEpisode SeasonEpisode::parse(const QString &t)
{
    // S01E05, S01/E05, S2025-E05
    for (int i = 0; i + 3 < t.size(); ++i) {
        if ((t.at(i) != QLatin1Char('S') && t.at(i) != QLatin1Char('s')) || !isDigit(t.at(i + 1)))
            continue;
        if (i > 0 && t.at(i - 1).isLetterOrNumber())
            continue;
        int p = i + 1;
        const int season = readNumber(t, p, 4);
        if (season < 0)
            continue;
        skip(t, p, " /-");
        if (p >= t.size() || t.at(p).toUpper() != QLatin1Char('E'))
            continue;
        ++p;
        const int episode = readNumber(t, p, 5);
        if (episode > 0)
            return {season, episode};
    }
    const int st = t.indexOf(QLatin1String("staffel"), 0, Qt::CaseInsensitive);
    if (st < 0)
        return {};
    int season = -1;
    int p = st + 7;
    skip(t, p, " ");
    const int afterWord = p;
    season = readNumber(t, p, 4);                  // "Staffel 2 …"
    if (season < 0) {                              // "2. Staffel …"
        int e = st - 1;
        while (e >= 0 && (t.at(e) == QLatin1Char(' ') || t.at(e) == QLatin1Char('.')))
            --e;
        int b = e;
        while (b >= 0 && isDigit(t.at(b)))
            --b;
        if (b == e || e - b > 4)
            return {};
        season = t.mid(b + 1, e - b).toInt();
        p = afterWord;
    }
    skip(t, p, " ,;:-/(");
    if (QStringView(t).mid(p).startsWith(QLatin1String("folge"), Qt::CaseInsensitive)) {
        p += 5;
        skip(t, p, " ");
        const int episode = readNumber(t, p, 5);
        return episode > 0 ? SeasonEpisode{season, episode} : SeasonEpisode{};
    }
    // "15. Staffel, 188. Die alte Frau" / "3. Staffel, 4. Folge"
    const int episode = readNumber(t, p, 4);
    if (episode > 0 && p < t.size() && t.at(p) == QLatin1Char('.'))
        return {season, episode};
    return {};
}
