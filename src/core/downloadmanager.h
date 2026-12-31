// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "appsettings.h"
#include "film.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QVector>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QFile;
class QTimer;
class History;

struct DownloadItem
{
    Q_DECLARE_TR_FUNCTIONS(DownloadItem)

public:
    enum class State { Queued, Running, Finished, Failed, Stopped };
    enum class Type { Direct, Ffmpeg };

    int id = 0;
    QString sender, thema, title, url, website, subtitleUrl;
    QByteArray description;
    qint64 filmTimestamp = 0;
    qint32 durationSecs = 0;
    QString targetDir;
    QString fileName;
    QString aboName;           // non-empty for abo downloads
    bool saveSubtitle = false; // fetch the subtitle file after the download
    bool writeInfo = false;    // write a .txt info file next to the film
    Type type = Type::Direct;
    State state = State::Queued;
    QDateTime added;

    // runtime
    int permille = -1;         // progress 0..1000, -1 = unknown
    qint64 bytesDone = 0;
    qint64 bytesTotal = 0;
    qint64 speed = 0;          // bytes/s
    int remainingSecs = -1;
    int retries = 0;           // automatic retries so far
    qint64 retryAt = 0;        // ms since epoch; a queued download waits until then
    qint64 retryBytes = 0;     // bytesDone at the last failure
    QString message;

    QString targetPath() const;
    // ffmpeg writes here until it is done ("Film.part.mp4": it needs to see the real suffix)
    QString ffmpegTempPath() const;
    QString stateText() const;
    bool isActive() const { return state == State::Queued || state == State::Running; }
};

class DownloadManager : public QObject
{
    Q_OBJECT
public:
    DownloadManager(QNetworkAccessManager *nam, const AppSettings *settings, History *aboHistory,
                    QObject *parent = nullptr);
    ~DownloadManager() override;

    int count() const { return int(m_items.size()); }
    const DownloadItem &at(int row) const { return *m_items.at(row); }
    int rowOf(int id) const;

    // Creates a download for the film in the configured resolution. Returns the new id
    // or 0 if a download for the URL already exists.
    int addFilm(const Film &film, Resolution res, const QString &aboName = QString(),
                const QString &subDir = QString(), bool start = true);
    // Fills a download for the film with target folder, file name and options from the
    // settings, without adding it (used by the "Save film" dialog).
    DownloadItem prepareFilm(const Film &film, Resolution res, const QString &aboName = QString(),
                             const QString &subDir = QString()) const;
    // File name for the film in the given resolution according to the settings.
    QString fileNameFor(const Film &film, Resolution res) const;
    int addItem(DownloadItem item, bool start = true);
    bool containsUrl(const QString &url) const;

    void start(int id);
    void stop(int id);
    // Changes folder, file name and options of a download that is not running or finished.
    // A partly downloaded file (.part) is moved along. Returns false if not possible.
    bool edit(int id, const QString &targetDir, const QString &fileName, bool saveSubtitle, bool writeInfo);
    void remove(int id);
    void startAll();
    void stopAll();
    void removeFinished();

    // Failed connections are retried after delaysMs[0], delaysMs[1], …; a download without any
    // progress for stallMs counts as failed.
    void setRetryPolicy(const QVector<int> &delaysMs, int stallMs);

    int runningCount() const;
    int queuedCount() const;
    qint64 totalSpeed() const;

    bool load(const QString &path);
    bool save(const QString &path) const;

signals:
    void itemChanged(int row);
    void itemAdded(int row);
    void itemAboutToBeRemoved(int row);
    void itemRemoved();
    void downloadFinished(int id, bool ok);

private:
    struct Job;
    void schedule();
    void launch(DownloadItem &item);
    void launchDirect(DownloadItem &item, Job &job);
    void launchFfmpeg(DownloadItem &item, Job &job);
    enum class Outcome { Ok, Failed, Retry };   // Retry: failed, but worth another try
    void finishJob(int id, Outcome outcome, QString message); // by value: deletes the job
    void abortJob(Job &job, const QString &message, bool retry);
    void checkStalled();
    void postProcess(DownloadItem &item);
    void writeInfoFile(const DownloadItem &item);
    void fetchSubtitle(const DownloadItem &item);
    void notify(int id);
    void throttleTick();
    void readReply(Job &job, qint64 maxBytes);
    DownloadItem *find(int id);

    QNetworkAccessManager *m_nam;
    const AppSettings *m_settings;
    History *m_aboHistory;
    QVector<DownloadItem *> m_items;
    QHash<int, Job *> m_jobs;
    int m_nextId = 1;
    QTimer *m_throttle = nullptr;
    QTimer *m_watchdog = nullptr;
    QVector<int> m_retryDelays = {5000, 15000, 30000, 60000, 120000};
    int m_stallMs = 60000;
};
