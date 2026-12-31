// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmlistloader.h"

#include "listcache.h"
#include "xzdecoder.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QSysInfo>
#include <QTemporaryFile>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
#include <cstring>
#include <utility>

namespace {

bool looksLikeXz(const QByteArray &head)
{
    static const char magic[6] = {char(0xFD), '7', 'z', 'X', 'Z', 0};
    return head.size() >= 6 && memcmp(head.constData(), magic, 6) == 0;
}

class StreamParser
{
    Q_DECLARE_TR_FUNCTIONS(FilmListLoader)

public:
    explicit StreamParser(const FilmListLoadOptions &opts, FilmListParseResult &res)
        : m_res(res), m_parser(opts, [&res](Film &&f) { res.films.push_back(std::move(f)); })
    {
    }

    bool feed(const char *data, qsizetype len)
    {
        if (!m_detected) {
            m_head.append(data, len);
            if (m_head.size() < 6)
                return true;
            detect();
            const QByteArray head = std::exchange(m_head, QByteArray());
            return process(head.constData(), head.size());
        }
        return process(data, len);
    }

    bool finish()
    {
        if (!m_detected) {
            detect();
            const QByteArray head = std::exchange(m_head, QByteArray());
            if (!process(head.constData(), head.size()))
                return false;
        }
        if (m_xz && !m_decoder->finish([this](const char *d, qsizetype l) { return m_parser.feed(d, l); }))
            return fail();
        if (!m_parser.finish())
            return fail();
        m_res.meta = m_parser.meta();
        m_res.total = m_parser.totalCount();
        return true;
    }

    bool fail()
    {
        if (m_res.error.isEmpty())
            m_res.error = !m_parser.errorString().isEmpty() ? m_parser.errorString()
                        : m_decoder ? m_decoder->errorString() : tr("Unknown error");
        return false;
    }

private:
    void detect()
    {
        m_detected = true;
        m_xz = looksLikeXz(m_head);
        if (m_xz)
            m_decoder = std::make_unique<XzDecoder>();
    }

    bool process(const char *data, qsizetype len)
    {
        if (m_xz)
            return m_decoder->feed(data, len, [this](const char *d, qsizetype l) { return m_parser.feed(d, l); })
                || fail();
        return m_parser.feed(data, len) || fail();
    }

    FilmListParseResult &m_res;
    FilmListParser m_parser;
    std::unique_ptr<XzDecoder> m_decoder;
    QByteArray m_head;
    bool m_detected = false;
    bool m_xz = false;
};

} // namespace

FilmListLoader::FilmListLoader(QNetworkAccessManager *nam, FilmStore *store, QObject *parent)
    : QObject(parent), m_nam(nam), m_store(store)
{
}

FilmListLoader::~FilmListLoader()
{
    if (m_cancel)
        m_cancel->store(true);
}

QString FilmListLoader::cacheFullPath() { return AppSettings::dataFile(QStringLiteral("Filmliste-akt.xz")); }
QString FilmListLoader::cacheDiffPath() { return AppSettings::dataFile(QStringLiteral("Filmliste-diff.xz")); }
QString FilmListLoader::cacheIndexPath() { return AppSettings::dataFile(QStringLiteral("Filmliste-index.dat")); }

QByteArray FilmListLoader::optionsKey(const FilmListLoadOptions &o)
{
    QStringList excluded(o.excludedSenders.begin(), o.excludedSenders.end());
    excluded.sort();
    QByteArray k = QCoreApplication::applicationVersion().toUtf8();
    for (bool b : {o.loadTrailer, o.loadAudioDescription, o.loadSignLanguage, o.loadLivestreams})
        k += b ? '1' : '0';
    if (o.days > 0)   // the oldest day to load moves on every day
        k += QDate::currentDate().addDays(-o.days).toString(Qt::ISODate).toLatin1();
    return k + '|' + excluded.join(QLatin1Char('|')).toUtf8();
}

QByteArray FilmListLoader::indexKey(const FilmListLoadOptions &opts)
{
    QByteArray k = optionsKey(opts);
    for (const QString &path : {cacheFullPath(), cacheDiffPath()}) {
        const QFileInfo fi(path);
        k += '|' + (fi.exists() ? QByteArray::number(fi.size()) + '/' + QByteArray::number(fi.lastModified().toMSecsSinceEpoch())
                                : QByteArray("-"));
    }
    return k;
}

FilmListParseResult FilmListLoader::parseData(const QByteArray &data, const FilmListLoadOptions &opts)
{
    FilmListParseResult res;
    StreamParser sp(opts, res);
    res.ok = sp.feed(data.constData(), data.size()) && sp.finish();
    if (!res.ok)
        res.films.clear();
    return res;
}

FilmListParseResult FilmListLoader::parseFile(const QString &path, const FilmListLoadOptions &opts,
                                              const std::function<void(int)> &progress,
                                              const std::atomic_bool *cancel)
{
    FilmListParseResult res;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        res.error = tr("Cannot open file: %1").arg(path);
        return res;
    }
    const qint64 size = f.size();
    res.films.reserve(int(qMin<qint64>(size / 60, 1'500'000))); // rough guess for xz lists
    StreamParser sp(opts, res);
    QByteArray buf(1 << 20, Qt::Uninitialized);
    qint64 readTotal = 0;
    int lastPct = -1;
    for (;;) {
        if (cancel && cancel->load()) {
            res.error = tr("cancelled");
            res.films.clear();
            return res;
        }
        const qint64 n = f.read(buf.data(), buf.size());
        if (n < 0) {
            res.error = f.errorString();
            res.films.clear();
            return res;
        }
        if (n == 0)
            break;
        readTotal += n;
        if (!sp.feed(buf.constData(), n)) {
            res.films.clear();
            return res;
        }
        if (progress && size > 0) {
            const int pct = int(readTotal * 100 / size);
            if (pct != lastPct) {
                lastPct = pct;
                progress(pct);
            }
        }
    }
    res.ok = sp.finish();
    if (!res.ok)
        res.films.clear();
    res.films.squeeze();
    return res;
}

void FilmListLoader::loadCached(const FilmListLoadOptions &opts)
{
    if (m_busy)
        return;
    if (!QFileInfo::exists(cacheFullPath())) {
        emit finished(false, tr("No saved film list available"), false);
        return;
    }
    m_busy = true;
    m_fromCache = true;
    m_opts = opts;
    parseAsync(cacheFullPath(), Mode::Full);
}

void FilmListLoader::update(const AppSettings &settings, bool forceFull)
{
    if (m_busy)
        return;
    m_busy = true;
    m_opts = settings.loadOptions;
    m_fullUrl = settings.filmListUrl;
    const bool useDiff = !forceFull && m_store->size() > 0 && m_store->meta().canUseDiff();
    // Without a list in memory or on request there is no question whether to download it.
    m_conditional = !forceFull && m_store->size() > 0;
    if (useDiff)
        download(settings.filmListDiffUrl, cacheDiffPath(), Mode::Diff);
    else
        download(settings.filmListUrl, cacheFullPath(), Mode::Full);
}

void FilmListLoader::loadFrom(const QString &fileOrUrl, const FilmListLoadOptions &opts)
{
    if (m_busy)
        return;
    m_busy = true;
    m_conditional = false;
    m_opts = opts;
    if (fileOrUrl.startsWith(QLatin1String("http://")) || fileOrUrl.startsWith(QLatin1String("https://"))) {
        download(fileOrUrl, AppSettings::dataFile(QStringLiteral("Filmliste-import.tmp")), Mode::Custom);
    } else {
        parseAsync(fileOrUrl, Mode::Custom);
    }
}

void FilmListLoader::cancel()
{
    if (m_reply)
        m_reply->abort();
    if (m_cancel)
        m_cancel->store(true);
}

void FilmListLoader::download(const QString &url, const QString &target, Mode mode)
{
    emit progress(tr("Downloading film list …"), 0);
    m_file = std::make_unique<QFile>(target + QStringLiteral(".part"));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        done(false, tr("Cannot write %1").arg(m_file->fileName()));
        return;
    }
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mbMediathek/") + QCoreApplication::applicationVersion());
    req.setRawHeader("MV-Client", QStringLiteral("mbMediathek,%1,%2,%3")
                                     .arg(QCoreApplication::applicationVersion(), QSysInfo::currentCpuArchitecture(), QSysInfo::prettyProductName())
                                     .toUtf8());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);
    if (m_conditional && mode != Mode::Custom) {
        const QByteArray etag = QSettings().value(etagKey(url)).toByteArray();
        if (!etag.isEmpty())
            req.setRawHeader("If-None-Match", etag);
    }
    m_writeError.clear();
    m_reply = m_nam->get(req);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        const QByteArray data = m_reply->readAll();
        if (m_file && m_writeError.isEmpty() && m_file->write(data) != data.size())
            m_writeError = m_file->errorString();
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 rec, qint64 total) {
        const int pct = total > 0 ? int(rec * 100 / total) : 0;
        emit progress(tr("Downloading film list (%1 MB) …").arg(rec / (1024 * 1024)), pct);
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, url, target, mode] {
        QNetworkReply *r = m_reply;
        r->deleteLater();
        const QByteArray rest = r->readAll();
        if (m_writeError.isEmpty() && (m_file->write(rest) != rest.size() || !m_file->flush()))
            m_writeError = m_file->errorString();
        m_file->close();
        const QString partName = m_file->fileName();
        m_file.reset();
        if (r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 304) {
            QFile::remove(partName);
            done(true, tr("The film list is up to date"), false);
            return;
        }
        if (r->error() != QNetworkReply::NoError || !m_writeError.isEmpty()) {
            QFile::remove(partName);
            if (mode == Mode::Diff && m_writeError.isEmpty() && r->error() != QNetworkReply::OperationCanceledError) {
                // Fall back to the full list.
                download(m_fullUrl, cacheFullPath(), Mode::Full);
                return;
            }
            done(false, tr("Download failed: %1").arg(m_writeError.isEmpty() ? r->errorString() : m_writeError));
            return;
        }
        // The saved list is only replaced once the new one has been read successfully.
        m_etag = r->rawHeader("ETag");
        m_etagUrl = url;
        parseAsync(partName, mode, mode == Mode::Custom ? QString() : target);
    });
}

void FilmListLoader::forgetServerState() { QSettings().remove(QStringLiteral("filmlist/etag")); }

QString FilmListLoader::etagKey(const QString &url)
{
    return QStringLiteral("filmlist/etag/") + QString::fromLatin1(QUrl::toPercentEncoding(url));
}

void FilmListLoader::parseAsync(const QString &path, Mode mode, const QString &target)
{
    emit progress(tr("Reading film list …"), 0);
    m_cancel = std::make_shared<std::atomic_bool>(false);
    auto cancel = m_cancel;
    const FilmListLoadOptions opts = m_opts;
    // At startup a newer cached diff list is applied as well.
    const QString diffPath = m_fromCache ? cacheDiffPath() : QString();
    const QByteArray key = m_fromCache ? indexKey(opts) : QByteArray();
    const FilmVector base = mode == Mode::Diff ? m_store->films() : FilmVector();
    const FilmListMeta baseMeta = m_store->meta();
    QPointer<FilmListLoader> self(this);
    auto *watcher = new QFutureWatcher<Loaded>(this);
    connect(watcher, &QFutureWatcher<Loaded>::finished, this, [this, watcher, mode, path, target] {
        Loaded res = watcher->future().takeResult();
        watcher->deleteLater();
        const bool temporary = path.endsWith(QLatin1String(".part"));
        if (temporary && (target.isEmpty() || !res.error.isEmpty()))
            QFile::remove(path);
        applyResult(std::move(res), mode, path, target);
    });
    watcher->setFuture(QtConcurrent::run([path, opts, cancel, self, diffPath, base, baseMeta, mode, key]() {
        Loaded out;
        if (!key.isEmpty() && ListCache::read(cacheIndexPath(), key, &out.data)) {
            out.indexed = true;
            out.count = int(out.data.films.size());
            return out;
        }
        FilmListParseResult res = parseFile(path, opts, [self](int pct) {
            if (self)
                QMetaObject::invokeMethod(self, [self, pct] {
                    if (self) emit self->progress(tr("Reading film list …"), pct);
                }, Qt::QueuedConnection);
        }, cancel.get());
        if (!res.ok) {
            out.error = res.error.isEmpty() ? tr("Unknown error") : res.error;
            return out;
        }
        out.count = int(res.films.size());
        if (mode != Mode::Diff && res.total == 0) {
            // e.g. an error page or an empty answer: not worth losing the current list for
            out.error = tr("The file contains no films");
            return out;
        }
        if (mode == Mode::Diff) {
            if (out.count > 0)
                out.data = FilmData::build(FilmData::merge(base, res.films), res.meta.isValid() ? res.meta : baseMeta);
            return out;
        }
        if (!diffPath.isEmpty() && QFileInfo::exists(diffPath)) {
            const FilmListParseResult diff = parseFile(diffPath, opts, {}, cancel.get());
            if (diff.ok && diff.meta.created > res.meta.created && !diff.films.isEmpty()) {
                res.films = FilmData::merge(res.films, diff.films);
                res.meta = diff.meta;
            }
        }
        out.data = FilmData::build(std::move(res.films), res.meta);
        return out;
    }));
}

void FilmListLoader::applyResult(Loaded &&res, Mode mode, const QString &path, const QString &target)
{
    const bool cancelled = m_cancel && m_cancel->load();
    if (mode == Mode::Diff && !cancelled && (!res.error.isEmpty() || res.count == 0)) {
        QFile::remove(path);
        download(m_fullUrl, cacheFullPath(), Mode::Full);
        return;
    }
    if (!res.error.isEmpty()) {
        done(false, tr("Film list could not be read: %1").arg(res.error));
        return;
    }
    if (!target.isEmpty()) {
        QFile::remove(target);
        if (!QFile::rename(path, target)) {
            done(false, tr("Cannot rename %1").arg(path));
            return;
        }
        QSettings s;
        if (mode == Mode::Full) {
            QFile::remove(cacheDiffPath()); // stale
            s.remove(QStringLiteral("filmlist/etag"));
        }
        s.setValue(etagKey(m_etagUrl), m_etag);
    }
    m_store->setData(std::move(res.data));
    const QByteArray options = optionsKey(m_opts);
    if (mode == Mode::Custom)
        m_baseOptions.clear();
    else if (mode == Mode::Full)
        m_baseOptions = options;
    if (!res.indexed && m_baseOptions == options && m_store->size() > 0) {
        // Prepare the next start. Not urgent, the list can already be used.
        QThreadPool::globalInstance()->start([data = m_store->data(), key = indexKey(m_opts)] { ListCache::write(cacheIndexPath(), data, key); });
    }
    done(true, mode == Mode::Diff ? tr("Diff list with %1 films merged").arg(res.count)
                                  : tr("%1 films loaded").arg(m_store->size()));
}

void FilmListLoader::done(bool ok, const QString &msg, bool changed)
{
    m_busy = false;
    m_fromCache = false;
    m_cancel.reset();
    emit progress(QString(), -1);
    emit finished(ok, msg, changed);
}
