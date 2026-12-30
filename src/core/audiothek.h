// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "filmstore.h"

#include <QFile>
#include <QObject>
#include <memory>

class QNetworkAccessManager;

// Podcasts and radio programmes of the ARD Audiothek. The MediathekView project offers them
// as a compressed SQLite file, which is kept in the data folder.
class Audiothek : public QObject
{
    Q_OBJECT
public:
    // The entries go into the store (Film::Audio is set).
    Audiothek(QNetworkAccessManager *nam, FilmStore *store, QObject *parent = nullptr);

    void setUrl(const QString &url) { m_url = url; }
    bool isBusy() const { return m_busy; }

    // Loads the saved entries, if any, then looks for newer ones.
    void open();
    void update();

    struct Result
    {
        QString error;
        FilmData data;
    };
    // Blocking, thread-safe.
    static Result readDatabase(const QString &path);
    static QString unpack(const QString &xzPath, const QString &target);   // returns an error or ""
    static QString databasePath();

signals:
    void progress(const QString &text);
    void finished(bool ok, const QString &message);

private:
    void load(const QString &xzPath, bool thenUpdate);
    void done(bool ok, const QString &message);

    QNetworkAccessManager *m_nam;
    FilmStore *m_store;
    QString m_url = QStringLiteral("https://hlssi.mediathekview.de/audio-db");
    std::unique_ptr<QFile> m_file;
    bool m_busy = false;
};
