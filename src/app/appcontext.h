// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "abo.h"
#include "appsettings.h"
#include "blacklist.h"
#include "bookmarks.h"
#include "downloadmanager.h"
#include "filmfilter.h"
#include "filmlistloader.h"
#include "filmstore.h"
#include "history.h"
#include "savedfilters.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>

// Owns all application state shared by the widgets.
class MvImport;

class AppContext : public QObject
{
    Q_OBJECT
public:
    explicit AppContext(QObject *parent = nullptr);

    AppSettings settings;
    QNetworkAccessManager nam;
    FilmStore store;
    Blacklist blacklist;
    AboList abos;
    Bookmarks bookmarks;
    SavedFilters filters;
    History seen;
    History aboHistory;
    FilmListLoader loader;
    DownloadManager downloads;

    QSet<QString> bookmarkedUrls() const;
    FilmFilter::Context filterContext(const QSet<QString> *bookmarks = nullptr) const;

    void loadAll();
    void saveAll();

    // Creates downloads for all films matching an abo. Returns the number of new downloads.
    int searchAbos();

    struct ImportCount
    {
        int abos = 0, rules = 0, seen = 0, aboHistory = 0;
    };
    // Adds everything that does not exist yet. Returns the number of new entries.
    ImportCount importData(const MvImport &data);

    // Convenience actions used by several tabs.
    bool play(const Film &film, Resolution res, QString *error);
    int download(const Film &film, Resolution res, bool start = true);

private:
    void scheduleSave();
    bool m_savePending = false;
};
