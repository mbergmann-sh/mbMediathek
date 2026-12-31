// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
// Tests for everything that came with version 1.0
#include "abo.h"
#include "audiothek.h"
#include "blacklist.h"
#include "downloadmanager.h"
#include "episodes.h"
#include "filenamebuilder.h"
#include "filmfilter.h"
#include "filmlistloader.h"
#include "filmstore.h"
#include "history.h"
#include "httpserver.h"
#include "listcache.h"
#include "livetv.h"
#include "mvimport.h"
#include "onlinesearch.h"
#include "programs.h"
#include "savedfilters.h"
#include "tst_v1.h"

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

static QString dataPath(const char *name) { return QStringLiteral(TEST_DATA_DIR "/") + QLatin1String(name); }

static bool writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

static QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static Film film(const QString &sender, const QString &thema, const QString &title, const QString &url)
{
    Film f;
    f.sender = sender;
    f.thema = thema;
    f.title = title;
    f.url = url;
    return f;
}

// Runs statements in an SQLite file. Returns an error or "".
static QString sql(const QString &path, const QStringList &statements)
{
    QString error;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("test"));
        db.setDatabaseName(path);
        if (!db.open())
            error = db.lastError().text();
        for (const QString &s : statements) {
            QSqlQuery q(db);
            if (error.isEmpty() && !q.exec(s))
                error = q.lastError().text() + s;
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("test"));
    return error;
}

void TstV1::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("mbMediathekTest"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_v1"));
    QSettings().clear();
    QDir(AppSettings::dataDir()).removeRecursively();
}

struct Downloads
{
    QTemporaryDir dir;
    AppSettings settings;
    QNetworkAccessManager nam;
    History history{dir.filePath(QStringLiteral("abo.txt"))};
    std::unique_ptr<DownloadManager> dm;
    Downloads()
    {
        settings.downloadDir = dir.filePath(QStringLiteral("dl"));
        settings.fileNamePattern = QStringLiteral("%T");
        dm = std::make_unique<DownloadManager>(&nam, &settings, &history);
        dm->setRetryPolicy({30, 30, 30}, 60000);
    }
    QString file(const QString &name) const { return settings.downloadDir + QLatin1Char('/') + name; }
    const DownloadItem &item() const { return dm->at(0); }
};

static QByteArray randomBody(int size)
{
    QByteArray b(size, Qt::Uninitialized);
    for (int i = 0; i < size; ++i)
        b[i] = char((quint32(i) * 7919u) >> 3);
    return b;
}

// Serves the body with support for "Range".
static HttpServer::Response ranged(const HttpServer::Request &r, const QByteArray &body)
{
    const QByteArray range = r.header("Range");
    if (range.isEmpty())
        return {body};
    const qint64 from = range.mid(6).chopped(1).toLongLong();
    if (from >= body.size())
        return {"", 416, "Content-Range: bytes */" + QByteArray::number(body.size()) + "\r\n"};
    return {body.mid(from), 206};
}

void TstV1::retryAndResume()
{
    Downloads d;
    const QByteArray body = randomBody(200000);
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) {
        HttpServer::Response a = ranged(r, body);
        if (server.requests.size() == 1)
            a.cutAfter = 70000;                      // connection breaks
        else if (server.requests.size() == 2)
            a = {"<html>overloaded</html>", 503};    // must not end up in the film
        return a;
    };
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    QVERIFY(d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal) > 0);
    QVERIFY(done.wait(5000));
    QCOMPARE(done.size(), 1);
    QCOMPARE(d.item().state, DownloadItem::State::Finished);
    QCOMPARE(server.requests.size(), 3);
    QCOMPARE(server.requests.at(2).header("Range"), QByteArray("bytes=70000-"));
    QVERIFY(readFile(d.file("Film.mp4")) == body);
}

void TstV1::giveUp()
{
    Downloads d;
    HttpServer server;
    server.handler = [](const HttpServer::Request &) { return HttpServer::Response{"error", 500}; };
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
    QVERIFY(done.wait(5000));
    QCOMPARE(d.item().state, DownloadItem::State::Failed);
    QCOMPARE(server.requests.size(), 4); // 1 + 3 retries
    QVERIFY(!QFileInfo::exists(d.file("Film.mp4")));
}

void TstV1::clientErrorIsFinal()
{
    Downloads d;
    HttpServer server;
    server.handler = [](const HttpServer::Request &) { return HttpServer::Response{"gone", 404}; };
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
    QVERIFY(done.wait(5000));
    QCOMPARE(d.item().state, DownloadItem::State::Failed);
    QCOMPARE(server.requests.size(), 1);
}

void TstV1::stalledDownload()
{
    Downloads d;
    d.dm->setRetryPolicy({30}, 300);
    const QByteArray body = randomBody(100000);
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) {
        HttpServer::Response a = ranged(r, body);
        if (server.requests.size() == 1) {
            a.cutAfter = 40000;
            a.hang = true; // the connection stays open but nothing comes any more
        }
        return a;
    };
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
    QVERIFY(done.wait(8000));
    QCOMPARE(d.item().state, DownloadItem::State::Finished);
    QVERIFY(readFile(d.file("Film.mp4")) == body);
}

void TstV1::unusablePartFile()
{
    Downloads d;
    const QByteArray body = randomBody(5000);
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) { return ranged(r, body); };
    QDir().mkpath(d.settings.downloadDir);
    QVERIFY(writeFile(d.file("Film.mp4.part"), QByteArray(9000, 'x'))); // longer than the film
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
    QVERIFY(done.wait(5000));
    QCOMPARE(d.item().state, DownloadItem::State::Finished);
    QVERIFY(readFile(d.file("Film.mp4")) == body);
}

void TstV1::completePartFile()
{
    Downloads d;
    const QByteArray body = randomBody(5000);
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) { return ranged(r, body); };
    QDir().mkpath(d.settings.downloadDir);
    QVERIFY(writeFile(d.file("Film.mp4.part"), body)); // complete, only the renaming is missing
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
    QVERIFY(done.wait(5000));
    QCOMPARE(d.item().state, DownloadItem::State::Finished);
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(readFile(d.file("Film.mp4")) == body);
}

void TstV1::writeError()
{
#ifdef Q_OS_LINUX
    // A limit for the file size has the same effect as a full disk.
    Downloads d;
    const QByteArray body = randomBody(3 * 1000 * 1000);
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) { return ranged(r, body); };
    signal(SIGXFSZ, SIG_IGN);
    rlimit old{};
    getrlimit(RLIMIT_FSIZE, &old);
    rlimit small = old;
    small.rlim_cur = 500 * 1000;
    setrlimit(RLIMIT_FSIZE, &small);
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
    const bool finished = done.wait(8000);
    setrlimit(RLIMIT_FSIZE, &old);
    QVERIFY(finished);
    QCOMPARE(d.item().state, DownloadItem::State::Failed);
    QCOMPARE(server.requests.size(), 1); // no use in trying again
    QVERIFY(!QFileInfo::exists(d.file("Film.mp4")));
    // With enough space it goes on where it stopped.
    d.dm->start(d.item().id);
    QVERIFY(done.wait(8000));
    QCOMPARE(d.item().state, DownloadItem::State::Finished);
    QVERIFY(readFile(d.file("Film.mp4")) == body);
#else
    QSKIP("needs setrlimit");
#endif
}

#ifdef Q_OS_UNIX
static QString script(const QTemporaryDir &dir, const QByteArray &text)
{
    const QString path = dir.filePath(QStringLiteral("ffmpeg.sh"));
    writeFile(path, "#!/bin/sh\nfor last; do :; done\n" + text);
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}
#endif

void TstV1::quitWhileDownloading()
{
#ifdef Q_OS_UNIX
    for (const bool stopFirst : {false, true}) {
        Downloads d;
        d.settings.ffmpegPath = script(d.dir, "echo x > \"$last\"\necho time=00:00:01.0\nexec sleep 20\n");
        d.settings.maxParallelDownloads = 3;
        HttpServer server;
        server.handler = [&](const HttpServer::Request &) {
            HttpServer::Response a{QByteArray(100000, 'x')};
            a.cutAfter = 1000;
            a.hang = true;
            return a;
        };
        d.dm->addFilm(film("ARD", "T", "Stream", "http://127.0.0.1:1/a.m3u8"), Resolution::Normal);
        d.dm->addFilm(film("ARD", "T", "Film", server.url("/a.mp4")), Resolution::Normal);
        QTRY_VERIFY(QFileInfo::exists(d.file("Stream.part.mp4")) && server.requests.size() == 1);
        QTest::qWait(100);
        if (stopFirst)
            d.dm->stopAll();
        d.dm.reset(); // used to crash
        QVERIFY(!QFileInfo::exists(d.file("Stream.mp4")));
        QVERIFY(!QFileInfo::exists(d.file("Stream.part.mp4")));
    }
#else
    QSKIP("needs a POSIX shell");
#endif
}

void TstV1::ffmpegFailureLeavesNoFile()
{
#ifdef Q_OS_UNIX
    Downloads d;
    d.dm->setRetryPolicy({30}, 60000);
    d.settings.ffmpegPath = script(d.dir, "echo x > \"$last\"\necho x >> \"$(dirname \"$0\")/calls\"\nexit 1\n");
    QSignalSpy done(d.dm.get(), &DownloadManager::downloadFinished);
    d.dm->addFilm(film("ARD", "T", "Stream", "http://127.0.0.1:1/a.m3u8"), Resolution::Normal);
    QVERIFY(done.wait(5000));
    QCOMPARE(d.item().state, DownloadItem::State::Failed);
    QCOMPARE(readFile(d.dir.filePath("calls")), QByteArray("x\nx\n"));
    QVERIFY(QDir(d.settings.downloadDir).entryList(QDir::Files).isEmpty());
#else
    QSKIP("needs a POSIX shell");
#endif
}

// ---------------------------------------------------------- film list ----

void TstV1::brokenListKeepsCache()
{
    const QByteArray good = readFile(dataPath("sample.json.xz"));
    HttpServer server;
    QByteArray answer = good;
    server.handler = [&](const HttpServer::Request &) { return HttpServer::Response{answer, 200, "ETag: \"1\"\r\n"}; };
    QNetworkAccessManager nam;
    FilmStore store;
    FilmListLoader loader(&nam, &store);
    AppSettings s;
    s.filmListUrl = server.url("/full.xz");
    QSignalSpy done(&loader, &FilmListLoader::finished);
    loader.update(s, true);
    QVERIFY(done.wait(5000));
    QVERIFY(done.takeFirst().at(0).toBool());
    QCOMPARE(store.size(), 6);
    QVERIFY(readFile(FilmListLoader::cacheFullPath()) == good);

    for (const QByteArray &bad : {good.left(good.size() / 2), QByteArray("<html>Wartung</html>"), QByteArray()}) {
        answer = bad;
        loader.update(s, true);
        QVERIFY(done.wait(5000));
        QCOMPARE(done.takeFirst().at(0).toBool(), false);
        QCOMPARE(store.size(), 6);
        QVERIFY(readFile(FilmListLoader::cacheFullPath()) == good);
    }
    QVERIFY(!QFileInfo::exists(FilmListLoader::cacheFullPath() + QStringLiteral(".part")));
}

void TstV1::unchangedList()
{
    const QByteArray good = readFile(dataPath("sample.json.xz"));
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) {
        return r.header("If-None-Match") == "\"7\"" ? HttpServer::Response{"", 304}
                                                     : HttpServer::Response{good, 200, "ETag: \"7\"\r\n"};
    };
    QNetworkAccessManager nam;
    FilmStore store;
    FilmListLoader loader(&nam, &store);
    AppSettings s;
    s.filmListUrl = server.url("/full.xz");
    s.filmListDiffUrl = server.url("/diff.xz");
    QSignalSpy done(&loader, &FilmListLoader::finished);
    loader.update(s, false);
    QVERIFY(done.wait(5000));
    QCOMPARE(done.takeFirst().at(2).toBool(), true);
    QSignalSpy changed(&store, &FilmStore::changed);
    loader.update(s, false);
    QVERIFY(done.wait(5000));
    QCOMPARE(done.at(0).at(0).toBool(), true);
    QCOMPARE(done.takeFirst().at(2).toBool(), false);
    QCOMPARE(changed.size(), 0);
    QCOMPARE(store.size(), 6);
    // "Reload complete film list" and changed load options really load it again
    loader.update(s, true);
    QVERIFY(done.wait(5000));
    QCOMPARE(done.takeFirst().at(2).toBool(), true);
    FilmListLoader::forgetServerState();
    loader.update(s, false);
    QVERIFY(done.wait(5000));
    QCOMPARE(done.takeFirst().at(2).toBool(), true);
}

void TstV1::brokenDiffFallsBack()
{
    const QByteArray good = readFile(dataPath("sample.json.xz"));
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) {
        return HttpServer::Response{r.path == "/diff.xz" ? good.left(100) : good};
    };
    QNetworkAccessManager nam;
    FilmStore store;
    FilmListMeta meta;
    meta.created = QDateTime::currentDateTimeUtc().addSecs(-60);
    store.replace({film("X", "Y", "Z", "http://x/1.mp4")}, meta);
    QVERIFY(store.meta().canUseDiff());
    FilmListLoader loader(&nam, &store);
    AppSettings s;
    s.filmListUrl = server.url("/full.xz");
    s.filmListDiffUrl = server.url("/diff.xz");
    QSignalSpy done(&loader, &FilmListLoader::finished);
    loader.update(s, false);
    QVERIFY(done.wait(5000));
    QCOMPARE(done.at(0).at(0).toBool(), true);
    QCOMPARE(store.size(), 6);
    QCOMPARE(server.requests.size(), 2);
}

// -------------------------------------------------------------- films ----

void TstV1::episodes_data()
{
    QTest::addColumn<QString>("title");
    QTest::addColumn<QString>("expected");
    QTest::newRow("1") << "Der Anfang (S01/E05)" << "S01E05";
    QTest::newRow("2") << "Folge 5: Der Anfang (S2025/E12)" << "S2025E12";
    QTest::newRow("3") << "S3E4 Titel" << "S03E04";
    QTest::newRow("4") << "Titel (Staffel 2, Folge 11)" << "S02E11";
    QTest::newRow("5") << "Titel 2. Staffel Folge 3" << "S02E03";
    QTest::newRow("6") << "Folge 12" << "";                    // season unknown
    QTest::newRow("7") << "GPS123E5" << "";
    QTest::newRow("8") << "Staffellauf der Frauen" << "";
    QTest::newRow("9") << "Tagesschau 20:00 Uhr" << "";
    QTest::newRow("10") << "Staffel 3 - Rückblick" << "";
}

void TstV1::episodes()
{
    QFETCH(QString, title);
    QFETCH(QString, expected);
    QCOMPARE(SeasonEpisode::parse(title).toString(), expected);
}

void TstV1::episodeInFileName()
{
    Film f = film("ARD", "Serie", "Der Anfang", "http://x/a.mp4");
    QCOMPARE(FileNameBuilder::build("%t-%E-%T", f, f.url, 0), QStringLiteral("Serie-Der Anfang"));
    f.season = 1;
    f.episode = 5;
    QCOMPARE(FileNameBuilder::build("%t-%E-%T", f, f.url, 0), QStringLiteral("Serie-S01E05-Der Anfang"));
}

void TstV1::placeholdersInTitle()
{
    // "%s" in a title is text, not a placeholder.
    const Film f = film("ARD", "100 %s", "50%T", "http://x/a.mp4");
    const QString name = FileNameBuilder::build("%t-%T", f, f.url, 0);
    QVERIFY2(!name.contains("ARD"), qPrintable(name));
    QCOMPARE(name.count("50"), 1);
}

static bool sameFilm(const Film &a, const Film &b)
{
    return a.sender == b.sender && a.thema == b.thema && a.title == b.title && a.description == b.description
        && a.url == b.url && a.urlLow == b.urlLow && a.urlHd == b.urlHd && a.urlSubtitle == b.urlSubtitle
        && a.website == b.website && a.geo == b.geo && a.timestamp == b.timestamp && a.durationSecs == b.durationSecs
        && a.sizeMb == b.sizeMb && a.episode == b.episode && a.season == b.season && a.flags == b.flags;
}

static bool sameData(const FilmData &a, const FilmData &b)
{
    if (a.films.size() != b.films.size())
        return false;
    for (int i = 0; i < int(a.films.size()); ++i)
        if (!sameFilm(a.films.at(i), b.films.at(i)))
            return false;
    return a.meta.created == b.meta.created && a.meta.id == b.meta.id && a.senders == b.senders && a.themen == b.themen
        && a.urlIndex == b.urlIndex && a.rankSender == b.rankSender && a.rankThema == b.rankThema && a.rankTitle == b.rankTitle;
}

void TstV1::fastStart()
{
    // Several blocks, with duplicates in both orders and in different blocks
    FilmVector films;
    for (int i = 0; i < 20000; ++i) {
        Film f = film(i % 3 ? "SWR" : "ARD", QStringLiteral("Thema %1").arg(i / 7), QStringLiteral("Ärger %1").arg(i * 7919 % 20000),
                      QStringLiteral("http://x/%1.mp4").arg(i % 17001));
        f.description = "Übersicht " + QByteArray::number(i);
        f.urlHd = QStringLiteral("9|hd.mp4");
        f.urlLow = i % 2 ? QStringLiteral("9|low.mp4") : QString();
        f.urlSubtitle = QStringLiteral("http://x/ut.xml");
        f.website = QStringLiteral("http://x/seite");
        f.geo = i % 5 ? QString() : QStringLiteral("DE-AT");
        f.timestamp = 1'700'000'000 + i;
        f.durationSecs = i;
        f.sizeMb = i + 1;
        f.episode = i % 9;
        f.season = qint16(i % 4);
        f.set(Film::New, i % 2);
        films.append(f);
    }
    FilmListMeta meta;
    meta.created = QDateTime::currentDateTimeUtc();
    meta.id = QStringLiteral("id");
    const FilmData data = FilmData::build(std::move(films), meta);
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("index.dat"));
    QVERIFY(ListCache::write(path, data, "key"));
    FilmData again;
    QVERIFY(!ListCache::read(path, "other", &again));
    QVERIFY(ListCache::read(path, "key", &again));
    QVERIFY(sameData(data, again));
    // Damaged or cut off files are noticed
    QByteArray raw = readFile(path);
    QVERIFY(writeFile(path, raw.left(raw.size() - 100)));
    QVERIFY(!ListCache::read(path, "key", &again));
    raw[raw.size() - 5000] = char(raw.at(raw.size() - 5000) ^ 0x55);
    QVERIFY(writeFile(path, raw));
    QVERIFY(!ListCache::read(path, "key", &again));

    // The loader writes the file after reading the list and uses it at the next start.
    QThreadPool::globalInstance()->waitForDone();
    const QString index = FilmListLoader::cacheIndexPath();
    QFile::remove(index);
    QFile::remove(FilmListLoader::cacheDiffPath());
    QVERIFY(writeFile(FilmListLoader::cacheFullPath(), readFile(dataPath("sample.json.xz"))));
    QNetworkAccessManager nam;
    auto start = [&nam](const FilmListLoadOptions &o, FilmStore &store) {
        FilmListLoader loader(&nam, &store);
        QSignalSpy done(&loader, &FilmListLoader::finished);
        loader.loadCached(o);
        const bool ok = done.wait(5000) && done.at(0).at(0).toBool();
        QThreadPool::globalInstance()->waitForDone();
        return ok;
    };
    FilmListLoadOptions all;
    FilmStore first, second, third, fourth;
    QVERIFY(start(all, first));
    const QDateTime written = QFileInfo(index).lastModified();
    QVERIFY(written.isValid());
    QTest::qWait(30);
    QVERIFY(start(all, second));
    QVERIFY(sameData(first.data(), second.data()));
    QCOMPARE(QFileInfo(index).lastModified(), written);   // read, not written again
    // Other options must not get the old films
    FilmListLoadOptions without = all;
    without.excludedSenders.insert(first.at(0).sender);
    QVERIFY(start(without, third));
    QVERIFY(third.size() < first.size());
    // A damaged file only costs time
    QVERIFY(writeFile(index, "nonsense"));
    QVERIFY(start(all, fourth));
    QVERIFY(sameData(first.data(), fourth.data()));
}

void TstV1::playerArguments()
{
    const QString url = QStringLiteral("https://x/a.mp4");
    QCOMPARE(Programs::playerCommand(QStringLiteral("vlc %f --play-and-exit"), url),
             QStringList({QStringLiteral("vlc"), url, QStringLiteral("--play-and-exit")}));
    QCOMPARE(Programs::playerCommand(QStringLiteral("vlc"), url), QStringList({QStringLiteral("vlc"), url}));
    QVERIFY(Programs::playerCommand(QString(), url).isEmpty());
#ifdef Q_OS_WIN
    // VLC opens an empty playlist for "C:/..."
    QCOMPARE(Programs::playerCommand(QStringLiteral("vlc %f"), QStringLiteral("C:/Users/Ä B/Film 1.mp4")).at(1),
             QStringLiteral("C:\\Users\\Ä B\\Film 1.mp4"));
#else
    QCOMPARE(Programs::playerCommand(QStringLiteral("vlc %f"), QStringLiteral("/home/Ä B/Film 1.mp4")).at(1),
             QStringLiteral("/home/Ä B/Film 1.mp4"));
#endif
}

void TstV1::duplicates()
{
    FilmStore store;
    store.replace({film("ARD", "Tatort", "A", "http://x/1.mp4"), film("ARD", "Tatort", "B", "http://x/2.mp4"),
                   film("SWR", "Tatort", "A", "http://x/1.mp4")}, FilmListMeta());
    FilmFilter f;
    AppSettings s;
    FilmFilter::Context ctx;
    ctx.settings = &s;
    QCOMPARE(f.apply(store, ctx).size(), 3);
    f.hideDuplicates = true;
    QCOMPARE(f.apply(store, ctx).size(), 2);
}

void TstV1::geoBlocked_data()
{
    QTest::addColumn<QString>("geo");
    QTest::addColumn<QString>("country");
    QTest::addColumn<bool>("blocked");
    QTest::newRow("free") << "" << "WELT" << false;
    QTest::newRow("de-de") << "DE" << "DE" << false;
    QTest::newRow("de-at") << "DE" << "AT" << true;
    QTest::newRow("dach") << "DE-AT-CH" << "CH" << false;
    QTest::newRow("dach-eu") << "DE-AT-CH-EU" << "EU" << false;
    QTest::newRow("at-de") << "AT" << "DE" << true;
}

void TstV1::geoBlocked()
{
    QFETCH(QString, geo);
    QFETCH(QString, country);
    QFETCH(bool, blocked);
    Film f = film("ARD", "T", "A", "http://x/1.mp4");
    f.geo = geo;
    QCOMPARE(f.isGeoBlocked(country), blocked);
    FilmStore store;
    store.replace({f}, FilmListMeta());
    AppSettings s;
    s.country = country;
    FilmFilter::Context ctx;
    ctx.settings = &s;
    FilmFilter filter;
    filter.hideGeoBlocked = true;
    QCOMPARE(filter.apply(store, ctx).size(), blocked ? 0 : 1);
}

void TstV1::ranks()
{
    FilmStore store;
    store.replace({film("ZDF", "b", "Zebra", "1"), film("ARD", "Ä", "apfel", "2"), film("ARD", "a", "Apfel", "3"),
                   film("ORF", "c", "Öl", "4")}, FilmListMeta());
    const FilmData &d = store.data();
    QVERIFY(d.rankTitle[1] == d.rankTitle[2]);
    QVERIFY(d.rankTitle[1] < d.rankTitle[3] && d.rankTitle[3] < d.rankTitle[0]); // Ö like O
    QVERIFY(d.rankSender[1] < d.rankSender[3] && d.rankSender[3] < d.rankSender[0]);
    QCOMPARE(store.themen("ARD").size(), 2);
    QCOMPARE(store.indexOfUrl("3"), 2);
    QCOMPARE(store.indexOfUrl("nope"), -1);
}

void TstV1::savedFilters()
{
    QTemporaryDir dir;
    FilmFilter f;
    f.sender = "ARD";
    f.text = "krimi";
    f.minDurationMin = 45;
    f.hideDuplicates = true;
    f.hideGeoBlocked = true;
    f.searchIn = FilmFilter::SearchIn::Everything;
    SavedFilters a;
    a.set("Krimis", f);
    a.set("Alles", FilmFilter());
    QCOMPARE(a.items().at(0).name, QStringLiteral("Alles"));
    a.set("krimis", f); // the same name
    QCOMPARE(a.size(), 2);
    QVERIFY(!a.rename(0, "KRIMIS"));
    QVERIFY(a.save(dir.filePath("f.json")));
    SavedFilters b;
    QVERIFY(b.load(dir.filePath("f.json")));
    QCOMPARE(b.size(), 2);
    QCOMPARE(b.items().at(b.indexOf("Krimis")).filter.toJson(), f.toJson());
    QCOMPARE(b.items().at(1).filter.minDurationMin, 45);
    QVERIFY(b.items().at(1).filter.hideDuplicates && b.items().at(1).filter.hideGeoBlocked);
}

void TstV1::hitCounts()
{
    const FilmVector films{film("ARD", "Tatort", "A", "1"), film("ARD", "Tatort", "B", "2"), film("ZDF", "heute", "C", "3")};
    Abo tatort, none, off, empty;
    tatort.thema = "tatort";
    none.thema = "gibt es nicht";
    off.sender = "ZDF";
    off.active = false;
    QCOMPARE(AboList::countMatches({tatort, none, off, empty}, films), QVector<int>({2, 0, 1, -1}));
    BlacklistRule r, r0;
    r.sender = "ARD";
    r.title = "A";
    QCOMPARE(Blacklist::countMatches({r, r0}, films), QVector<int>({1, -1}));
}

// ------------------------------------------------------------- import ----

void TstV1::importOldVersion()
{
    QTemporaryDir dir;
    QVERIFY(writeFile(dir.filePath("mediathek.xml"), QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<Mediathek>
<Abonnement><Nr>1</Nr><aktiv>true</aktiv><Name>Tatort</Name><Sender>ARD</Sender><Thema>Tatort</Thema><Titel></Titel>
<Thema-Titel></Thema-Titel><Irgendwo></Irgendwo><Mindestdauer>60</Mindestdauer><min_max>true</min_max>
<Zielpfad>Krimi</Zielpfad><letztes_Abo>24.12.2025</letztes_Abo></Abonnement>
<Abonnement><Nr>2</Nr><aktiv>false</aktiv><Name>Käse &amp; Co</Name><Titel>käse</Titel><min_max>false</min_max></Abonnement>
<Blacklist><black-nr>1</black-nr><black-sender>ZDF</black-sender><black-thema>Werbung</black-thema></Blacklist>
</Mediathek>)").toUtf8()));
    QVERIFY(writeFile(dir.filePath("history.txt"), "01.02.2025 |#| Tatort |#| Der Fall  |###|  http://x/1.mp4\nhttp://x/2.mp4\n\n"));
    const MvImport r = MvImport::read(dir.path());
    QCOMPARE(r.errors, QStringList());
    QCOMPARE(r.abos.size(), 2);
    QCOMPARE(r.abos.at(0).name, QStringLiteral("Tatort"));
    QCOMPARE(r.abos.at(0).durationMin, 60);
    QCOMPARE(r.abos.at(0).subDir, QStringLiteral("Krimi"));
    QCOMPARE(r.abos.at(0).lastDownload, QDate(2025, 12, 24));
    QCOMPARE(r.abos.at(1).name, QStringLiteral("Käse & Co"));
    QVERIFY(!r.abos.at(1).active && !r.abos.at(1).durationIsMinimum);
    QCOMPARE(r.rules.size(), 1);
    QCOMPARE(r.rules.at(0).thema, QStringLiteral("Werbung"));
    QCOMPARE(r.seen.size(), 2);
    QCOMPARE(r.seen.value("http://x/1.mp4").date, QDate(2025, 2, 1));
    QVERIFY(MvImport::read(dir.filePath("nothing")).isEmpty());
}

void TstV1::importNewVersion()
{
    QTemporaryDir dir;
    QVERIFY(writeFile(dir.filePath("abo-rules.json"), R"({"version":1,"rules":[{"type":"classic","active":true,"name":"N",
        "sender":"ARD","topic":"T","minimumDurationMinutes":5,"filmLengthMode":"maximum","lastDownloadDate":"2026-01-02"}]})"));
    QVERIFY(writeFile(dir.filePath("blacklist-rules.json"), "{broken"));
    // the XML is only used for what the JSON files do not provide
    QVERIFY(writeFile(dir.filePath("mediathek.xml"), "<M><Abonnement><Name>alt</Name><Thema>x</Thema></Abonnement>"
                                                     "<Blacklist><black-thema>W</black-thema></Blacklist></M>"));
    const QString db = dir.filePath("history.db");
    QCOMPARE(sql(db, {"CREATE TABLE seen_history (id INTEGER PRIMARY KEY, datum DATE, thema TEXT, titel TEXT, url TEXT, source TEXT)",
                      "INSERT INTO seen_history VALUES (1,'2026-03-04','T','A','http://x/1.mp4','FILM')",
                      "INSERT INTO seen_history VALUES (2,'2026-03-04','T','P','http://x/1.mp3','AUDIOTHEK')"}), QString());
    QCOMPARE(sql(dir.filePath("abo-history.db"), {"CREATE TABLE abo_history (datum DATE, thema TEXT, titel TEXT, url TEXT)",
                      "INSERT INTO abo_history VALUES ('2026-03-05','T','B','http://x/2.mp4')"}), QString());
    const QByteArray before = readFile(db);
    const MvImport r = MvImport::read(dir.path());
    QCOMPARE(r.abos.size(), 1);
    QCOMPARE(r.abos.at(0).name, QStringLiteral("N"));
    QVERIFY(!r.abos.at(0).durationIsMinimum);
    QCOMPARE(r.rules.size(), 1);
    QCOMPARE(r.errors, QStringList("blacklist-rules.json"));
    QCOMPARE(r.seen.keys(), QStringList("http://x/1.mp4"));
    QCOMPARE(r.seen.begin()->date, QDate(2026, 3, 4));
    QCOMPARE(r.aboHistory.size(), 1);
    QVERIFY(readFile(db) == before);
}

// ----------------------------------------------------------- services ----

void TstV1::audiothek()
{
    QTemporaryDir dir;
    const QString db = dir.filePath("a.db");
    QCOMPARE(sql(db, {"CREATE TABLE metadata (key TEXT PRIMARY KEY, value TEXT)",
                      "CREATE TABLE categories (id TEXT PRIMARY KEY, title TEXT)",
                      "CREATE TABLE program_sets (id TEXT PRIMARY KEY, category_id TEXT, title TEXT)",
                      "CREATE TABLE items (id TEXT PRIMARY KEY, program_set_id TEXT, title TEXT, page_url TEXT, sender TEXT, "
                      "publish_date TEXT, description TEXT, duration_seconds INTEGER, preferred_audio_asset TEXT, "
                      "preferred_audio_asset_file_size_bytes INTEGER)",
                      "INSERT INTO metadata VALUES ('created_at_utc','2026-05-01T10:00:00Z')",
                      "INSERT INTO categories VALUES ('c','Krimi')",
                      "INSERT INTO program_sets VALUES ('p','c','ARD Radio Tatort')",
                      "INSERT INTO items VALUES ('1','p','Der Fall (S02/E03)','https://www.ardaudiothek.de/1','WDR',"
                      "'2026-04-30T20:00:00+02:00','Text ä',3300,'https://audio.example/1.mp3',52428800)",
                      "INSERT INTO items VALUES ('2','p','ohne Datei','','WDR','','',0,NULL,0)"}), QString());
    const Audiothek::Result r = Audiothek::readDatabase(db);
    QCOMPARE(r.error, QString());
    QCOMPARE(r.data.films.size(), 1);
    const Film &f = r.data.films.at(0);
    QCOMPARE(f.thema, QStringLiteral("ARD Radio Tatort"));
    QCOMPARE(f.sizeMb, 50);
    QCOMPARE(f.episodeString(), QStringLiteral("S02E03"));
    QCOMPARE(f.descriptionText(), QStringLiteral("Text ä"));
    QCOMPARE(f.dateTime().toUTC(), QDateTime(QDate(2026, 4, 30), QTime(18, 0), QTimeZone::utc()));
    QVERIFY(f.has(Film::Audio));
    QCOMPARE(r.data.meta.created, QDateTime(QDate(2026, 5, 1), QTime(10, 0), QTimeZone::utc()));
    QVERIFY(!Audiothek::readDatabase(dataPath("sample.json")).error.isEmpty());

    // download, unpack, keep the old file if the new one is damaged
    QProcess xz;
    xz.start("xz", {"-k", db});
    if (!xz.waitForFinished() || xz.exitCode() != 0)
        QSKIP("needs the xz program");
    QByteArray answer = readFile(db + ".xz");
    HttpServer server;
    server.handler = [&](const HttpServer::Request &q) {
        return q.header("If-None-Match") == "\"a\"" ? HttpServer::Response{"", 304}
                                                     : HttpServer::Response{answer, 200, "ETag: \"a\"\r\n"};
    };
    QNetworkAccessManager nam;
    FilmStore store;
    Audiothek a(&nam, &store);
    a.setUrl(server.url("/audio-db"));
    QSignalSpy done(&a, &Audiothek::finished);
    a.open();
    QVERIFY(done.wait(5000));
    QVERIFY2(done.at(0).at(0).toBool(), qPrintable(done.at(0).at(1).toString()));
    QCOMPARE(store.size(), 1);
    a.update();
    QVERIFY(done.wait(5000));
    QCOMPARE(server.requests.size(), 2);
    QVERIFY(done.at(1).at(0).toBool());
    QSettings().remove("audiothek/etag");
    answer = answer.left(answer.size() / 2);
    a.update();
    QVERIFY(done.wait(5000));
    QCOMPARE(done.at(2).at(0).toBool(), false);
    QVERIFY(readFile(Audiothek::databasePath()) == readFile(db));
    FilmStore store2;
    Audiothek b(&nam, &store2); // next start: first the saved one
    b.setUrl("http://127.0.0.1:1/");
    QSignalSpy done2(&b, &Audiothek::finished);
    b.open();
    QTRY_COMPARE(done2.size(), 2);
    QCOMPARE(done2.at(1).at(0).toBool(), false);
    QCOMPARE(store2.size(), 1);
}

void TstV1::liveTv()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    HttpServer server;
    server.handler = [&](const HttpServer::Request &r) {
        if (r.path == "/v1/channelinfolist")
            return HttpServer::Response{R"({"zdf":{"name":"ZDF","streamUrl":"https://z/m.m3u8"},
                "das_erste":{"name":"Das Erste","streamUrl":"https://a/m.m3u8"},"kaputt":{"name":"X"}})"};
        if (r.path == "/v1/shows/zdf")
            return HttpServer::Response{QStringLiteral(R"({"shows":[{"title":"heute","subtitle":null,"description":null,
                "channel":"zdf","startTime":"%1","endTime":"%2"}]})").arg(now.addSecs(-60).toString(Qt::ISODateWithMs),
                now.addSecs(600).toString(Qt::ISODateWithMs)).toUtf8()};
        return HttpServer::Response{"", 404};
    };
    QNetworkAccessManager nam;
    LiveTv live(&nam);
    live.setBaseUrl(server.url(QString()));
    QSignalSpy changed(&live, &LiveTv::channelChanged);
    live.refresh();
    QTRY_COMPARE(changed.size(), 2);
    QCOMPARE(live.channels().size(), 2);
    QCOMPARE(live.channels().at(0).name, QStringLiteral("Das Erste"));
    QVERIFY(live.channels().at(0).title.isEmpty());
    const LiveTv::Channel &z = live.channels().at(1);
    QCOMPARE(z.title, QStringLiteral("heute"));
    QVERIFY(qAbs(z.end.secsTo(now.addSecs(600))) <= 1);
    live.refresh(); // still up to date: no new requests
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 3);
}

// Redirects the requests to the local server: /<host>/<path>
struct Online
{
    HttpServer server;
    QNetworkAccessManager nam;
    OnlineSearch search{&nam};
    QVector<Film> films;
    QStringList errors;
    Online()
    {
        search.setRequestHook([this](QNetworkRequest &r) {
            const QUrl u = r.url();
            r.setUrl(QUrl(server.url(QLatin1Char('/') + u.host() + u.path(QUrl::FullyEncoded)
                                     + (u.hasQuery() ? QLatin1Char('?') + u.query(QUrl::FullyEncoded) : QString()))));
        });
        QObject::connect(&search, &OnlineSearch::found, &search, [this](const QVector<Film> &f) { films += f; });
        QObject::connect(&search, &OnlineSearch::finished, &search, [this](const QString &e) { errors << e; });
    }
};

void TstV1::onlineArd()
{
    Online o;
    o.server.handler = [](const HttpServer::Request &r) {
        if (r.path.startsWith("/api.ardmediathek.de/search-system/search/vods/ard?query=K%C3%A4se%20%26%20Co&pageNumber=0"))
            return HttpServer::Response{R"({"pagination":{"totalElements":25},"teasers":[{"id":"abc"},{"id":"weg"}]})"};
        if (r.path.contains("pageNumber=1"))
            return HttpServer::Response{R"({"pagination":{"totalElements":25},"teasers":[{"id":"abc"}]})"};
        if (r.path == "/api.ardmediathek.de/page-gateway/pages/ard/item/abc")
            return HttpServer::Response{R"({"widgets":[{"title":"Testfilm","synopsis":"Text","broadcastedOn":"2026-01-02T20:15:00+01:00",
              "show":{"title":"Thema"},"mediaCollection":{"embedded":{"meta":{"durationSeconds":5400},"streams":[
              {"kind":"main","media":[{"url":"https://c/hls.m3u8","maxHResolutionPx":1920},{"url":"https://c/640.mp4","maxHResolutionPx":640},
              {"url":"https://c/1920.mp4","maxHResolutionPx":1920},{"url":"https://c/960.mp4","maxHResolutionPx":960}]},
              {"kind":"sign-language","media":[{"url":"https://c/dgs.mp4","maxHResolutionPx":3000}]}]}}}]})"};
        return HttpServer::Response{"", 410};
    };
    o.search.search(OnlineSearch::Provider::Ard, QStringLiteral("Käse & Co"));
    QTRY_COMPARE(o.errors, QStringList(QString()));
    QCOMPARE(o.films.size(), 1);
    const Film &f = o.films.at(0);
    QCOMPARE(f.title, QStringLiteral("Testfilm"));
    QCOMPARE(f.thema, QStringLiteral("Thema"));
    QCOMPARE(f.url.toString(), QStringLiteral("https://c/960.mp4"));
    QCOMPARE(f.urlFor(Resolution::High), QStringLiteral("https://c/1920.mp4"));
    QCOMPARE(f.urlFor(Resolution::Low), QStringLiteral("https://c/640.mp4"));
    QCOMPARE(f.durationSecs, 5400);
    QCOMPARE(f.website.toString(), QStringLiteral("https://www.ardmediathek.de/video/abc"));
    QVERIFY(o.search.hasMore());
    o.search.loadMore();
    QTRY_COMPARE(o.errors.size(), 2);
    QCOMPARE(o.films.size(), 1); // already known
    QVERIFY(!o.search.hasMore());
    QVERIFY(OnlineSearch::parseArdItem(R"({"widgets":[{"title":"x","mediaCollection":null}]})", "1").url.isEmpty());
}

void TstV1::onlineZdf()
{
    QCOMPARE(OnlineSearch::parseZdfToken(R"(x{"appToken":{"apiToken":"abc-1","expiresAt":"2026"}}y)"), QStringLiteral("abc-1"));
    QCOMPARE(OnlineSearch::parseZdfToken(R"(push([1,"{\"appToken\":{\"expiresAt\":\"2026\",\"apiToken\":\"abc-2\"}}"]))"),
             QStringLiteral("abc-2"));
    QCOMPARE(OnlineSearch::parseZdfToken("<html/>"), QString());

    Online o;
    int tokens = 0;
    o.server.handler = [&](const HttpServer::Request &r) {
        if (r.path == "/www.zdf.de/suche")
            return HttpServer::Response{"{\"appToken\":{\"apiToken\":\"t" + QByteArray::number(++tokens) + "\"}}"};
        if (r.header("api-auth") != "Bearer t2")
            return HttpServer::Response{"{}", 403}; // the first token has expired
        if (r.path.startsWith("/api.zdf.de/graphql?"))
            return HttpServer::Response{R"({"data":{"searchDocuments":{"pageInfo":{"hasNextPage":true,"endCursor":"MjQ="},
                "results":[{"item":{"canonical":"film-100"}},{"item":{"canonical":"weg-100"}}]}}})"};
        if (r.path == "/api.zdf.de/content/documents/film-100.json")
            return HttpServer::Response{R"({"title":"Miami","subtitle":null,"leadParagraph":"Text","editorialDate":"2026-01-21T18:00:00.000+01:00",
                "http://zdf.de/rels/sharing-url":"https://www.zdf.de/film-100","http://zdf.de/rels/brand":{"title":"SOKO"},
                "mainVideoContent":{"http://zdf.de/rels/target":{"duration":2580,"streams":{
                "default":{"http://zdf.de/rels/streams/ptmd-template":"/tmd/2/{playerId}/vod/1"},
                "dgs":{"http://zdf.de/rels/streams/ptmd-template":"/tmd/2/{playerId}/vod/dgs"}}}}})"};
        if (r.path == "/api.zdf.de/tmd/2/android_native_5/vod/1")
            return HttpServer::Response{R"({"priorityList":[{"formitaeten":[{"mimeType":"application/x-mpegURL","qualities":[]},
                {"mimeType":"video/mp4","qualities":[
                {"quality":"low","highestVerticalResolution":360,"audio":{"tracks":[{"class":"main","language":"deu","uri":"https://z/low.mp4"}]}},
                {"quality":"veryhigh","highestVerticalResolution":540,"audio":{"tracks":[{"class":"main","language":"deu","uri":"https://z/vh.mp4"},
                  {"class":"ad","language":"deu","uri":"https://z/ad.mp4"}]}},
                {"quality":"fhd","highestVerticalResolution":1080,"audio":{"tracks":[{"class":"main","language":"deu","uri":"https://z/fhd.mp4"}]}}
                ]}]}],"captions":[{"uri":"https://z/ut.vtt","language":"deu"},{"uri":"https://z/ut.xml","language":"deu"}]})"};
        if (r.path == "/api.zdf.de/tmd/2/android_native_5/vod/dgs")
            return HttpServer::Response{R"({"priorityList":[{"formitaeten":[{"mimeType":"video/mp4","qualities":[
                {"quality":"high","audio":{"tracks":[{"class":"main","language":"deu","uri":"https://z/dgs.mp4"}]}}]}]}]})"};
        return HttpServer::Response{"", 404};
    };
    o.search.search(OnlineSearch::Provider::Zdf, "SOKO");
    QTRY_COMPARE(o.errors, QStringList(QString()));
    QCOMPARE(tokens, 2);
    QCOMPARE(o.films.size(), 3);
    std::sort(o.films.begin(), o.films.end(), [](const Film &a, const Film &b) { return a.title < b.title; });
    const Film &f = o.films.at(0);
    QCOMPARE(f.title, QStringLiteral("Miami"));
    QCOMPARE(f.thema, QStringLiteral("SOKO"));
    QCOMPARE(f.url.toString(), QStringLiteral("https://z/vh.mp4"));
    QCOMPARE(f.urlFor(Resolution::High), QStringLiteral("https://z/fhd.mp4"));
    QCOMPARE(f.urlFor(Resolution::Low), QStringLiteral("https://z/low.mp4"));
    QCOMPARE(f.urlSubtitle.toString(), QStringLiteral("https://z/ut.xml"));
    QCOMPARE(f.durationSecs, 2580);
    QVERIFY(o.films.at(1).has(Film::AudioDescription));
    QCOMPARE(o.films.at(2).title, QStringLiteral("Miami (Gebärdensprache)"));
    QVERIFY(o.search.hasMore());
}

void TstV1::onlineArte()
{
    Online o;
    int limited = 0;
    o.server.handler = [&](const HttpServer::Request &r) {
        if (r.path.startsWith("/api.arte.tv/api/emac/v4/de/web/zones/"))
            return HttpServer::Response{R"({"data":[{"id":"100-000-A_de","programId":"100-000-A","kind":{"isCollection":false},"title":"Film",
                "url":"https://www.arte.tv/de/videos/100-000-A/","genre":{"label":"Doku"}},
                {"id":"RC-000001_de","programId":"RC-000001","kind":{"isCollection":true},"title":"Reihe","url":"https://www.arte.tv/de/videos/RC-000001/reihe/"}],
                "pagination":{"page":1,"pages":2,"totalCount":30}})"};
        if (r.path == "/www.arte.tv/de/videos/RC-000001/reihe/")
            return HttpServer::Response{"...collectionId=RC-000001&subCollectionId=RC-000002&..."};
        if (r.path.startsWith("/api-cdn.arte.tv/") && r.path.contains("subCollectionId=RC-000002"))
            return HttpServer::Response{R"({"data":[{"programId":"200-001-A","kind":{"isCollection":false}}],"pagination":{"pages":1}})"};
        if (r.path == "/api.arte.tv/api/player/v2/config/de/100-000-A" && ++limited == 1)
            return HttpServer::Response{"", 429, "Retry-After: 1\r\n"};
        return HttpServer::Response{R"({"data":{"attributes":{"metadata":{"title":"Titel","subtitle":"Unter","description":"D",
                "link":{"url":"https://www.arte.tv/x"},"duration":{"seconds":3000}},"rights":{"begin":"2026-02-03T04:00:00+00:00"},
                "streams":[{"url":"https://arte/m.m3u8"},{"url":"https://arte/2.m3u8"}]}}})"};
    };
    o.search.search(OnlineSearch::Provider::Arte, "film");
    QTRY_COMPARE_WITH_TIMEOUT(o.errors, QStringList(QString()), 10000);
    QCOMPARE(o.films.size(), 2);
    QCOMPARE(limited, 2);
    std::sort(o.films.begin(), o.films.end(), [](const Film &a, const Film &b) { return a.thema < b.thema; });
    QCOMPARE(o.films.at(0).thema, QStringLiteral("Doku"));
    QCOMPARE(o.films.at(1).thema, QStringLiteral("Reihe"));
    QCOMPARE(o.films.at(0).title, QStringLiteral("Titel - Unter"));
    QVERIFY(o.films.at(0).has(Film::Playlist));
    QVERIFY(o.search.hasMore());
}

void TstV1::onlineError()
{
    Online o;
    o.server.handler = [](const HttpServer::Request &) { return HttpServer::Response{"", 500}; };
    for (auto p : {OnlineSearch::Provider::Ard, OnlineSearch::Provider::Zdf, OnlineSearch::Provider::Arte}) {
        o.errors.clear();
        o.search.search(p, "x");
        QVERIFY(o.search.isBusy());
        QTRY_COMPARE(o.errors.size(), 1);
        QVERIFY(!o.errors.at(0).isEmpty());
        QVERIFY(!o.search.isBusy());
    }
    o.search.search(OnlineSearch::Provider::Ard, "x");
    o.search.cancel();
    QTest::qWait(200);
    QCOMPARE(o.errors.size(), 1); // nothing after cancelling
}

QTEST_GUILESS_MAIN(TstV1)
