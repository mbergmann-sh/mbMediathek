// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmstore.h"

#include "parallel.h"

#include <QCollator>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <functional>
#include <vector>

bool germanLess(const QString &a, const QString &b)
{
    static thread_local QCollator coll = [] {
        QCollator c(QLocale(QLocale::German, QLocale::Germany));
        c.setCaseSensitivity(Qt::CaseInsensitive);
        c.setNumericMode(true);
        return c;
    }();
    return coll.compare(a, b) < 0;
}

namespace {

// Upper/lower case is the same and umlauts sort like their base letter (much faster than QCollator).
char16_t sortChar(QChar c)
{
    if (c.unicode() < 0x80)
        return c >= QLatin1Char('A') && c <= QLatin1Char('Z') ? char16_t(c.unicode() + 32) : c.unicode();
    switch (c.unicode()) {
    case 0xC4: case 0xE4: return 'a';
    case 0xD6: case 0xF6: return 'o';
    case 0xDC: case 0xFC: return 'u';
    case 0xDF: return 's';
    }
    return c.toCaseFolded().unicode();
}

bool sortLess(const QString &a, const QString &b)
{
    const qsizetype n = qMin(a.size(), b.size());
    for (qsizetype i = 0; i < n; ++i)
        if (const char16_t x = sortChar(a.at(i)), y = sortChar(b.at(i)); x != y)
            return x < y;
    return a.size() < b.size();
}

struct SortKey
{
    quint64 prefix;   // first four case-folded UTF-16 units
    int index;
};

// Sorts all films by a text (case-insensitive) on all cores and returns the rank of each film.
QVector<int> computeRanks(const FilmVector &films, QString Film::*field)
{
    const int n = int(films.size());
    std::vector<SortKey> keys(static_cast<size_t>(n));
    auto less = [&films, field](const SortKey &a, const SortKey &b) {
        if (a.prefix != b.prefix)
            return a.prefix < b.prefix;
        return sortLess(films.at(a.index).*field, films.at(b.index).*field);
    };
    std::vector<std::pair<int, int>> runs(static_cast<size_t>(chunkCount()));
    parallelChunks(n, [&](int c, int from, int to) {
        for (int i = from; i < to; ++i) {
            const QString &s = films.at(i).*field;
            quint64 p = 0;
            for (int k = 0; k < 4; ++k)
                p = (p << 16) | (k < s.size() ? sortChar(s.at(k)) : 0);
            keys[size_t(i)] = {p, i};
        }
        std::sort(keys.begin() + from, keys.begin() + to, less);
        runs[size_t(c)] = {from, to};
    });
    // Merge neighbouring runs until one is left.
    while (runs.size() > 1) {
        const int pairs = int(runs.size() / 2);
        parallelChunks(pairs, [&](int, int from, int to) {
            for (int i = from; i < to; ++i) {
                const auto &a = runs[size_t(2 * i)], &b = runs[size_t(2 * i + 1)];
                std::inplace_merge(keys.begin() + a.first, keys.begin() + b.first, keys.begin() + b.second, less);
            }
        });
        std::vector<std::pair<int, int>> next;
        for (int i = 0; i < pairs; ++i)
            next.push_back({runs[size_t(2 * i)].first, runs[size_t(2 * i + 1)].second});
        if (runs.size() % 2)
            next.push_back(runs.back());
        runs = std::move(next);
    }
    QVector<int> rank(n);
    int r = 0;
    for (int i = 0; i < n; ++i) {
        if (i > 0 && less(keys[size_t(i - 1)], keys[size_t(i)]))
            r = i;
        rank[keys[size_t(i)].index] = r;
    }
    return rank;
}

QStringList collectThemen(const FilmVector &films, const QString &sender)
{
    QSet<QString> seen;
    QStringList out;
    const QChar *last = nullptr;
    for (const Film &f : films) {
        if (!sender.isEmpty() && f.sender != sender)
            continue;
        if (f.thema.constData() == last)
            continue; // same shared string as the film before
        last = f.thema.constData();
        const QString key = f.thema.toLower();
        if (!seen.contains(key)) {
            seen.insert(key);
            out.append(f.thema);
        }
    }
    std::sort(out.begin(), out.end(), germanLess);
    return out;
}

// ARD and ZDF list many films of the other channels again; prefer the original channel.
bool isCollector(const Film &f)
{
    return f.sender == QLatin1String("ARD") || f.sender == QLatin1String("ZDF");
}

} // namespace

FilmVector FilmData::merge(const FilmVector &base, const FilmVector &diff)
{
    QSet<QString> keys;
    keys.reserve(diff.size());
    QSet<QByteArray> urls;   // cheap pre-check, avoids building a key for every film
    for (const Film &f : diff) {
        keys.insert(f.identityKey());
        urls.insert(f.url.bytes());
    }
    FilmVector merged;
    merged.reserve(base.size() + diff.size());
    for (const Film &f : base) {
        if (!urls.contains(f.url.bytes()) || !keys.contains(f.identityKey()))
            merged.push_back(f);
    }
    merged += diff;
    return merged;
}

FilmData FilmData::build(FilmVector &&films, const FilmListMeta &meta)
{
    FilmData d;
    d.films = std::move(films);
    d.meta = meta;
    QSet<QString> senders;
    d.urlIndex.reserve(d.films.size());
    Film *all = d.films.data();
    const int n = int(d.films.size());
    for (int i = 0; i < n; ++i) {
        Film &f = all[i];
        senders.insert(f.sender);
        f.set(Film::Duplicate, false);
        const auto it = d.urlIndex.find(f.url.bytes());
        if (it == d.urlIndex.end()) {
            d.urlIndex.insert(f.url.bytes(), i);
            continue;
        }
        Film &first = all[it.value()];
        const bool same = !f.url.isEmpty() && !f.has(Film::Livestream) && !first.has(Film::Livestream)
            && f.urlHd == first.urlHd && f.urlLow == first.urlLow;
        if (same && !(isCollector(first) && !isCollector(f))) {
            f.set(Film::Duplicate);
        } else {
            if (same)
                first.set(Film::Duplicate);
            it.value() = i;
        }
    }
    d.senders = QStringList(senders.begin(), senders.end());
    std::sort(d.senders.begin(), d.senders.end(), germanLess);
    d.themen = collectThemen(d.films, QString());
    d.rankSender = computeRanks(d.films, &Film::sender);
    d.rankThema = computeRanks(d.films, &Film::thema);
    d.rankTitle = computeRanks(d.films, &Film::title);
    return d;
}

FilmStore::FilmStore(QObject *parent) : QObject(parent) {}

void FilmStore::setData(FilmData &&data)
{
    emit aboutToChange();
    m_d = std::move(data);
    emit changed();
}

void FilmStore::replace(FilmVector &&films, const FilmListMeta &meta)
{
    setData(FilmData::build(std::move(films), meta));
}

void FilmStore::mergeDiff(FilmVector &&diff, const FilmListMeta &meta)
{
    setData(FilmData::build(FilmData::merge(m_d.films, diff), meta.isValid() ? meta : m_d.meta));
}

QStringList FilmStore::themen(const QString &sender) const
{
    return sender.isEmpty() ? m_d.themen : collectThemen(m_d.films, sender);
}

int FilmStore::indexOfUrl(const QString &url, bool anyQuality) const
{
    const int i = m_d.urlIndex.value(url.toUtf8(), -1);
    if (i >= 0 || !anyQuality)
        return i;
    for (int k = 0; k < size(); ++k) {
        const Film &f = at(k);
        if (f.urlFor(Resolution::High) == url || f.urlFor(Resolution::Low) == url)
            return k;
    }
    return -1;
}

bool FilmStore::needsUpdate(int maxAgeHours) const
{
    // MediathekView updates automatically if the list is older than 3 hours.
    return m_d.films.isEmpty() || m_d.meta.ageSeconds() > qint64(maxAgeHours) * 3600;
}
