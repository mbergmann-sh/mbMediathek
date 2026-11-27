// SPDX-License-Identifier: GPL-3.0-or-later
#include "filmlistloader.h"

#include "filmstore.h"
#include "xzdecoder.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSysInfo>
#include <QTemporaryFile>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace {

bool looksLikeXz(const QByteArray &head)
{
    static const char magic[6] = {char(0xFD), '7', 'z', 'X', 'Z', 0};
    return head.size() >= 6 && memcmp(head.constData(), magic, 6) == 0;
}

class StreamParser
{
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
                        : m_decoder ? m_decoder->errorString() : QStringLiteral("Unbekannter Fehler");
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
        res.error = QStringLiteral("Datei kann nicht geöffnet werden: %1").arg(path);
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
            res.error = QStringLiteral("abgebrochen");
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
        emit finished(false, QStringLiteral("Keine gespeicherte Filmliste vorhanden"));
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
    emit progress(QStringLiteral("Filmliste wird heruntergeladen …"), 0);
    m_file = std::make_unique<QFile>(target + QStringLiteral(".part"));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        done(false, QStringLiteral("Kann %1 nicht schreiben").arg(m_file->fileName()));
        return;
    }
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mbMediathek/0.1"));
    req.setRawHeader("MV-Client", QStringLiteral("mbMediathek,0.1,%1,%2")
                                     .arg(QSysInfo::currentCpuArchitecture(), QSysInfo::prettyProductName())
                                     .toUtf8());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    m_reply = m_nam->get(req);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        if (m_file)
            m_file->write(m_reply->readAll());
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 rec, qint64 total) {
        const int pct = total > 0 ? int(rec * 100 / total) : 0;
        emit progress(QStringLiteral("Filmliste wird heruntergeladen (%1 MB) …").arg(rec / (1024 * 1024)), pct);
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, target, mode] {
        QNetworkReply *r = m_reply;
        r->deleteLater();
        m_file->write(r->readAll());
        m_file->close();
        const QString partName = m_file->fileName();
        m_file.reset();
        if (r->error() != QNetworkReply::NoError) {
            QFile::remove(partName);
            if (mode == Mode::Diff) {
                // Fall back to the full list.
                download(m_fullUrl, cacheFullPath(), Mode::Full);
                return;
            }
            done(false, QStringLiteral("Download fehlgeschlagen: %1").arg(r->errorString()));
            return;
        }
        QFile::remove(target);
        if (!QFile::rename(partName, target)) {
            done(false, QStringLiteral("Kann %1 nicht umbenennen").arg(partName));
            return;
        }
        if (mode == Mode::Full)
            QFile::remove(cacheDiffPath()); // stale
        parseAsync(target, mode, mode == Mode::Custom);
    });
}

void FilmListLoader::parseAsync(const QString &path, Mode mode, bool deleteAfter)
{
    emit progress(QStringLiteral("Filmliste wird gelesen …"), 0);
    m_cancel = std::make_shared<std::atomic_bool>(false);
    auto cancel = m_cancel;
    const FilmListLoadOptions opts = m_opts;
    QPointer<FilmListLoader> self(this);
    auto *watcher = new QFutureWatcher<FilmListParseResult>(this);
    connect(watcher, &QFutureWatcher<FilmListParseResult>::finished, this, [this, watcher, mode, path, deleteAfter] {
        FilmListParseResult res = watcher->result();
        watcher->deleteLater();
        if (deleteAfter)
            QFile::remove(path);
        applyResult(std::move(res), mode);
    });
    watcher->setFuture(QtConcurrent::run([path, opts, cancel, self]() {
        return parseFile(path, opts, [self](int pct) {
            if (self)
                QMetaObject::invokeMethod(self, [self, pct] {
                    if (self) emit self->progress(QStringLiteral("Filmliste wird gelesen …"), pct);
                }, Qt::QueuedConnection);
        }, cancel.get());
    }));
}

void FilmListLoader::applyResult(FilmListParseResult &&res, Mode mode)
{
    if (!res.ok) {
        if (mode == Mode::Diff) {
            download(m_fullUrl, cacheFullPath(), Mode::Full);
            return;
        }
        done(false, QStringLiteral("Filmliste konnte nicht gelesen werden: %1").arg(res.error));
        return;
    }
    const int count = int(res.films.size());
    if (mode == Mode::Diff) {
        if (count == 0) {
            download(m_fullUrl, cacheFullPath(), Mode::Full);
            return;
        }
        m_store->mergeDiff(std::move(res.films), res.meta);
        done(true, QStringLiteral("Diff-Liste mit %1 Filmen eingearbeitet").arg(count));
        return;
    }
    m_store->replace(std::move(res.films), res.meta);

    // When loading the cache at startup, apply a newer cached diff as well.
    if (m_fromCache && QFileInfo::exists(cacheDiffPath())) {
        FilmListParseResult diff = parseFile(cacheDiffPath(), m_opts);
        if (diff.ok && diff.meta.created > m_store->meta().created && !diff.films.isEmpty())
            m_store->mergeDiff(std::move(diff.films), diff.meta);
    }
    done(true, QStringLiteral("%1 Filme geladen").arg(m_store->size()));
}

void FilmListLoader::done(bool ok, const QString &msg)
{
    m_busy = false;
    m_fromCache = false;
    m_cancel.reset();
    emit progress(QString(), -1);
    emit finished(ok, msg);
}
