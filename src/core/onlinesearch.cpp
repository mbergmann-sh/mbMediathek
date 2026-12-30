// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "onlinesearch.h"

#include "episodes.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

namespace {

constexpr int kArdPageSize = 20;
constexpr int kArteDelayMs = 250;

QJsonObject object(const QByteArray &json) { return QJsonDocument::fromJson(json).object(); }

// Value at a path of object keys.
QJsonValue at(const QJsonObject &o, std::initializer_list<const char *> path)
{
    QJsonValue v = o;
    for (const char *key : path)
        v = v.toObject().value(QLatin1String(key));
    return v;
}

QString text(const QJsonObject &o, const char *key) { return o.value(QLatin1String(key)).toString().trimmed(); }

qint64 isoTime(const QString &s)
{
    const QDateTime dt = QDateTime::fromString(s, Qt::ISODateWithMs);
    return dt.isValid() ? dt.toSecsSinceEpoch() : 0;
}

QString joinTitle(const QString &a, const QString &b)
{
    return a.isEmpty() ? b : b.isEmpty() ? a : a + QStringLiteral(" - ") + b;
}

QString encoded(const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }

void finishFilm(Film &f)
{
    const SeasonEpisode se = SeasonEpisode::parse(f.title);
    f.season = qint16(se.season);
    f.episode = se.episode;
    if (QUrl(f.url).path().endsWith(QLatin1String(".m3u8"), Qt::CaseInsensitive))
        f.set(Film::Playlist);
}

// First string value with the given key anywhere below v.
QString findValue(const QJsonValue &v, const QString &key)
{
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (o.value(key).isString())
            return o.value(key).toString();
        for (const QJsonValue &child : o)
            if (const QString s = findValue(child, key); !s.isEmpty())
                return s;
    } else if (v.isArray()) {
        for (const QJsonValue &child : v.toArray())
            if (const QString s = findValue(child, key); !s.isEmpty())
                return s;
    }
    return QString();
}

const char kZdfRef[] = "http://zdf.de/rels/target";
const char kZdfTemplate[] = "http://zdf.de/rels/streams/ptmd-template";

} // namespace

OnlineSearch::OnlineSearch(QNetworkAccessManager *nam, QObject *parent) : QObject(parent), m_nam(nam)
{
    m_queueTimer = new QTimer(this);
    m_queueTimer->setInterval(kArteDelayMs);
    connect(m_queueTimer, &QTimer::timeout, this, &OnlineSearch::sendQueued);
}

// ------------------------------------------------------------- requests ----

void OnlineSearch::search(Provider provider, const QString &text)
{
    cancel();
    m_provider = provider;
    m_text = text.trimmed();
    m_next.clear();
    m_page.clear();
    m_seenIds.clear();
    if (!m_text.isEmpty())
        startPage();
}

void OnlineSearch::loadMore()
{
    if (isBusy() || m_next.isEmpty())
        return;
    m_page = std::exchange(m_next, QString());
    startPage();
}

void OnlineSearch::cancel()
{
    ++m_run;
    m_open = 0;
    m_queue.clear();
    m_queueTimer->stop();
}

void OnlineSearch::startPage()
{
    m_error.clear();
    m_found = 0;
    m_zdfRetried = false;
    ++m_open;   // held until the first request has been made
    switch (m_provider) {
    case Provider::Ard: searchArd(); break;
    case Provider::Zdf: searchZdf(); break;
    case Provider::Arte: searchArte(); break;
    }
    release();
}

void OnlineSearch::release()
{
    if (m_open > 0 && --m_open == 0)
        // Single films that cannot be loaded do not matter as long as there are others.
        emit finished(m_found > 0 ? QString() : m_error);
}

void OnlineSearch::fail(const QString &error)
{
    if (m_error.isEmpty())
        m_error = error;
}

void OnlineSearch::get(const QString &url, const Callback &callback, const QHash<QByteArray, QByteArray> &headers)
{
    Pending p;
    p.request = QNetworkRequest(QUrl(url));
    p.request.setHeader(QNetworkRequest::UserAgentHeader,
                        QStringLiteral("mbMediathek/") + QCoreApplication::applicationVersion());
    p.request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    p.request.setTransferTimeout(20000);
    for (auto it = headers.cbegin(); it != headers.cend(); ++it)
        p.request.setRawHeader(it.key(), it.value());
    if (m_hook)
        m_hook(p.request);
    p.callback = callback;
    ++m_open;
    if (m_provider == Provider::Arte) {
        m_queue.enqueue(p);
        if (!m_queueTimer->isActive())
            m_queueTimer->start();
    } else {
        send(p);
    }
}

void OnlineSearch::sendQueued()
{
    if (m_queue.isEmpty())
        m_queueTimer->stop();
    else
        send(m_queue.dequeue());
}

void OnlineSearch::send(const Pending &p)
{
    QNetworkReply *reply = m_nam->get(p.request);
    const int run = m_run;
    connect(reply, &QNetworkReply::finished, this, [this, reply, p, run] {
        reply->deleteLater();
        if (run != m_run)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 429 && p.tries < 3) {
            Pending again = p;
            ++again.tries;
            const int secs = qBound(1, reply->rawHeader("Retry-After").toInt(), 10);
            QTimer::singleShot(secs * 1000, this, [this, again, run] {
                if (run == m_run)
                    send(again);
            });
            return;
        }
        // 404/410: the film has been removed in the meantime, no reason to complain
        if (reply->error() != QNetworkReply::NoError && status != 404 && status != 410)
            fail(status >= 400 ? tr("the server reports error %1").arg(status) : reply->errorString());
        p.callback(status, reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray());
        release();
    });
}

// ------------------------------------------------------------------ ARD ----

void OnlineSearch::searchArd()
{
    const int page = m_page.toInt();
    get(QStringLiteral("https://api.ardmediathek.de/search-system/search/vods/ard?query=%1&pageNumber=%2&pageSize=%3"
                       "&audioDes=false&signLang=false&subtitle=false&childCont=false"
                       "&sortingCriteria=SCORE_DESC&platform=MEDIA_THEK")
            .arg(encoded(m_text), QString::number(page), QString::number(kArdPageSize)),
        [this, page](int, const QByteArray &body) {
            const QJsonObject root = object(body);
            if (qint64(page + 1) * kArdPageSize < at(root, {"pagination", "totalElements"}).toInteger())
                m_next = QString::number(page + 1);
            for (const QJsonValue &v : root.value(QLatin1String("teasers")).toArray()) {
                const QString id = text(v.toObject(), "id");
                if (id.isEmpty() || m_seenIds.contains(id))
                    continue;
                m_seenIds.insert(id);
                get(QStringLiteral("https://api.ardmediathek.de/page-gateway/pages/ard/item/") + encoded(id),
                    [this, id](int, const QByteArray &item) {
                        const Film f = parseArdItem(item, id);
                        if (f.url.isEmpty())
                            return;
                        ++m_found;
                        emit found({f});
                    });
            }
        });
}

Film OnlineSearch::parseArdItem(const QByteArray &json, const QString &id)
{
    const QJsonObject item = object(json).value(QLatin1String("widgets")).toArray().first().toObject();
    const QJsonObject media = at(item, {"mediaCollection", "embedded"}).toObject();
    Film f;
    f.title = text(item, "title");
    if (f.title.isEmpty())
        return f;
    f.sender = at(item, {"publicationService", "name"}).toString();
    if (f.sender.isEmpty())
        f.sender = QStringLiteral("ARD");
    f.thema = at(item, {"show", "title"}).toString().trimmed();
    if (f.thema.isEmpty())
        f.thema = f.title;
    f.description = text(item, "synopsis").toUtf8();
    f.website = QStringLiteral("https://www.ardmediathek.de/video/") + id;
    f.timestamp = isoTime(text(item, "broadcastedOn"));
    f.durationSecs = at(media, {"meta", "durationSeconds"}).toInt(media.value(QLatin1String("_duration")).toInt());

    // MP4 files by width; other formats (HLS) only if there is nothing else.
    QMap<int, QString> files;
    QString other;
    for (const QJsonValue &s : media.value(QLatin1String("streams")).toArray()) {
        const QJsonObject stream = s.toObject();
        const QString kind = text(stream, "kind");
        if (!kind.isEmpty() && kind != QLatin1String("main"))
            continue;
        for (const QJsonValue &m : stream.value(QLatin1String("media")).toArray()) {
            const QJsonObject o = m.toObject();
            const QString url = text(o, "url");
            if (QUrl(url).path().endsWith(QLatin1String(".mp4"), Qt::CaseInsensitive))
                files.insert(o.value(QLatin1String("maxHResolutionPx")).toInt(), url);
            else if (other.isEmpty())
                other = url;
        }
    }
    if (!files.isEmpty()) {
        // normal quality: the best file up to 960 pixels wide, otherwise the smallest one
        auto it = files.upperBound(960);
        if (it != files.begin())
            --it;
        f.url = it.value();
        if (files.lastKey() >= 1280 && files.last() != it.value())
            f.urlHd = files.last();
        if (files.first() != it.value())
            f.urlLow = files.first();
    } else {
        f.url = !other.isEmpty() ? other : findValue(media, QStringLiteral("_stream"));
    }
    if (f.url.toString().startsWith(QLatin1String("//")))
        f.url = QStringLiteral("https:") + f.url.toString();
    for (const QJsonValue &s : media.value(QLatin1String("subtitles")).toArray())
        for (const QJsonValue &src : s.toObject().value(QLatin1String("sources")).toArray())
            if (f.urlSubtitle.isEmpty() || text(src.toObject(), "kind") == QLatin1String("ebutt"))
                f.urlSubtitle = text(src.toObject(), "url");
    finishFilm(f);
    return f;
}

// ------------------------------------------------------------------ ZDF ----

QString OnlineSearch::parseZdfToken(const QByteArray &html)
{
    // The search page of ZDF contains a token for its visitors: "appToken":{"apiToken":"…"},
    // inside a script string the quotes are escaped.
    static const QRegularExpression re(QStringLiteral(
        "\\\\?\"appToken\\\\?\"\\s*:\\s*\\{.*?\\\\?\"apiToken\\\\?\"\\s*:\\s*\\\\?\"([^\\\\\"]+)"),
        QRegularExpression::DotMatchesEverythingOption);
    return re.match(QString::fromUtf8(html)).captured(1);
}

void OnlineSearch::zdfToken(const std::function<void()> &then)
{
    if (!m_zdfToken.isEmpty()) {
        then();
        return;
    }
    get(QStringLiteral("https://www.zdf.de/suche"), [this, then](int, const QByteArray &html) {
        m_zdfToken = parseZdfToken(html);
        if (m_zdfToken.isEmpty())
            fail(tr("ZDF did not grant access to its search"));
        else
            then();
    });
}

QHash<QByteArray, QByteArray> OnlineSearch::zdfHeaders() const
{
    return {{"Referer", "https://www.zdf.de/"}, {"Origin", "https://www.zdf.de"},
            {"content-type", "application/json"}, {"zdf-app-id", "ffw-mt-web-036df51e"},
            {"api-auth", "Bearer " + m_zdfToken.toLatin1()}};
}

void OnlineSearch::searchZdf()
{
    zdfToken([this] {
        static const QString query = QStringLiteral(
            "query getSearchResults($query: String!, $mode: SearchMode, $first: Int, $after: Cursor, "
            "$filters: SearchFilters) { searchDocuments(query: $query, mode: $mode, first: $first, after: $after, "
            "filters: $filters) { pageInfo { hasNextPage endCursor } results { item { __typename "
            "... on IBaseDocument { canonical } ... on ISmartCollection { canonical } "
            "... on CuratedCollection { canonical } ... on MetaCollection { canonical } } } } }");
        const QJsonObject variables{
            {QStringLiteral("query"), m_text},
            {QStringLiteral("mode"), QStringLiteral("ALL_RESULTS_EXCLUDING_TOP_RESULTS")},
            {QStringLiteral("filters"), QJsonObject{{QStringLiteral("contentOwner"), QJsonArray()},
                                                    {QStringLiteral("fsk"), QJsonArray()},
                                                    {QStringLiteral("language"), QJsonArray()}}},
            {QStringLiteral("first"), 24},
            {QStringLiteral("after"), m_page.isEmpty() ? QJsonValue() : QJsonValue(m_page)}};
        get(QStringLiteral("https://api.zdf.de/graphql?operationName=getSearchResults&variables=")
                + encoded(QString::fromUtf8(QJsonDocument(variables).toJson(QJsonDocument::Compact)))
                + QStringLiteral("&query=") + encoded(query),
            [this](int status, const QByteArray &body) {
                if ((status == 401 || status == 403) && !m_zdfRetried) {
                    // The token has expired: get a new one and try once more.
                    m_zdfRetried = true;
                    m_zdfToken.clear();
                    m_error.clear();
                    searchZdf();
                    return;
                }
                const QJsonObject docs = at(object(body), {"data", "searchDocuments"}).toObject();
                if (at(docs, {"pageInfo", "hasNextPage"}).toBool())
                    m_next = at(docs, {"pageInfo", "endCursor"}).toString();
                for (const QJsonValue &v : docs.value(QLatin1String("results")).toArray()) {
                    const QString id = at(v.toObject(), {"item", "canonical"}).toString();
                    if (!id.isEmpty() && !m_seenIds.contains(id)) {
                        m_seenIds.insert(id);
                        loadZdfDocument(id);
                    }
                }
            }, zdfHeaders());
    });
}

void OnlineSearch::loadZdfDocument(const QString &canonical)
{
    get(QStringLiteral("https://api.zdf.de/content/documents/%1.json").arg(encoded(canonical)),
        [this](int, const QByteArray &body) {
            const QJsonObject root = object(body);
            const QJsonObject main = root.value(QLatin1String("mainVideoContent")).toObject();
            const QJsonObject target = main.value(QLatin1String(kZdfRef)).toObject();
            Film f;
            f.sender = QStringLiteral("ZDF");
            f.title = joinTitle(text(root, "title"), text(root, "subtitle"));
            if (main.isEmpty() || f.title.isEmpty())
                return; // a series page or the like
            f.thema = at(root, {"http://zdf.de/rels/brand", "title"}).toString();
            if (f.thema.isEmpty())
                f.thema = at(root.value(QLatin1String("programmeItem")).toArray().first().toObject(),
                             {kZdfRef, "primaryBrand"}).toString();
            if (f.thema.isEmpty())
                f.thema = text(root, "title");
            f.description = (text(root, "leadParagraph").isEmpty() ? text(root, "teasertext")
                                                                    : text(root, "leadParagraph")).toUtf8();
            f.website = text(root, "http://zdf.de/rels/sharing-url");
            f.timestamp = isoTime(text(root, "editorialDate"));
            f.durationSecs = target.value(QLatin1String("duration")).toInt();

            QHash<QString, bool> streams; // template -> sign language
            for (const QJsonObject &o : {target, main}) {
                if (const QString t = text(o, kZdfTemplate); !t.isEmpty() && !streams.contains(t))
                    streams.insert(t, false);
                const QJsonObject s = o.value(QLatin1String("streams")).toObject();
                for (auto it = s.begin(); it != s.end(); ++it)
                    if (const QString t = text(it.value().toObject(), kZdfTemplate); !t.isEmpty() && !streams.contains(t))
                        streams.insert(t, it.key().compare(QLatin1String("dgs"), Qt::CaseInsensitive) == 0);
            }
            for (auto it = streams.cbegin(); it != streams.cend(); ++it) {
                QString url = it.key();
                url.replace(QLatin1String("{playerId}"), QLatin1String("android_native_5"));
                if (!url.startsWith(QLatin1String("http")))
                    url.prepend(url.startsWith(QLatin1Char('/')) ? QStringLiteral("https://api.zdf.de")
                                                                 : QStringLiteral("https://api.zdf.de/"));
                get(url, [this, f, dgs = it.value()](int, const QByteArray &ptmd) {
                    const QVector<Film> films = parseZdfStreams(ptmd, f, dgs);
                    m_found += int(films.size());
                    if (!films.isEmpty())
                        emit found(films);
                }, zdfHeaders());
            }
        }, zdfHeaders());
}

QVector<Film> OnlineSearch::parseZdfStreams(const QByteArray &ptmd, const Film &base, bool signLanguage)
{
    struct Variant
    {
        QMap<int, QString> low, normal, high; // by vertical resolution
    };
    const QJsonObject root = object(ptmd);
    QMap<QString, Variant> variants; // "deu", "deu-ad", …
    for (const QJsonValue &prio : root.value(QLatin1String("priorityList")).toArray())
        for (const QJsonValue &fv : prio.toObject().value(QLatin1String("formitaeten")).toArray()) {
            const QJsonObject format = fv.toObject();
            if (text(format, "mimeType").compare(QLatin1String("video/mp4"), Qt::CaseInsensitive) != 0)
                continue;
            for (const QJsonValue &qv : format.value(QLatin1String("qualities")).toArray()) {
                const QJsonObject q = qv.toObject();
                const QString quality = text(q, "quality");
                const int height = q.value(QLatin1String("highestVerticalResolution")).toInt();
                for (const QJsonValue &tv : at(q, {"audio", "tracks"}).toArray()) {
                    const QJsonObject track = tv.toObject();
                    const QString uri = text(track, "uri");
                    if (uri.isEmpty())
                        continue;
                    QString key = text(track, "language");
                    if (signLanguage)
                        key += QStringLiteral("-dgs");
                    else if (text(track, "class").compare(QLatin1String("ad"), Qt::CaseInsensitive) == 0)
                        key += QStringLiteral("-ad");
                    Variant &v = variants[key];
                    (quality == QLatin1String("veryhigh") ? v.normal
                     : quality == QLatin1String("hd") || quality == QLatin1String("fhd") ? v.high : v.low)
                        .insert(height, uri);
                }
            }
        }
    QHash<QString, QString> subtitles;
    for (const QJsonValue &c : root.value(QLatin1String("captions")).toArray()) {
        const QString uri = text(c.toObject(), "uri"), lang = text(c.toObject(), "language");
        if (!uri.isEmpty() && (uri.endsWith(QLatin1String(".xml")) || !subtitles.contains(lang)))
            subtitles.insert(lang, uri);
    }
    QVector<Film> out;
    for (auto it = variants.cbegin(); it != variants.cend(); ++it) {
        const Variant &v = it.value();
        const QString lang = it.key().section(QLatin1Char('-'), 0, 0);
        Film f = base;
        f.url = !v.normal.isEmpty() ? v.normal.last() : !v.low.isEmpty() ? v.low.last() : v.high.first();
        if (!v.high.isEmpty())
            f.urlHd = v.high.last();
        if (!v.low.isEmpty() && v.low.last() != f.url.toString())
            f.urlLow = v.low.last();
        f.urlSubtitle = subtitles.value(lang);
        // Same wording as in the film list
        if (it.key().endsWith(QLatin1String("-ad"))) {
            f.title += QStringLiteral(" (Audiodeskription)");
            f.set(Film::AudioDescription);
        } else if (signLanguage) {
            f.title += QStringLiteral(" (Gebärdensprache)");
            f.set(Film::SignLanguage);
        } else if (lang == QLatin1String("eng")) {
            f.title += QStringLiteral(" (Englisch)");
        } else if (lang == QLatin1String("fra")) {
            f.title += QStringLiteral(" (Französisch)");
        } else if (!lang.isEmpty() && lang != QLatin1String("deu")) {
            f.title += QStringLiteral(" (%1)").arg(lang);
        }
        finishFilm(f);
        out.append(f);
    }
    return out;
}

// ----------------------------------------------------------------- ARTE ----

void OnlineSearch::searchArte()
{
    const int page = m_page.isEmpty() ? 1 : m_page.toInt();
    get(QStringLiteral("https://api.arte.tv/api/emac/v4/de/web/zones/f75e7b54-a37b-4f8f-b01b-dbefa877c041/content"
                       "?page=%1&query=%2").arg(QString::number(page), encoded(m_text)),
        [this, page](int, const QByteArray &body) {
            const QJsonObject root = object(body);
            if (page < at(root, {"pagination", "pages"}).toInt())
                m_next = QString::number(page + 1);
            for (const QJsonValue &v : root.value(QLatin1String("data")).toArray())
                loadArteItem(v.toObject(), QString(), true);
        });
}

void OnlineSearch::loadArteItem(const QJsonObject &item, const QString &topic, bool allowCollection)
{
    if (at(item, {"availability", "hasVideoStreams"}).toBool(true) == false)
        return;
    QString id = text(item, "programId");
    if (id.isEmpty())
        id = text(item, "id").section(QLatin1Char('_'), 0, 0);
    if (id.isEmpty() || m_seenIds.contains(id))
        return;
    m_seenIds.insert(id);
    const bool collection = at(item, {"kind", "isCollection"}).toBool()
        || text(item, "deeplink").startsWith(QLatin1String("arte://collection/"));
    if (collection) {
        // The page of a series names its seasons; each of them has a list of films.
        const QString title = text(item, "title"), url = text(item, "url");
        if (allowCollection && url.startsWith(QLatin1String("https://www.arte.tv/")))
            get(url, [this, id, title](int, const QByteArray &html) {
                static const QRegularExpression re(QStringLiteral("subCollectionId(?:=|\\\\u003d)(RC-\\d{6})"));
                QSet<QString> subs;
                auto it = re.globalMatch(QString::fromUtf8(html));
                while (it.hasNext())
                    subs.insert(it.next().captured(1));
                subs.remove(id);
                for (const QString &sub : std::as_const(subs))
                    loadArteCollection(id, sub, title, 1);
            });
        return;
    }
    QString theme = topic.isEmpty() ? at(item, {"genre", "label"}).toString() : topic;
    if (theme.isEmpty())
        theme = QStringLiteral("ARTE");
    get(QStringLiteral("https://api.arte.tv/api/player/v2/config/de/") + encoded(id),
        [this, theme](int, const QByteArray &body) {
            const Film f = parseArteConfig(body, theme);
            if (f.url.isEmpty())
                return;
            ++m_found;
            emit found({f});
        });
}

void OnlineSearch::loadArteCollection(const QString &id, const QString &sub, const QString &topic, int page)
{
    get(QStringLiteral("https://api-cdn.arte.tv/api/emac/v4/de/web/zones/8fbf35e4-324d-4d3e-a194-28f7d288789b/content"
                       "?collectionId=%1&page=%2&pageId=collection&subCollectionId=%3&type=collection")
            .arg(id, QString::number(page), sub),
        [this, id, sub, topic, page](int, const QByteArray &body) {
            const QJsonObject root = object(body);
            for (const QJsonValue &v : root.value(QLatin1String("data")).toArray())
                loadArteItem(v.toObject(), topic, false);
            if (page < qMin(5, at(root, {"pagination", "pages"}).toInt()))
                loadArteCollection(id, sub, topic, page + 1);
        });
}

Film OnlineSearch::parseArteConfig(const QByteArray &json, const QString &topic)
{
    const QJsonObject a = at(object(json), {"data", "attributes"}).toObject();
    const QJsonObject meta = a.value(QLatin1String("metadata")).toObject();
    Film f;
    f.sender = QStringLiteral("ARTE.DE");
    f.thema = topic;
    f.title = joinTitle(text(meta, "title"), text(meta, "subtitle"));
    if (f.title.isEmpty())
        return f;
    f.description = text(meta, "description").toUtf8();
    f.website = at(meta, {"link", "url"}).toString();
    f.durationSecs = at(meta, {"duration", "seconds"}).toInt();
    f.timestamp = isoTime(at(a, {"rights", "begin"}).toString());
    for (const QJsonValue &s : a.value(QLatin1String("streams")).toArray())
        if (f.url.isEmpty())
            f.url = text(s.toObject(), "url");
    finishFilm(f);
    return f;
}
