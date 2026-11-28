// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmstore.h"

#include <QCollator>
#include <QHash>
#include <QSet>
#include <algorithm>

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

FilmStore::FilmStore(QObject *parent) : QObject(parent) {}

void FilmStore::replace(FilmVector &&films, const FilmListMeta &meta)
{
    m_films = std::move(films);
    m_meta = meta;
    rebuildIndexes();
    emit changed();
}

void FilmStore::mergeDiff(FilmVector &&diff, const FilmListMeta &meta)
{
    QSet<QString> keys;
    keys.reserve(diff.size());
    for (const Film &f : diff)
        keys.insert(f.identityKey());
    FilmVector merged;
    merged.reserve(m_films.size() + diff.size());
    for (Film &f : m_films) {
        if (!keys.contains(f.identityKey()))
            merged.push_back(std::move(f));
    }
    for (Film &f : diff)
        merged.push_back(std::move(f));
    m_films = std::move(merged);
    if (meta.isValid())
        m_meta = meta;
    rebuildIndexes();
    emit changed();
}

void FilmStore::rebuildIndexes()
{
    QSet<QString> senders;
    m_urlIndex.clear();
    m_urlIndex.reserve(m_films.size());
    for (int i = 0; i < m_films.size(); ++i) {
        const Film &f = m_films.at(i);
        senders.insert(f.sender);
        m_urlIndex.insert(f.url, i);
    }
    m_senders = QStringList(senders.begin(), senders.end());
    std::sort(m_senders.begin(), m_senders.end(), germanLess);
}

QStringList FilmStore::themen(const QString &sender) const
{
    QSet<QString> seen;
    QStringList out;
    for (const Film &f : m_films) {
        if (!sender.isEmpty() && f.sender != sender)
            continue;
        const QString key = f.thema.toLower();
        if (!seen.contains(key)) {
            seen.insert(key);
            out.append(f.thema);
        }
    }
    std::sort(out.begin(), out.end(), germanLess);
    return out;
}

int FilmStore::indexOfUrl(const QString &url) const
{
    auto it = m_urlIndex.constFind(url);
    if (it != m_urlIndex.cend())
        return it.value();
    for (int i = 0; i < m_films.size(); ++i) {
        const Film &f = m_films.at(i);
        if (f.urlFor(Resolution::High) == url || f.urlFor(Resolution::Low) == url)
            return i;
    }
    return -1;
}

int FilmStore::indexOfIdentity(const QString &key) const
{
    for (int i = 0; i < m_films.size(); ++i) {
        if (m_films.at(i).identityKey() == key)
            return i;
    }
    return -1;
}

bool FilmStore::needsUpdate() const
{
    // MediathekView updates automatically if the list is older than 3 hours.
    return m_films.isEmpty() || m_meta.ageSeconds() > 3 * 3600;
}
