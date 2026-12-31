// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "audiothek.h"

#include "appsettings.h"
#include "episodes.h"
#include "xzdecoder.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>

static const char kEtagKey[] = "audiothek/etag";

Audiothek::Audiothek(QNetworkAccessManager *nam, FilmStore *store, QObject *parent)
    : QObject(parent), m_nam(nam), m_store(store)
{
}

QString Audiothek::databasePath() { return AppSettings::dataFile(QStringLiteral("audiothek.db")); }

void Audiothek::open()
{
    if (m_busy)
        return;
    if (QFileInfo::exists(databasePath()))
        load(QString(), true);
    else
        update();
}

void Audiothek::update()
{
    if (m_busy)
        return;
    m_busy = true;
    emit progress(tr("Downloading Audiothek …"));
    m_file = std::make_unique<QFile>(databasePath() + QStringLiteral(".xz.part"));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        done(false, tr("Cannot write %1").arg(m_file->fileName()));
        return;
    }
    QNetworkRequest req{QUrl(m_url)};
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("mbMediathek/") + QCoreApplication::applicationVersion());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);
    const QByteArray etag = QSettings().value(QLatin1String(kEtagKey)).toByteArray();
    if (!etag.isEmpty() && m_store->size() > 0)
        req.setRawHeader("If-None-Match", etag);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        const QByteArray data = reply->readAll();
        if (m_file->write(data) != data.size())
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 done, qint64) {
        emit progress(tr("Downloading Audiothek (%1 MB) …").arg(done / (1024 * 1024)));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QByteArray rest = reply->isOpen() ? reply->readAll() : QByteArray();
        const bool written = m_file->error() == QFileDevice::NoError && m_file->write(rest) == rest.size()
            && m_file->flush();
        const QString path = m_file->fileName(), fileError = m_file->errorString();
        m_file.reset();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 304) {
            QFile::remove(path);
            done(true, tr("The Audiothek is up to date"));
        } else if (!written || reply->error() != QNetworkReply::NoError) {
            QFile::remove(path);
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            done(false, tr("Download failed: %1").arg(!written ? fileError
                                                      : status >= 400 ? tr("the server reports error %1").arg(status)
                                                                      : reply->errorString()));
        } else {
            m_busy = false;
            setProperty("etag", reply->rawHeader("ETag"));
            load(path, false);
        }
    });
}

void Audiothek::load(const QString &xzPath, bool thenUpdate)
{
    m_busy = true;
    emit progress(tr("Reading Audiothek …"));
    auto *watcher = new QFutureWatcher<Result>(this);
    const QString db = databasePath();
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, xzPath, thenUpdate, db] {
        Result r = watcher->future().takeResult();
        watcher->deleteLater();
        if (r.error.isEmpty()) {
            if (!xzPath.isEmpty()) {
                // The new file has been read completely: now it may replace the old one.
                QFile::remove(db);
                if (QFile::rename(db + QStringLiteral(".new"), db))
                    QSettings().setValue(QLatin1String(kEtagKey), property("etag"));
            }
            m_store->setData(std::move(r.data));
        }
        const QString error = r.error;
        done(error.isEmpty(), error.isEmpty() ? tr("%1 audio entries loaded").arg(m_store->size())
                                              : tr("Audiothek could not be read: %1").arg(error));
        if (thenUpdate)
            update();
    });
    watcher->setFuture(QtConcurrent::run([xzPath, db] {
        if (xzPath.isEmpty())
            return readDatabase(db);
        const QString fresh = db + QStringLiteral(".new");
        Result r;
        r.error = unpack(xzPath, fresh);
        QFile::remove(xzPath);
        if (r.error.isEmpty())
            r = readDatabase(fresh);
        if (!r.error.isEmpty())
            QFile::remove(fresh);
        return r;
    }));
}

void Audiothek::done(bool ok, const QString &message)
{
    m_busy = false;
    emit progress(QString());
    emit finished(ok, message);
}

QString Audiothek::unpack(const QString &xzPath, const QString &target)
{
    QFile in(xzPath), out(target);
    if (!in.open(QIODevice::ReadOnly))
        return in.errorString();
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return out.errorString();
    XzDecoder xz;
    auto sink = [&out](const char *d, qsizetype n) { return out.write(d, n) == n; };
    bool ok = true;
    while (ok && !in.atEnd()) {
        const QByteArray chunk = in.read(1 << 20);
        ok = !chunk.isEmpty() && xz.feed(chunk.constData(), chunk.size(), sink);
    }
    ok = ok && xz.finish(sink) && out.flush();
    if (ok)
        return QString();
    return out.error() != QFileDevice::NoError ? out.errorString()
         : !xz.errorString().isEmpty() ? xz.errorString() : tr("Unknown error");
}

Audiothek::Result Audiothek::readDatabase(const QString &path)
{
    Result r;
    const QString name = QStringLiteral("audiothek-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        QSqlQuery q(db);
        if (db.open()) {
            q = QSqlQuery(db);
            q.setForwardOnly(true);
        }
        FilmListMeta meta;
        if (q.exec(QStringLiteral("SELECT value FROM metadata WHERE key = 'created_at_utc'")) && q.next())
            meta.created = QDateTime::fromString(q.value(0).toString(), Qt::ISODateWithMs).toUTC();
        FilmVector items;
        if (q.exec(QStringLiteral(
                "SELECT i.sender, ps.title, c.title, i.title, i.page_url, i.publish_date, i.description, "
                "i.duration_seconds, i.preferred_audio_asset, i.preferred_audio_asset_file_size_bytes "
                "FROM items i JOIN program_sets ps ON ps.id = i.program_set_id "
                "JOIN categories c ON c.id = ps.category_id ORDER BY c.id, ps.id, i.id"))) {
            QHash<QString, QString> pool; // channels and programmes repeat a lot: share storage
            auto shared = [&pool](const QString &s) { return *pool.insert(s, pool.value(s, s)); };
            while (q.next()) {
                Film f;
                f.url = q.value(8).toString().trimmed();
                if (f.url.isEmpty())
                    continue;
                f.sender = shared(q.value(0).toString());
                f.thema = shared(q.value(1).toString().isEmpty() ? q.value(2).toString() : q.value(1).toString());
                f.title = q.value(3).toString();
                f.website = q.value(4).toString().trimmed();
                f.timestamp = QDateTime::fromString(q.value(5).toString(), Qt::ISODateWithMs).toSecsSinceEpoch();
                f.description = q.value(6).toString().toUtf8();
                f.durationSecs = q.value(7).toInt();
                f.sizeMb = int((q.value(9).toLongLong() + 1024 * 1024 - 1) / (1024 * 1024));
                f.set(Film::Audio);
                const SeasonEpisode se = SeasonEpisode::parse(f.title);
                f.season = qint16(se.season);
                f.episode = se.episode;
                items.append(f);
            }
        }
        if (q.lastError().isValid())
            r.error = q.lastError().text();
        else if (items.isEmpty())
            r.error = tr("no entries found");
        else
            r.data = FilmData::build(std::move(items), meta);
        q.clear();
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return r;
}
