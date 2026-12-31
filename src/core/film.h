// mbMediathek - Qt6 client for the MediathekView film list
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

// Web address stored as UTF-8 (half the memory of a QString). Converts to and from QString.
class Url8
{
public:
    Url8() = default;
    Url8(const QString &s) : m_data(s.toUtf8()) {}
    explicit Url8(const QByteArray &utf8) : m_data(utf8) {}
    bool isEmpty() const { return m_data.isEmpty(); }
    QString toString() const { return QString::fromUtf8(m_data); }
    operator QString() const { return toString(); }
    const QByteArray &bytes() const { return m_data; }
    friend bool operator==(const Url8 &a, const Url8 &b) { return a.m_data == b.m_data; }
    friend bool operator!=(const Url8 &a, const Url8 &b) { return a.m_data != b.m_data; }
    friend bool operator==(const QString &a, const Url8 &b) { return a.toUtf8() == b.m_data; }
    friend bool operator==(const Url8 &a, const QString &b) { return b == a; }

private:
    QByteArray m_data;
};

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
        Audio = 1 << 8,            // podcast or radio programme
        Duplicate = 1 << 7,        // same URLs as another film (set by FilmStore)
    };

    QString sender;
    QString thema;
    QString title;
    QByteArray description;   // UTF-8 to keep memory low
    Url8 url;                 // normal quality
    Url8 urlLow;              // possibly compressed "N|rest"
    Url8 urlHd;               // possibly compressed "N|rest"
    Url8 urlSubtitle;
    Url8 website;
    QString geo;              // e.g. "DE-AT-CH"
    qint64 timestamp = 0;     // seconds since epoch (0 = unknown)
    qint32 durationSecs = 0;
    qint32 sizeMb = 0;
    qint32 episode = 0;       // 0 = unknown
    qint16 season = 0;
    quint16 flags = 0;

    bool has(Flag f) const { return flags & f; }
    void set(Flag f, bool on = true) { if (on) flags |= f; else flags &= ~quint16(f); }

    bool hasHd() const { return !urlHd.isEmpty(); }
    bool hasSubtitle() const { return !urlSubtitle.isEmpty(); }
    QString descriptionText() const { return QString::fromUtf8(description); }

    // "S01E05" or empty
    QString episodeString() const;
    // True if the film can presumably not be played in the country ("DE", "AT", "CH", "EU" or
    // another code). Films without a geo entry can be played everywhere.
    bool isGeoBlocked(const QString &country) const;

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
