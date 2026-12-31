// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "appsettings.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

QString AppSettings::dataDir()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.mbMediathek");
    QDir().mkpath(dir);
    return dir;
}

QString AppSettings::dataFile(const QString &name)
{
    return dataDir() + QLatin1Char('/') + name;
}

QString AppSettings::defaultDownloadDir()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty())
        base = QDir::homePath();
    return base + QStringLiteral("/MediathekView");
}

void AppSettings::load()
{
    QSettings s;
    const AppSettings d;
    language = s.value(QStringLiteral("general/language")).toString();
    country = s.value(QStringLiteral("general/country"), d.country).toString();
    trayIcon = s.value(QStringLiteral("general/trayIcon"), d.trayIcon).toBool();
    closeToTray = s.value(QStringLiteral("general/closeToTray"), d.closeToTray).toBool();
    notifications = s.value(QStringLiteral("general/notifications"), d.notifications).toBool();
    s.beginGroup(QStringLiteral("filmlist"));
    filmListUrl = s.value(QStringLiteral("url"), d.filmListUrl).toString();
    filmListDiffUrl = s.value(QStringLiteral("diffUrl"), d.filmListDiffUrl).toString();
    autoUpdateOnStart = s.value(QStringLiteral("autoUpdate"), d.autoUpdateOnStart).toBool();
    autoUpdateHours = qBound(0, s.value(QStringLiteral("autoUpdateHours"), d.autoUpdateHours).toInt(), 48);
    loadOptions.loadTrailer = s.value(QStringLiteral("loadTrailer"), true).toBool();
    loadOptions.loadAudioDescription = s.value(QStringLiteral("loadAudioDescription"), true).toBool();
    loadOptions.loadSignLanguage = s.value(QStringLiteral("loadSignLanguage"), true).toBool();
    loadOptions.loadLivestreams = s.value(QStringLiteral("loadLivestreams"), true).toBool();
    loadOptions.days = s.value(QStringLiteral("days"), 0).toInt();
    const QStringList ex = s.value(QStringLiteral("excludedSenders")).toStringList();
    loadOptions.excludedSenders = QSet<QString>(ex.begin(), ex.end());
    s.endGroup();

    s.beginGroup(QStringLiteral("programs"));
    playerCommand = s.value(QStringLiteral("player"), d.playerCommand).toString();
    ffmpegPath = s.value(QStringLiteral("ffmpegPath"), d.ffmpegPath).toString();
    ffmpegArgs = s.value(QStringLiteral("ffmpegArgs"), d.ffmpegArgs).toString();
    resolution = Resolution(qBound(0, s.value(QStringLiteral("resolution"), int(d.resolution)).toInt(), 2));
    s.endGroup();

    s.beginGroup(QStringLiteral("downloads"));
    downloadDir = s.value(QStringLiteral("dir"), defaultDownloadDir()).toString();
    fileNamePattern = s.value(QStringLiteral("pattern"), d.fileNamePattern).toString();
    limitFieldLength = s.value(QStringLiteral("limitFieldLength"), d.limitFieldLength).toBool();
    maxFieldLength = s.value(QStringLiteral("maxFieldLength"), d.maxFieldLength).toInt();
    maxParallelDownloads = qMax(1, s.value(QStringLiteral("parallel"), d.maxParallelDownloads).toInt());
    bandwidthLimitKBs = s.value(QStringLiteral("bandwidth"), 0).toInt();
    downloadSubtitles = s.value(QStringLiteral("subtitles"), d.downloadSubtitles).toBool();
    writeInfoFile = s.value(QStringLiteral("infoFile"), d.writeInfoFile).toBool();
    aboSubfolderPerAbo = s.value(QStringLiteral("aboSubfolder"), d.aboSubfolderPerAbo).toBool();
    showSaveDialog = s.value(QStringLiteral("showSaveDialog"), d.showSaveDialog).toBool();
    s.endGroup();

    s.beginGroup(QStringLiteral("abos"));
    searchAbosAfterLoad = s.value(QStringLiteral("searchAfterLoad"), d.searchAbosAfterLoad).toBool();
    autoStartAboDownloads = s.value(QStringLiteral("autoStart"), d.autoStartAboDownloads).toBool();
    s.endGroup();

    s.beginGroup(QStringLiteral("blacklist"));
    blacklistEnabled = s.value(QStringLiteral("enabled"), d.blacklistEnabled).toBool();
    blacklistIsWhitelist = s.value(QStringLiteral("whitelist"), d.blacklistIsWhitelist).toBool();
    blacklistForAbos = s.value(QStringLiteral("forAbos"), d.blacklistForAbos).toBool();
    blacklistMinDurationMin = s.value(QStringLiteral("minDuration"), 0).toInt();
    hideFutureFilms = s.value(QStringLiteral("hideFuture"), d.hideFutureFilms).toBool();
    s.endGroup();
}

void AppSettings::save() const
{
    QSettings s;
    s.setValue(QStringLiteral("general/language"), language);
    s.setValue(QStringLiteral("general/country"), country);
    s.setValue(QStringLiteral("general/trayIcon"), trayIcon);
    s.setValue(QStringLiteral("general/closeToTray"), closeToTray);
    s.setValue(QStringLiteral("general/notifications"), notifications);
    s.beginGroup(QStringLiteral("filmlist"));
    s.setValue(QStringLiteral("url"), filmListUrl);
    s.setValue(QStringLiteral("diffUrl"), filmListDiffUrl);
    s.setValue(QStringLiteral("autoUpdate"), autoUpdateOnStart);
    s.setValue(QStringLiteral("autoUpdateHours"), autoUpdateHours);
    s.setValue(QStringLiteral("loadTrailer"), loadOptions.loadTrailer);
    s.setValue(QStringLiteral("loadAudioDescription"), loadOptions.loadAudioDescription);
    s.setValue(QStringLiteral("loadSignLanguage"), loadOptions.loadSignLanguage);
    s.setValue(QStringLiteral("loadLivestreams"), loadOptions.loadLivestreams);
    s.setValue(QStringLiteral("days"), loadOptions.days);
    s.setValue(QStringLiteral("excludedSenders"), QStringList(loadOptions.excludedSenders.begin(), loadOptions.excludedSenders.end()));
    s.endGroup();

    s.beginGroup(QStringLiteral("programs"));
    s.setValue(QStringLiteral("player"), playerCommand);
    s.setValue(QStringLiteral("ffmpegPath"), ffmpegPath);
    s.setValue(QStringLiteral("ffmpegArgs"), ffmpegArgs);
    s.setValue(QStringLiteral("resolution"), int(resolution));
    s.endGroup();

    s.beginGroup(QStringLiteral("downloads"));
    s.setValue(QStringLiteral("dir"), downloadDir);
    s.setValue(QStringLiteral("pattern"), fileNamePattern);
    s.setValue(QStringLiteral("limitFieldLength"), limitFieldLength);
    s.setValue(QStringLiteral("maxFieldLength"), maxFieldLength);
    s.setValue(QStringLiteral("parallel"), maxParallelDownloads);
    s.setValue(QStringLiteral("bandwidth"), bandwidthLimitKBs);
    s.setValue(QStringLiteral("subtitles"), downloadSubtitles);
    s.setValue(QStringLiteral("infoFile"), writeInfoFile);
    s.setValue(QStringLiteral("aboSubfolder"), aboSubfolderPerAbo);
    s.setValue(QStringLiteral("showSaveDialog"), showSaveDialog);
    s.endGroup();

    s.beginGroup(QStringLiteral("abos"));
    s.setValue(QStringLiteral("searchAfterLoad"), searchAbosAfterLoad);
    s.setValue(QStringLiteral("autoStart"), autoStartAboDownloads);
    s.endGroup();

    s.beginGroup(QStringLiteral("blacklist"));
    s.setValue(QStringLiteral("enabled"), blacklistEnabled);
    s.setValue(QStringLiteral("whitelist"), blacklistIsWhitelist);
    s.setValue(QStringLiteral("forAbos"), blacklistForAbos);
    s.setValue(QStringLiteral("minDuration"), blacklistMinDurationMin);
    s.setValue(QStringLiteral("hideFuture"), hideFutureFilms);
    s.endGroup();
}
