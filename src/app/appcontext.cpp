// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "appcontext.h"

#include "mvimport.h"
#include "parallel.h"
#include "programs.h"

#include <QTimer>
#include <algorithm>

AppContext::AppContext(QObject *parent)
    : QObject(parent),
      seen(AppSettings::dataFile(QStringLiteral("history-seen.txt"))),
      aboHistory(AppSettings::dataFile(QStringLiteral("history-abo.txt"))),
      loader(&nam, &store),
      downloads(&nam, &settings, &aboHistory)
{
    settings.load();
    auto save = [this] { scheduleSave(); };
    connect(&blacklist, &Blacklist::changed, this, save);
    connect(&abos, &AboList::changed, this, save);
    connect(&bookmarks, &Bookmarks::changed, this, save);
    connect(&filters, &SavedFilters::changed, this, save);
    connect(&seen, &History::changed, this, save);
    connect(&aboHistory, &History::changed, this, save);
    connect(&downloads, &DownloadManager::itemAdded, this, save);
    connect(&downloads, &DownloadManager::itemRemoved, this, save);
    connect(&downloads, &DownloadManager::downloadFinished, this, save);
}

void AppContext::loadAll()
{
    blacklist.load(AppSettings::dataFile(QStringLiteral("blacklist.json")));
    abos.load(AppSettings::dataFile(QStringLiteral("abos.json")));
    bookmarks.load(AppSettings::dataFile(QStringLiteral("bookmarks.json")));
    filters.load(AppSettings::dataFile(QStringLiteral("filters.json")));
    seen.load();
    aboHistory.load();
    downloads.load(AppSettings::dataFile(QStringLiteral("downloads.json")));
    m_savePending = false;
}

void AppContext::saveAll()
{
    m_savePending = false;
    settings.save();
    blacklist.save(AppSettings::dataFile(QStringLiteral("blacklist.json")));
    abos.save(AppSettings::dataFile(QStringLiteral("abos.json")));
    bookmarks.save(AppSettings::dataFile(QStringLiteral("bookmarks.json")));
    filters.save(AppSettings::dataFile(QStringLiteral("filters.json")));
    seen.save();
    aboHistory.save();
    downloads.save(AppSettings::dataFile(QStringLiteral("downloads.json")));
}

void AppContext::scheduleSave()
{
    if (m_savePending)
        return;
    m_savePending = true;
    QTimer::singleShot(2000, this, [this] {
        if (m_savePending)
            saveAll();
    });
}

QSet<QString> AppContext::bookmarkedUrls() const
{
    QSet<QString> s;
    for (const Bookmark &b : bookmarks.items())
        s.insert(b.url);
    return s;
}

FilmFilter::Context AppContext::filterContext(const QSet<QString> *bm) const
{
    FilmFilter::Context ctx;
    ctx.blacklist = &blacklist;
    ctx.seen = &seen;
    ctx.abos = &abos;
    ctx.settings = &settings;
    ctx.bookmarkedUrls = bm;
    return ctx;
}

int AppContext::searchAbos()
{
    if (abos.size() == 0)
        return 0;
    // Matching looks at every film: use all processor cores.
    const FilmFilter::Context ctx = filterContext();
    const FilmVector &films = store.films();
    QVector<QVector<QPair<int, int>>> hits(chunkCount()); // film, subscription
    parallelChunks(int(films.size()), [&](int chunk, int from, int to) {
        for (int i = from; i < to; ++i) {
            const int abo = abos.match(films.at(i));
            if (abo >= 0 && FilmFilter::passesBlacklist(films.at(i), ctx, true))
                hits[chunk].append({i, abo});
        }
    });
    int added = 0;
    QSet<int> used;
    for (const auto &part : std::as_const(hits)) {
        for (const auto &[film, aboIndex] : part) {
            const Film &f = films.at(film);
            // Whatever the quality: a film that has been downloaded once is done.
            bool known = false;
            for (Resolution r : {Resolution::High, Resolution::Normal, Resolution::Low})
                known = known || aboHistory.contains(f.urlFor(r)) || downloads.containsUrl(f.urlFor(r));
            if (known)
                continue;
            const Abo &abo = abos.at(aboIndex);
            const bool start = settings.autoStartAboDownloads && !abo.noAutoStart;
            if (downloads.addFilm(f, settings.resolution, abo.name.isEmpty() ? f.thema : abo.name, abo.subDir, start) > 0) {
                ++added;
                used.insert(aboIndex);
            }
        }
    }
    if (!used.isEmpty())
        abos.setLastDownload(used, QDate::currentDate());
    return added;
}

AppContext::ImportCount AppContext::importData(const MvImport &data)
{
    ImportCount n;
    QVector<Abo> newAbos;
    auto same = [](const Abo &a, const Abo &b) {
        return a.sender == b.sender && a.thema == b.thema && a.title == b.title && a.themaTitle == b.themaTitle
            && a.irgendwo == b.irgendwo && a.durationMin == b.durationMin && a.durationIsMinimum == b.durationIsMinimum;
    };
    for (const Abo &a : data.abos) {
        auto isSame = [&](const Abo &b) { return same(a, b); };
        if (std::none_of(abos.abos().cbegin(), abos.abos().cend(), isSame)
            && std::none_of(newAbos.cbegin(), newAbos.cend(), isSame))
            newAbos.append(a);
    }
    if (!newAbos.isEmpty())
        abos.addAll(newAbos);
    n.abos = int(newAbos.size());
    QVector<BlacklistRule> rules = blacklist.rules();
    for (const BlacklistRule &r : data.rules)
        if (!rules.contains(r))
            rules.append(r);
    n.rules = int(rules.size() - blacklist.rules().size());
    if (n.rules > 0)
        blacklist.setRules(rules);
    n.seen = seen.addAll(data.seen);
    n.aboHistory = aboHistory.addAll(data.aboHistory);
    return n;
}

bool AppContext::play(const Film &film, Resolution res, QString *error)
{
    const bool ok = Programs::startPlayer(settings.playerCommand, film.urlFor(res), error);
    if (ok)
        seen.add(film.url, film.thema + QStringLiteral(" - ") + film.title);
    return ok;
}

int AppContext::download(const Film &film, Resolution res, bool start)
{
    return downloads.addFilm(film, res, QString(), QString(), start);
}
