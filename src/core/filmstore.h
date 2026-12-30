// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QHash>
#include <QObject>
#include <QStringList>

// The film list together with everything derived from it. Building it takes a second or two for
// a full list, so FilmListLoader does it in a worker thread and hands over the finished data.
struct FilmData
{
    FilmVector films;
    FilmListMeta meta;
    QStringList senders;               // sorted
    QStringList themen;                // of all channels, sorted
    QHash<QByteArray, int> urlIndex;   // normal-quality URL -> film
    // Position of each film when sorted by the text (equal texts have equal ranks).
    QVector<int> rankSender, rankThema, rankTitle;

    // Merge a diff list: entries with the same identity are replaced, others added.
    static FilmVector merge(const FilmVector &base, const FilmVector &diff);
    // Derives all indexes and marks duplicates. Thread-safe, blocking.
    static FilmData build(FilmVector &&films, const FilmListMeta &meta);
};

class FilmStore : public QObject
{
    Q_OBJECT
public:
    explicit FilmStore(QObject *parent = nullptr);

    const FilmVector &films() const { return m_d.films; }
    const Film &at(int i) const { return m_d.films.at(i); }
    int size() const { return int(m_d.films.size()); }
    const FilmListMeta &meta() const { return m_d.meta; }
    const FilmData &data() const { return m_d; }

    void setData(FilmData &&data);
    // Synchronous variants of the above (tests, small lists).
    void replace(FilmVector &&films, const FilmListMeta &meta);
    void mergeDiff(FilmVector &&diff, const FilmListMeta &meta);

    QStringList senders() const { return m_d.senders; }
    QStringList themen(const QString &sender) const;

    // Find a film by its normal-quality URL (fast). With anyQuality the low/HD URLs are searched,
    // too, which has to look at every film. Returns -1 if absent.
    int indexOfUrl(const QString &url, bool anyQuality = false) const;

    bool needsUpdate(int maxAgeHours = 3) const;

signals:
    // Film indexes are still valid here but not after changed().
    void aboutToChange();
    void changed();

private:
    FilmData m_d;
};

bool germanLess(const QString &a, const QString &b);
