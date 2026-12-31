// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "appsettings.h"
#include "film.h"
#include "filmlistparser.h"
#include "filmstore.h"

#include <QFile>
#include <QObject>
#include <QPointer>
#include <atomic>
#include <functional>
#include <memory>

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
    static QString cacheIndexPath();   // see ListCache

    bool isBusy() const { return m_busy; }

    // Load the list next time even if the one on the server has not changed.
    static void forgetServerState();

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
    // changed = false: the list on the server is the one we already have
    void finished(bool ok, const QString &message, bool changed);

private:
    enum class Mode { Full, Diff, Custom };
    void download(const QString &url, const QString &target, Mode mode);
    struct Loaded
    {
        QString error;   // empty = ok
        int count = 0;   // films in the file that was read
        bool indexed = false;   // came from the ListCache
        FilmData data;
    };
    // Reads and indexes the file in a worker thread. A downloaded file moves to target if it is fine.
    void parseAsync(const QString &path, Mode mode, const QString &target = QString());
    void applyResult(Loaded &&res, Mode mode, const QString &path, const QString &target);
    void done(bool ok, const QString &msg, bool changed = true);
    static QString etagKey(const QString &url);
    static QByteArray optionsKey(const FilmListLoadOptions &opts);
    // Identifies the saved lists together with the options they were read with.
    static QByteArray indexKey(const FilmListLoadOptions &opts);

    QNetworkAccessManager *m_nam;
    FilmStore *m_store;
    FilmListLoadOptions m_opts;
    QString m_fullUrl;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QFile> m_file;
    std::shared_ptr<std::atomic_bool> m_cancel;
    bool m_busy = false;
    bool m_fromCache = false;
    bool m_conditional = false;   // ask the server only for a list we do not have yet
    QString m_writeError;
    QByteArray m_etag;
    QString m_etagUrl;
    QByteArray m_baseOptions;     // options of the list in memory, empty if it is not the saved one
};
