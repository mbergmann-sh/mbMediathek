// mbMediathek - Qt6 client for the MediathekView film list
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

enum class Resolution { Low = 0, Normal = 1, High = 2 };

struct Film
{
    enum Flag : quint16 {
        New = 1 << 0,
        AudioDescription = 1 << 1,
        SignLanguage = 1 << 2,
        TrailerTeaser = 1 << 3,
        Livestream = 1 << 4,
        Playlist = 1 << 5,
        BurnedInSubtitles = 1 << 6,
    };

    QString sender;
    QString thema;
    QString title;
    QByteArray description;   // UTF-8 to keep memory low
    QString url;              // normal quality
    QString urlLow;           // possibly compressed "N|rest"
    QString urlHd;            // possibly compressed "N|rest"
    QString urlSubtitle;
    QString website;
    QString geo;              // e.g. "DE-AT-CH"
    qint64 timestamp = 0;     // seconds since epoch (0 = unknown)
    qint32 durationSecs = 0;
    qint32 sizeMb = 0;
    quint16 flags = 0;

    bool has(Flag f) const { return flags & f; }
    void set(Flag f, bool on = true) { if (on) flags |= f; else flags &= ~quint16(f); }

    bool hasHd() const { return !urlHd.isEmpty(); }
    bool hasSubtitle() const { return !urlSubtitle.isEmpty(); }
    QString descriptionText() const { return QString::fromUtf8(description); }

    // Returns the URL for the requested resolution, falling back to normal quality.
    QString urlFor(Resolution r) const;
    // Expand a compressed "N|rest" URL relative to the normal-quality URL.
    static QString expandUrl(const QString &compressed, const QString &base);

    QDateTime dateTime() const;
    QString dateString() const;
    QString timeString() const;
    QString durationString() const;

    // Identity used for merging diff lists and for history/bookmarks.
    QString identityKey() const;
};

struct FilmListMeta
{
    QDateTime created;   // UTC
    QString id;
    bool isValid() const { return created.isValid(); }
    qint64 ageSeconds() const;
    // A diff list is only meaningful if our list was created after 07:00 UTC today.
    bool canUseDiff() const;
};

using FilmVector = QVector<Film>;
