// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <functional>
#include <string>
#include <vector>

struct FilmListLoadOptions
{
    bool loadTrailer = true;
    bool loadAudioDescription = true;
    bool loadSignLanguage = true;
    bool loadLivestreams = true;
    int days = 0;                 // 0 = all
    QSet<QString> excludedSenders;
};

// Incremental (push) parser for the MediathekView film list JSON.
//
// The list is one JSON object: "Filmliste" occurs twice (meta data, field
// names) followed by one "X" entry per film, each an array of 20 strings.
// Empty sender/thema means "same as previous entry". Because the keys repeat,
// a DOM parser cannot be used; this parser handles the token stream directly.
class FilmListParser
{
    Q_DECLARE_TR_FUNCTIONS(FilmListParser)

public:
    using FilmSink = std::function<void(Film &&)>;

    FilmListParser(const FilmListLoadOptions &opts, FilmSink sink);

    // Returns false on a syntax error.
    bool feed(const char *data, qsizetype len);
    bool finish();

    const FilmListMeta &meta() const { return m_meta; }
    QString errorString() const { return m_error; }
    qint64 acceptedCount() const { return m_accepted; }
    qint64 totalCount() const { return m_total; }

    // Exposed for tests.
    static bool isTrailerTeaser(const QString &s);
    static void classifyTitle(Film &f);

private:
    enum class Tok { None, ObjStart, ObjEnd, ArrStart, ArrEnd, String, Literal, Colon, Comma };

    bool lexAll(bool final);
    bool onToken(Tok t);
    void handleArray();
    void handleFilm();
    void handleMeta();

    FilmListLoadOptions m_opts;
    FilmSink m_sink;
    FilmListMeta m_meta;
    QString m_error;

    std::string m_buf;   // pending unparsed bytes
    size_t m_pos = 0;
    std::string m_str;   // decoded current string token
    bool m_strIsNull = false;

    int m_depth = 0;
    bool m_expectKey = false;
    std::string m_key;
    std::vector<std::string> m_values;
    std::vector<bool> m_nulls;
    int m_filmlisteSeen = 0;

    QString m_lastSender;
    QString m_lastThema;
    QSet<QString> m_senderPool;
    QHash<QByteArray, QString> m_geoPool;
    qint64 m_cutoff = 0;
    qint64 m_accepted = 0;
    qint64 m_total = 0;
};
