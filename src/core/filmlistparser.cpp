// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmlistparser.h"

#include "episodes.h"

#include <QDate>
#include <QTimeZone>

namespace {

enum Field {
    F_Sender = 0, F_Thema, F_Titel, F_Datum, F_Zeit, F_Dauer, F_Groesse, F_Beschreibung,
    F_Url, F_Website, F_UrlUntertitel, F_UrlRtmp, F_UrlKlein, F_UrlRtmpKlein, F_UrlHd,
    F_UrlRtmpHd, F_DatumL, F_UrlHistory, F_Geo, F_Neu, F_Count
};

inline QString qs(const std::string &s) { return QString::fromUtf8(s.data(), qsizetype(s.size())); }

inline Url8 url8(const std::string &s) { return s.empty() ? Url8() : Url8(QByteArray(s.data(), qsizetype(s.size()))); }

int parseDuration(const std::string &s)
{
    // "HH:MM:SS"
    int parts[3] = {0, 0, 0};
    int idx = 0;
    bool any = false;
    for (char c : s) {
        if (c == ':') {
            if (++idx > 2)
                return 0;
        } else if (c >= '0' && c <= '9') {
            parts[idx] = parts[idx] * 10 + (c - '0');
            any = true;
        } else {
            return 0;
        }
    }
    if (!any || idx != 2)
        return 0;
    return parts[0] * 3600 + parts[1] * 60 + parts[2];
}

qint64 parseLong(const std::string &s)
{
    qint64 v = 0;
    bool neg = false;
    size_t i = 0;
    if (!s.empty() && s[0] == '-') { neg = true; i = 1; }
    if (i >= s.size())
        return 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c < '0' || c > '9')
            return 0;
        v = v * 10 + (c - '0');
    }
    return neg ? -v : v;
}

void appendUtf8(std::string &out, uint cp)
{
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

int hexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

QString normalizeQuotes(QString s)
{
    for (QChar &c : s) {
        const ushort u = c.unicode();
        if (u == 0x201E || u == 0x201C || u == 0x201D)
            c = QLatin1Char('"');
    }
    return s;
}

} // namespace

FilmListParser::FilmListParser(const FilmListLoadOptions &opts, FilmSink sink)
    : m_opts(opts), m_sink(std::move(sink))
{
    if (m_opts.days > 0) {
        const QDate cutoffDate = QDate::currentDate().addDays(-m_opts.days);
        m_cutoff = QDateTime(cutoffDate, QTime(0, 0)).toSecsSinceEpoch();
    }
    m_values.reserve(F_Count);
}

bool FilmListParser::isTrailerTeaser(const QString &s)
{
    if (s.size() < 6)
        return false;
    return s.contains(QLatin1String("trailer"), Qt::CaseInsensitive)
        || s.contains(QLatin1String("teaser"), Qt::CaseInsensitive)
        || s.contains(QLatin1String("vorschau"), Qt::CaseInsensitive);
}

void FilmListParser::classifyTitle(Film &f)
{
    const QString &t = f.title;
    if (t.contains(QStringLiteral("Hörfassung")) || t.contains(QLatin1String("Audiodeskription"))
        || t.contains(QLatin1String("AD |")) || t.endsWith(QLatin1String("(AD)"))
        || t.contains(QStringLiteral("Hörspiel")) || t.contains(QStringLiteral("Hörfilm"))
        || t.contains(QLatin1String("mit gesprochenen Untertiteln")))
        f.set(Film::AudioDescription);
    if (t.contains(QStringLiteral("Gebärden")))
        f.set(Film::SignLanguage);
    if (isTrailerTeaser(t) || isTrailerTeaser(f.thema))
        f.set(Film::TrailerTeaser);
    if (t.contains(QLatin1String("(mit Untertitel)")))
        f.set(Film::BurnedInSubtitles);
}

bool FilmListParser::feed(const char *data, qsizetype len)
{
    if (!m_error.isEmpty())
        return false;
    if (m_pos > 0 && m_pos >= m_buf.size() / 2) {
        m_buf.erase(0, m_pos);
        m_pos = 0;
    }
    m_buf.append(data, size_t(len));
    return lexAll(false);
}

bool FilmListParser::finish()
{
    if (!m_error.isEmpty())
        return false;
    if (!lexAll(true))
        return false;
    if (m_depth != 0) {
        m_error = tr("Film list incomplete");
        return false;
    }
    return true;
}

bool FilmListParser::lexAll(bool final)
{
    const char *b = m_buf.data();
    const size_t n = m_buf.size();
    while (m_pos < n) {
        const char c = b[m_pos];
        switch (c) {
        case ' ': case '\t': case '\r': case '\n':
            ++m_pos;
            continue;
        case '{': ++m_pos; if (!onToken(Tok::ObjStart)) return false; continue;
        case '}': ++m_pos; if (!onToken(Tok::ObjEnd)) return false; continue;
        case '[': ++m_pos; if (!onToken(Tok::ArrStart)) return false; continue;
        case ']': ++m_pos; if (!onToken(Tok::ArrEnd)) return false; continue;
        case ':': ++m_pos; if (!onToken(Tok::Colon)) return false; continue;
        case ',': ++m_pos; if (!onToken(Tok::Comma)) return false; continue;
        case '"': {
            // Scan for the end first so incomplete strings wait for more data.
            size_t i = m_pos + 1;
            bool complete = false;
            bool hasEscape = false;
            while (i < n) {
                const char d = b[i];
                if (d == '\\') {
                    hasEscape = true;
                    i += 2;
                    continue;
                }
                if (d == '"') { complete = true; break; }
                ++i;
            }
            if (!complete) {
                if (final) { m_error = tr("Unexpected end of string"); return false; }
                return true;
            }
            m_str.clear();
            if (!hasEscape) {
                m_str.assign(b + m_pos + 1, i - m_pos - 1);
            } else {
                for (size_t k = m_pos + 1; k < i; ++k) {
                    char d = b[k];
                    if (d != '\\') { m_str += d; continue; }
                    const char e = b[++k];
                    switch (e) {
                    case 'n': m_str += '\n'; break;
                    case 't': m_str += '\t'; break;
                    case 'r': m_str += '\r'; break;
                    case 'b': m_str += '\b'; break;
                    case 'f': m_str += '\f'; break;
                    case 'u': {
                        if (k + 4 >= i + 1) { m_error = tr("Invalid \\u sequence"); return false; }
                        uint cp = 0;
                        for (int h = 1; h <= 4; ++h) {
                            const int v = hexVal(b[k + h]);
                            if (v < 0) { m_error = tr("Invalid \\u sequence"); return false; }
                            cp = cp * 16 + uint(v);
                        }
                        k += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF && k + 6 < i && b[k + 1] == '\\' && b[k + 2] == 'u') {
                            uint lo = 0;
                            bool ok = true;
                            for (int h = 3; h <= 6; ++h) {
                                const int v = hexVal(b[k + h]);
                                if (v < 0) { ok = false; break; }
                                lo = lo * 16 + uint(v);
                            }
                            if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                                k += 6;
                            }
                        }
                        appendUtf8(m_str, cp);
                        break;
                    }
                    default: m_str += e; break; // \" \\ \/
                    }
                }
            }
            m_strIsNull = false;
            m_pos = i + 1;
            if (!onToken(Tok::String)) return false;
            continue;
        }
        default: {
            size_t i = m_pos;
            while (i < n) {
                const char d = b[i];
                if ((d >= 'a' && d <= 'z') || (d >= '0' && d <= '9') || d == '-' || d == '+' || d == '.' || d == 'E')
                    ++i;
                else
                    break;
            }
            if (i == m_pos) {
                m_error = tr("Invalid character in film list");
                return false;
            }
            if (i == n && !final)
                return true; // literal may continue in next chunk
            m_str.assign(b + m_pos, i - m_pos);
            m_strIsNull = (m_str == "null");
            m_pos = i;
            if (!onToken(Tok::Literal)) return false;
            continue;
        }
        }
    }
    return true;
}

bool FilmListParser::onToken(Tok t)
{
    switch (t) {
    case Tok::ObjStart:
        ++m_depth;
        if (m_depth == 1)
            m_expectKey = true;
        return true;
    case Tok::ArrStart:
        ++m_depth;
        if (m_depth == 2) {
            m_values.clear();
            m_nulls.clear();
        }
        return true;
    case Tok::ObjEnd:
    case Tok::ArrEnd:
        if (m_depth <= 0) {
            m_error = tr("Unexpected closing bracket");
            return false;
        }
        if (t == Tok::ArrEnd && m_depth == 2)
            handleArray();
        --m_depth;
        return true;
    case Tok::Colon:
        if (m_depth == 1)
            m_expectKey = false;
        return true;
    case Tok::Comma:
        if (m_depth == 1)
            m_expectKey = true;
        return true;
    case Tok::String:
    case Tok::Literal:
        if (m_depth == 1 && m_expectKey && t == Tok::String) {
            m_key = m_str;
        } else if (m_depth == 2) {
            m_nulls.push_back(m_strIsNull);
            m_values.push_back(m_strIsNull ? std::string() : m_str);
        }
        return true;
    case Tok::None:
        break;
    }
    return true;
}

void FilmListParser::handleArray()
{
    if (m_key == "X") {
        handleFilm();
    } else if (m_key == "Filmliste") {
        if (m_filmlisteSeen++ == 0)
            handleMeta();
    }
}

void FilmListParser::handleMeta()
{
    // [local date, UTC date, version, client, id]
    if (m_values.size() > 1) {
        const QString utc = qs(m_values[1]);
        QDateTime dt = QDateTime::fromString(utc, QStringLiteral("dd.MM.yyyy, HH:mm"));
        if (dt.isValid()) {
            dt.setTimeZone(QTimeZone::utc());
            m_meta.created = dt;
        }
    }
    if (m_values.size() > 4)
        m_meta.id = qs(m_values[4]);
}

void FilmListParser::handleFilm()
{
    ++m_total;
    auto val = [this](int idx) -> const std::string & {
        static const std::string empty;
        return size_t(idx) < m_values.size() ? m_values[size_t(idx)] : empty;
    };

    Film f;
    // Sender and Thema are "compressed": empty means same as previous entry.
    if (val(F_Sender).empty()) {
        f.sender = m_lastSender;
    } else {
        f.sender = qs(val(F_Sender));
        if (f.sender.compare(QLatin1String("rbtv"), Qt::CaseInsensitive) == 0)
            f.sender = QStringLiteral("Radio Bremen TV");
        const auto known = m_senderPool.constFind(f.sender); // share storage
        if (known != m_senderPool.cend())
            f.sender = *known;
        else
            m_senderPool.insert(f.sender);
        m_lastSender = f.sender;
    }
    if (val(F_Thema).empty()) {
        f.thema = m_lastThema;
    } else {
        f.thema = normalizeQuotes(qs(val(F_Thema)));
        if (f.thema == m_lastThema)
            f.thema = m_lastThema;
        m_lastThema = f.thema;
    }

    if (m_opts.excludedSenders.contains(f.sender))
        return;

    f.title = normalizeQuotes(qs(val(F_Titel)));
    classifyTitle(f);
    if (f.thema == QLatin1String("Livestream"))
        f.set(Film::Livestream);

    if (!m_opts.loadTrailer && f.has(Film::TrailerTeaser)) return;
    if (!m_opts.loadAudioDescription && f.has(Film::AudioDescription)) return;
    if (!m_opts.loadSignLanguage && f.has(Film::SignLanguage)) return;
    if (!m_opts.loadLivestreams && f.has(Film::Livestream)) return;

    f.durationSecs = parseDuration(val(F_Dauer));
    f.sizeMb = int(parseLong(val(F_Groesse)));
    f.description = QByteArray(val(F_Beschreibung).data(), qsizetype(val(F_Beschreibung).size()));
    f.url = url8(val(F_Url));
    f.website = url8(val(F_Website));
    if (f.website == f.url)
        f.website = f.url; // share storage
    f.urlSubtitle = url8(val(F_UrlUntertitel));
    f.urlLow = url8(val(F_UrlKlein));
    f.urlHd = url8(val(F_UrlHd));
    f.timestamp = parseLong(val(F_DatumL));
    if (f.timestamp == 0 && !val(F_Datum).empty()) {
        // Fallback: "dd.MM.yyyy" + "HH:mm:ss" in local time
        QString zeit = qs(val(F_Zeit));
        if (!zeit.isEmpty() && zeit.size() < 8)
            zeit += QStringLiteral(":00");
        const QDate d = QDate::fromString(qs(val(F_Datum)), QStringLiteral("dd.MM.yyyy"));
        const QTime tm = zeit.isEmpty() ? QTime(0, 0) : QTime::fromString(zeit, QStringLiteral("HH:mm:ss"));
        if (d.isValid())
            f.timestamp = QDateTime(d, tm.isValid() ? tm : QTime(0, 0)).toSecsSinceEpoch();
    }
    if (!val(F_Geo).empty()) {
        // only a handful of different values: share storage
        QString &geo = m_geoPool[QByteArray(val(F_Geo).data(), qsizetype(val(F_Geo).size()))];
        if (geo.isEmpty())
            geo = qs(val(F_Geo));
        f.geo = geo;
    }
    if (val(F_Neu) == "true")
        f.set(Film::New);
    if (f.url.bytes().endsWith(".m3u8"))
        f.set(Film::Playlist);

    if (m_cutoff > 0 && !f.has(Film::Livestream) && f.timestamp != 0 && f.timestamp < m_cutoff)
        return;

    const SeasonEpisode se = SeasonEpisode::parse(f.title);
    if (se.isValid()) {
        f.season = qint16(se.season);
        f.episode = se.episode;
    }

    ++m_accepted;
    m_sink(std::move(f));
}
