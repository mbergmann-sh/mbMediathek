// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "appcontext.h"

#include "programs.h"

#include <QTimer>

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
    const FilmFilter::Context ctx = filterContext();
    int added = 0;
    for (const Film &f : store.films()) {
        const int ai = abos.match(f);
        if (ai < 0)
            continue;
        if (!FilmFilter::passesBlacklist(f, ctx, true))
            continue;
        const QString url = f.urlFor(settings.resolution);
        if (aboHistory.contains(url) || aboHistory.contains(f.url) || downloads.containsUrl(url))
            continue;
        const Abo &abo = abos.at(ai);
        const bool start = settings.autoStartAboDownloads && !abo.noAutoStart;
        if (downloads.addFilm(f, settings.resolution, abo.name.isEmpty() ? f.thema : abo.name, abo.subDir, start) > 0) {
            ++added;
            abos.setLastDownload(ai, QDate::currentDate());
        }
    }
    emit abosSearched(added);
    return added;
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
