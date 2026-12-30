// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"
#include "filmlistparser.h"

#include <QString>
#include <QStringList>

struct AppSettings
{
    // General
    QString language;  // "" = system, "de", "en"
    QString country = QStringLiteral("DE");   // where the user is, for geo-blocked films
    bool trayIcon = true;           // icon next to the clock
    bool closeToTray = false;       // closing the window keeps the program running
    bool notifications = true;

    // Film list
    QString filmListUrl = QStringLiteral("https://liste.mediathekview.de/Filmliste-akt.xz");
    QString filmListDiffUrl = QStringLiteral("https://liste.mediathekview.de/Filmliste-diff.xz");
    bool autoUpdateOnStart = true;
    int autoUpdateHours = 3;        // while running, 0 = off
    FilmListLoadOptions loadOptions;

    // Programs
    QString playerCommand = QStringLiteral("vlc %f --play-and-exit");
    QString ffmpegPath = QStringLiteral("ffmpeg");
    QString ffmpegArgs = QStringLiteral("-y -i %f -c copy -bsf:a aac_adtstoasc **");
    Resolution resolution = Resolution::High;

    // Downloads
    QString downloadDir;
    QString fileNamePattern = QStringLiteral("%t-%T-%z");
    bool limitFieldLength = true;
    int maxFieldLength = 25;
    int maxParallelDownloads = 2;
    int bandwidthLimitKBs = 0; // 0 = unlimited
    bool downloadSubtitles = false;
    bool writeInfoFile = false;
    bool aboSubfolderPerAbo = true;
    bool showSaveDialog = true;   // "Save film" dialog before creating a download

    // Abos
    bool searchAbosAfterLoad = true;
    bool autoStartAboDownloads = false;

    // Blacklist
    bool blacklistEnabled = true;
    bool blacklistIsWhitelist = false;
    bool blacklistForAbos = false;
    int blacklistMinDurationMin = 0;
    bool hideFutureFilms = false;

    void load();
    void save() const;

    static QString dataDir();            // AppData location, created on demand
    static QString dataFile(const QString &name);
    static QString defaultDownloadDir();
};
