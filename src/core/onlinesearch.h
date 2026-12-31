// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QByteArray>
#include <QHash>
#include <QNetworkRequest>
#include <QObject>
#include <QQueue>
#include <functional>

class QNetworkAccessManager;
class QTimer;

// Searches directly in the media libraries of ARD, ZDF and ARTE, i.e. also for films that
// are missing in the film list. The channels do not document these interfaces and may
// change them at any time.
class OnlineSearch : public QObject
{
    Q_OBJECT
public:
    enum class Provider { Ard, Zdf, Arte };

    explicit OnlineSearch(QNetworkAccessManager *nam, QObject *parent = nullptr);

    void search(Provider provider, const QString &text);
    void loadMore();
    void cancel();
    bool isBusy() const { return m_open > 0; }
    bool hasMore() const { return !m_next.isEmpty(); }

    // Tests: changes each request before it is sent.
    void setRequestHook(const std::function<void(QNetworkRequest &)> &hook) { m_hook = hook; }

    // Parsers, exposed for tests. An invalid answer gives a film without URL or an empty list.
    static Film parseArdItem(const QByteArray &json, const QString &id);
    static QVector<Film> parseZdfStreams(const QByteArray &ptmd, const Film &base, bool signLanguage);
    static QString parseZdfToken(const QByteArray &html);
    static Film parseArteConfig(const QByteArray &json, const QString &topic);

signals:
    void found(const QVector<Film> &films);
    // All answers are there. error is empty if everything went well.
    void finished(const QString &error);

private:
    using Callback = std::function<void(int status, const QByteArray &body)>;
    struct Pending
    {
        QNetworkRequest request;
        Callback callback;
        int tries = 0;
    };

    void get(const QString &url, const Callback &callback, const QHash<QByteArray, QByteArray> &headers = {});
    void send(const Pending &p);
    void sendQueued();
    void release();
    void fail(const QString &error);
    void startPage();
    void searchArd();
    void searchZdf();
    void zdfToken(const std::function<void()> &then);
    QHash<QByteArray, QByteArray> zdfHeaders() const;
    void loadZdfDocument(const QString &canonical);
    void searchArte();
    void loadArteItem(const QJsonObject &item, const QString &topic, bool allowCollection);
    void loadArteCollection(const QString &id, const QString &sub, const QString &topic, int page);

    QNetworkAccessManager *m_nam;
    std::function<void(QNetworkRequest &)> m_hook;
    Provider m_provider = Provider::Ard;
    QString m_text;
    QString m_page;          // token of the page being loaded, empty = first
    QString m_next;          // token of the next page, empty = no more
    QString m_error;
    QString m_zdfToken;
    bool m_zdfRetried = false;
    int m_run = 0;           // answers of older searches are ignored
    int m_open = 0;          // steps that are not finished
    int m_found = 0;
    QSet<QString> m_seenIds;
    QQueue<Pending> m_queue; // ARTE allows only a few requests per second
    QTimer *m_queueTimer;
};
