// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QObject>

// In a header of its own because moc stumbles over the raw strings in the .cpp file.
class TstV1 : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    // downloads
    void retryAndResume();
    void giveUp();
    void clientErrorIsFinal();
    void stalledDownload();
    void unusablePartFile();
    void completePartFile();
    void writeError();
    void quitWhileDownloading();
    void ffmpegFailureLeavesNoFile();
    // film list
    void brokenListKeepsCache();
    void unchangedList();
    void brokenDiffFallsBack();
    void fastStart();
    void playerArguments();
    // films
    void episodes_data();
    void episodes();
    void episodeInFileName();
    void placeholdersInTitle();
    void duplicates();
    void geoBlocked_data();
    void geoBlocked();
    void ranks();
    void savedFilters();
    void hitCounts();
    // import
    void importOldVersion();
    void importNewVersion();
    // services
    void audiothek();
    void liveTv();
    void onlineArd();
    void onlineZdf();
    void onlineArte();
    void onlineError();
};
