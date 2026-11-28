// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QObject>
#include <QStringList>

// Holds the loaded film list.
class FilmStore : public QObject
{
    Q_OBJECT
public:
    explicit FilmStore(QObject *parent = nullptr);

    const FilmVector &films() const { return m_films; }
    const Film &at(int i) const { return m_films.at(i); }
    int size() const { return int(m_films.size()); }
    const FilmListMeta &meta() const { return m_meta; }

    void replace(FilmVector &&films, const FilmListMeta &meta);
    // Merge a diff list: entries with the same identity are replaced, others added.
    void mergeDiff(FilmVector &&diff, const FilmListMeta &meta);

    QStringList senders() const { return m_senders; }
    QStringList themen(const QString &sender) const;

    // Find a film by its normal/low/HD URL (used for bookmarks/downloads). Returns -1 if absent.
    int indexOfUrl(const QString &url) const;
    int indexOfIdentity(const QString &key) const;

    bool needsUpdate() const;

signals:
    void changed();

private:
    void rebuildIndexes();

    FilmVector m_films;
    FilmListMeta m_meta;
    QStringList m_senders;
    QHash<QString, int> m_urlIndex;
};

// German-aware, case-insensitive sort used for lists in the UI.
bool germanLess(const QString &a, const QString &b);
