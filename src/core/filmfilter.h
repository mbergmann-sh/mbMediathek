// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QJsonObject>
#include <QVector>

class FilmStore;
class Blacklist;
class History;
class AboList;
struct AppSettings;

struct FilmFilter
{
    enum class SearchIn { ThemaTitle, Title, Thema, Everything };

    QString sender;            // empty = all
    QString thema;             // empty = all
    QString text;              // TextMatcher syntax
    SearchIn searchIn = SearchIn::ThemaTitle;
    int minDurationMin = 0;
    int maxDurationMin = 0;    // 0 = unlimited
    int days = 0;              // 0 = all
    bool onlyNew = false;
    bool onlyHd = false;
    bool onlySubtitles = false;
    bool onlyLivestreams = false;
    bool hideLivestreams = false;
    bool hideSeen = false;
    bool hideAbos = false;
    bool hideTrailer = false;
    bool hideAudioDescription = false;
    bool hideSignLanguage = false;
    bool onlyBookmarked = false;
    bool hideDuplicates = false;
    bool hideGeoBlocked = false;   // for AppSettings::country

    QJsonObject toJson() const;
    static FilmFilter fromJson(const QJsonObject &o);

    struct Context
    {
        const Blacklist *blacklist = nullptr;
        const History *seen = nullptr;
        const AboList *abos = nullptr;
        const AppSettings *settings = nullptr;
        const QSet<QString> *bookmarkedUrls = nullptr;
    };

    // Returns the indexes of all matching films, in list order.
    QVector<int> apply(const FilmStore &store, const Context &ctx) const;

    // Blacklist decision (incl. whitelist mode, min. duration, future films).
    static bool passesBlacklist(const Film &f, const Context &ctx, bool forAbos = false);
};
