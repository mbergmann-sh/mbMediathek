// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmfilter.h"

#include "abo.h"
#include "appsettings.h"
#include "blacklist.h"
#include "filmstore.h"
#include "history.h"
#include "textmatcher.h"

#include <QDateTime>
#include <QSet>
#include <QtConcurrent/QtConcurrentMap>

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

    // Split into chunks and evaluate in parallel; keep list order.
    const int chunks = qMax(1, QThread::idealThreadCount());
    const int chunkSize = (n + chunks - 1) / chunks;
    QVector<QVector<int>> parts(chunks);
    QVector<int> chunkIds(chunks);
    for (int i = 0; i < chunks; ++i)
        chunkIds[i] = i;
    QtConcurrent::blockingMap(chunkIds, [&](int c) {
        const int from = c * chunkSize;
        const int to = qMin(n, from + chunkSize);
        QVector<int> &out = parts[c];
        for (int i = from; i < to; ++i)
            if (test(films.at(i)))
                out.push_back(i);
    });
    QVector<int> result;
    for (const QVector<int> &p : std::as_const(parts))
        result += p;
    return result;
}
