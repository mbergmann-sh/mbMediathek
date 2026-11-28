// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "appsettings.h"
#include "film.h"
#include "filmlistparser.h"

#include <QFile>
#include <QObject>
#include <QPointer>
#include <atomic>
#include <functional>
#include <memory>

class FilmStore;
class QNetworkAccessManager;
class QNetworkReply;

struct FilmListParseResult
{
    bool ok = false;
    QString error;
    FilmVector films;
    FilmListMeta meta;
    qint64 total = 0;
};

class FilmListLoader : public QObject
{
    Q_OBJECT
public:
    FilmListLoader(QNetworkAccessManager *nam, FilmStore *store, QObject *parent = nullptr);
    ~FilmListLoader() override;

    // Parse a local file (.xz or plain .json). Thread-safe, blocking.
    static FilmListParseResult parseFile(const QString &path, const FilmListLoadOptions &opts,
                                         const std::function<void(int)> &progress = {},
                                         const std::atomic_bool *cancel = nullptr);
    // Parse an in-memory buffer (compressed or not).
    static FilmListParseResult parseData(const QByteArray &data, const FilmListLoadOptions &opts);

    static QString cacheFullPath();
    static QString cacheDiffPath();

    bool isBusy() const { return m_busy; }

public slots:
    // Load the cached list from disk (full list + newer diff, if any).
    void loadCached(const FilmListLoadOptions &opts);
    // Update from the network: diff if possible, otherwise the full list.
    void update(const AppSettings &settings, bool forceFull);
    // Load from a user-supplied file path or URL (replaces the list).
    void loadFrom(const QString &fileOrUrl, const FilmListLoadOptions &opts);
    void cancel();

signals:
    void progress(const QString &text, int percent);
    void finished(bool ok, const QString &message);

private:
    enum class Mode { Full, Diff, Custom };
    void download(const QString &url, const QString &target, Mode mode);
    void parseAsync(const QString &path, Mode mode, bool deleteAfter = false);
    void applyResult(FilmListParseResult &&res, Mode mode);
    void done(bool ok, const QString &msg);

    QNetworkAccessManager *m_nam;
    FilmStore *m_store;
    FilmListLoadOptions m_opts;
    QString m_fullUrl;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QFile> m_file;
    std::shared_ptr<std::atomic_bool> m_cancel;
    bool m_busy = false;
    bool m_fromCache = false;
};
