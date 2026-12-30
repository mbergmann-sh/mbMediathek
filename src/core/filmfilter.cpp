// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmfilter.h"

#include "abo.h"
#include "appsettings.h"
#include "blacklist.h"
#include "filmstore.h"
#include "history.h"
#include "parallel.h"
#include "textmatcher.h"

#include <QDateTime>
#include <QSet>

bool FilmFilter::passesBlacklist(const Film &f, const Context &ctx, bool forAbos)
{
    const AppSettings *s = ctx.settings;
    if (!s || !s->blacklistEnabled)
        return true;
    if (forAbos && !s->blacklistForAbos)
        return true;
    if (s->blacklistMinDurationMin > 0 && f.durationSecs > 0 && f.durationSecs < s->blacklistMinDurationMin * 60
        && !f.has(Film::Livestream))
        return false;
    if (s->hideFutureFilms && f.timestamp > QDateTime::currentSecsSinceEpoch() && !f.has(Film::Livestream))
        return false;
    if (!ctx.blacklist)
        return true;
    const bool hit = ctx.blacklist->matches(f);
    return s->blacklistIsWhitelist ? hit : !hit;
}

QVector<int> FilmFilter::apply(const FilmStore &store, const Context &ctx) const
{
    const TextMatcher matcher(text);
    const qint64 cutoff = days > 0 ? QDateTime::currentSecsSinceEpoch() - qint64(days) * 86400 : 0;
    const FilmVector &films = store.films();
    const int n = int(films.size());

    auto test = [&](const Film &f) -> bool {
        if (!sender.isEmpty() && f.sender != sender)
            return false;
        if (!thema.isEmpty() && f.thema.compare(thema, Qt::CaseInsensitive) != 0)
            return false;
        const bool live = f.has(Film::Livestream);
        if (onlyLivestreams && !live) return false;
        if (hideLivestreams && live) return false;
        if (onlyNew && !f.has(Film::New)) return false;
        if (onlyHd && !f.hasHd()) return false;
        if (onlySubtitles && !f.hasSubtitle()) return false;
        if (hideTrailer && f.has(Film::TrailerTeaser)) return false;
        if (hideAudioDescription && f.has(Film::AudioDescription)) return false;
        if (hideSignLanguage && f.has(Film::SignLanguage)) return false;
        if (cutoff > 0 && !live && f.timestamp != 0 && f.timestamp < cutoff) return false;
        if (minDurationMin > 0 && f.durationSecs > 0 && f.durationSecs < minDurationMin * 60) return false;
        if (maxDurationMin > 0 && f.durationSecs > maxDurationMin * 60) return false;
        if (hideDuplicates && f.has(Film::Duplicate)) return false;
        if (hideGeoBlocked && ctx.settings && f.isGeoBlocked(ctx.settings->country)) return false;
        if (hideSeen && ctx.seen && ctx.seen->contains(f.url)) return false;
        if (onlyBookmarked && ctx.bookmarkedUrls && !ctx.bookmarkedUrls->contains(f.url)) return false;
        if (!matcher.isEmpty()) {
            bool ok = false;
            switch (searchIn) {
            case SearchIn::Title: ok = matcher.matches(f.title); break;
            case SearchIn::Thema: ok = matcher.matches(f.thema); break;
            case SearchIn::ThemaTitle: ok = matcher.matches(f.thema) || matcher.matches(f.title); break;
            case SearchIn::Everything:
                ok = matcher.matches(f.thema) || matcher.matches(f.title) || matcher.matches(f.description);
                break;
            }
            if (!ok)
                return false;
        }
        if (!passesBlacklist(f, ctx))
            return false;
        if (hideAbos && ctx.abos && ctx.abos->match(f) >= 0)
            return false;
        return true;
    };

    // Evaluate in parallel chunks; keep list order.
    QVector<QVector<int>> parts(chunkCount());
    QVector<int> *partData = parts.data();
    parallelChunks(n, [&, partData](int c, int from, int to) {
        QVector<int> out;
        for (int i = from; i < to; ++i)
            if (test(films.at(i)))
                out.push_back(i);
        partData[c] = out;
    });
    QVector<int> result;
    for (const QVector<int> &p : std::as_const(parts))
        result += p;
    return result;
}

namespace {
// Name and member of every on/off option, for saving and loading.
const struct { const char *key; bool FilmFilter::*member; } kFlags[] = {
    {"onlyNew", &FilmFilter::onlyNew},
    {"onlyHd", &FilmFilter::onlyHd},
    {"onlySubtitles", &FilmFilter::onlySubtitles},
    {"onlyLivestreams", &FilmFilter::onlyLivestreams},
    {"hideLivestreams", &FilmFilter::hideLivestreams},
    {"hideSeen", &FilmFilter::hideSeen},
    {"hideAbos", &FilmFilter::hideAbos},
    {"hideTrailer", &FilmFilter::hideTrailer},
    {"hideAudioDescription", &FilmFilter::hideAudioDescription},
    {"hideSignLanguage", &FilmFilter::hideSignLanguage},
    {"onlyBookmarked", &FilmFilter::onlyBookmarked},
    {"hideDuplicates", &FilmFilter::hideDuplicates},
    {"hideGeoBlocked", &FilmFilter::hideGeoBlocked},
};
} // namespace

QJsonObject FilmFilter::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("sender"), sender);
    o.insert(QStringLiteral("thema"), thema);
    o.insert(QStringLiteral("text"), text);
    o.insert(QStringLiteral("searchIn"), int(searchIn));
    o.insert(QStringLiteral("minDuration"), minDurationMin);
    o.insert(QStringLiteral("maxDuration"), maxDurationMin);
    o.insert(QStringLiteral("days"), days);
    for (const auto &f : kFlags)
        if (this->*f.member)
            o.insert(QLatin1String(f.key), true);
    return o;
}

FilmFilter FilmFilter::fromJson(const QJsonObject &o)
{
    FilmFilter f;
    f.sender = o.value(QLatin1String("sender")).toString();
    f.thema = o.value(QLatin1String("thema")).toString();
    f.text = o.value(QLatin1String("text")).toString();
    f.searchIn = SearchIn(qBound(0, o.value(QLatin1String("searchIn")).toInt(), 3));
    f.minDurationMin = o.value(QLatin1String("minDuration")).toInt();
    f.maxDurationMin = o.value(QLatin1String("maxDuration")).toInt();
    f.days = o.value(QLatin1String("days")).toInt();
    for (const auto &flag : kFlags)
        f.*flag.member = o.value(QLatin1String(flag.key)).toBool();
    return f;
}
