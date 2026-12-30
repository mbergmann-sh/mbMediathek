// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmlistloader.h"
#include "filmlistparser.h"
#include "filmstore.h"
#include "abo.h"
#include "appsettings.h"
#include "blacklist.h"
#include "downloadmanager.h"
#include "filenamebuilder.h"
#include "filmfilter.h"
#include "history.h"
#include "subtitles.h"
#include "textmatcher.h"

#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <QtTest>

class TstCore : public QObject
{
    Q_OBJECT
private slots:
    void parseXz();
    void parsePlainChunked();
    void loadOptions();
    void urlExpansion();
    void mergeDiff();
    void textMatcher();
    void aboMatching();
    void blacklistAndFilter();
    void fileNames();
    void ttml();
    void historyRoundtrip();
    void directDownload();
    void ffmpegDownload();
    void prepareAndEditDownload();
};

static QString dataPath(const char *name) { return QStringLiteral(TEST_DATA_DIR "/") + QLatin1String(name); }

void TstCore::parseXz()
{
    const FilmListParseResult r = FilmListLoader::parseFile(dataPath("sample.json.xz"), FilmListLoadOptions());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.films.size(), 6);
    QCOMPARE(r.meta.id, QStringLiteral("abc123"));
    QCOMPARE(r.meta.created, QDateTime(QDate(2026, 11, 27), QTime(21, 0), QTimeZone::utc()));

    const Film &a = r.films.at(0);
    QCOMPARE(a.sender, QStringLiteral("ARD"));
    QCOMPARE(a.thema, QStringLiteral("Tagesschau"));
    QCOMPARE(a.durationSecs, 15 * 60);
    QCOMPARE(a.sizeMb, 250);
    QVERIFY(a.has(Film::New));
    QCOMPARE(a.descriptionText(), QStringLiteral("Nachrichten \"aktuell\" mit \"Zitat\"\n").replace(QStringLiteral("\"aktuell\""), QStringLiteral("„aktuell“")));
    QCOMPARE(a.timestamp, qint64(1795809600));

    // compressed sender/thema
    const Film &b = r.films.at(1);
    QCOMPARE(b.sender, QStringLiteral("ARD"));
    QCOMPARE(b.thema, QStringLiteral("Tagesschau"));
    QVERIFY(b.has(Film::SignLanguage));
    QCOMPARE(b.geo, QStringLiteral("DE"));

    QVERIFY(r.films.at(2).has(Film::TrailerTeaser));
    QCOMPARE(r.films.at(2).sender, QStringLiteral("ARD"));

    const Film &z = r.films.at(3);
    QCOMPARE(z.sender, QStringLiteral("ZDF"));
    QVERIFY(z.has(Film::AudioDescription));
    QVERIFY(z.has(Film::Playlist));
    QCOMPARE(z.descriptionText(), QStringLiteral("Beschreibung äöü 😀"));

    QVERIFY(r.films.at(4).has(Film::Livestream));
    QCOMPARE(r.films.at(5).sender, QStringLiteral("Radio Bremen TV"));
}

void TstCore::parsePlainChunked()
{
    QFile f(dataPath("sample.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray all = f.readAll();
    // Feed byte by byte to exercise token boundaries.
    FilmVector films;
    FilmListParser p(FilmListLoadOptions(), [&](Film &&film) { films.push_back(std::move(film)); });
    for (char c : all)
        QVERIFY2(p.feed(&c, 1), qPrintable(p.errorString()));
    QVERIFY(p.finish());
    QCOMPARE(films.size(), 6);
    QCOMPARE(films.at(3).descriptionText(), QStringLiteral("Beschreibung äöü 😀"));
}

void TstCore::loadOptions()
{
    FilmListLoadOptions o;
    o.loadTrailer = false;
    o.loadAudioDescription = false;
    o.loadSignLanguage = false;
    o.loadLivestreams = false;
    const FilmListParseResult r = FilmListLoader::parseFile(dataPath("sample.json.xz"), o);
    QVERIFY(r.ok);
    QCOMPARE(r.films.size(), 2); // Tagesschau + old RB film

    FilmListLoadOptions d;
    d.days = 3650;
    d.excludedSenders.insert(QStringLiteral("ZDF"));
    const FilmListParseResult r2 = FilmListLoader::parseFile(dataPath("sample.json.xz"), d);
    QVERIFY(r2.ok);
    QCOMPARE(r2.films.size(), 4); // ZDF (2) excluded

    // counted from the date of the sample, not from today
    d.days = 30 + int(QDate(2026, 11, 27).daysTo(QDate::currentDate()));
    d.excludedSenders.clear();
    const FilmListParseResult r3 = FilmListLoader::parseFile(dataPath("sample.json.xz"), d);
    QCOMPARE(r3.films.size(), 5); // 2020 film dropped, livestream kept
}

void TstCore::urlExpansion()
{
    const FilmListParseResult r = FilmListLoader::parseFile(dataPath("sample.json"), FilmListLoadOptions());
    QVERIFY(r.ok);
    const Film &a = r.films.at(0);
    QCOMPARE(a.urlFor(Resolution::High), QStringLiteral("https://media.example/ts/2000_hd.mp4"));
    QCOMPARE(a.urlFor(Resolution::Low), QStringLiteral("https://media.example/ts/2000_low.mp4"));
    QCOMPARE(r.films.at(1).urlFor(Resolution::High), r.films.at(1).url);
    QCOMPARE(r.films.at(3).urlFor(Resolution::High), QStringLiteral("https://zdf.example/hj/hd.mp4"));
}

void TstCore::mergeDiff()
{
    FilmStore store;
    FilmListParseResult r = FilmListLoader::parseFile(dataPath("sample.json"), FilmListLoadOptions());
    store.replace(std::move(r.films), r.meta);
    QCOMPARE(store.size(), 6);
    QCOMPARE(store.senders(), QStringList({QStringLiteral("ARD"), QStringLiteral("Radio Bremen TV"), QStringLiteral("ZDF")}));

    FilmVector diff;
    Film changed = store.at(0);
    changed.title = QStringLiteral("Neu");
    diff.push_back(changed);
    Film added;
    added.sender = QStringLiteral("3Sat");
    added.thema = QStringLiteral("Kultur");
    added.url = QStringLiteral("https://x/y.mp4");
    diff.push_back(added);
    FilmListMeta m;
    m.created = QDateTime::currentDateTimeUtc();
    store.mergeDiff(std::move(diff), m);
    QCOMPARE(store.size(), 7);
    const int idx = store.indexOfUrl(QStringLiteral("https://media.example/ts/2000.mp4"));
    QVERIFY(idx >= 0);
    QCOMPARE(store.at(idx).title, QStringLiteral("Neu"));
    QVERIFY(store.indexOfUrl(QStringLiteral("https://media.example/ts/2000_hd.mp4"), true) >= 0);
    QVERIFY(!store.needsUpdate());
}

void TstCore::textMatcher()
{
    QVERIFY(TextMatcher().matches(QStringLiteral("x")));
    TextMatcher m(QStringLiteral("tatort,polizeiruf"));
    QVERIFY(m.matches(QStringLiteral("Der Tatort heute")));
    QVERIFY(m.matches(QStringLiteral("POLIZEIRUF 110")));
    QVERIFY(!m.matches(QStringLiteral("Tagesschau")));
    TextMatcher r(QStringLiteral("#:^tages.*"));
    QVERIFY(r.matches(QStringLiteral("Tagesschau 20 Uhr")));
    QVERIFY(!r.matches(QStringLiteral("Die Tagesschau")));
    TextMatcher bad(QStringLiteral("#:(("));
    QVERIFY(!bad.isValid());
    QVERIFY(!bad.matches(QStringLiteral("x")));
}

static FilmVector sampleFilms()
{
    return FilmListLoader::parseFile(dataPath("sample.json"), FilmListLoadOptions()).films;
}

void TstCore::aboMatching()
{
    const FilmVector films = sampleFilms();
    AboList abos;
    Abo a;
    a.name = QStringLiteral("Tagesschau");
    a.sender = QStringLiteral("ARD");
    a.thema = QStringLiteral("tagesschau");
    a.durationMin = 10;
    abos.add(a);
    QCOMPARE(abos.match(films.at(0)), 0);
    QCOMPARE(abos.match(films.at(2)), -1); // Tatort
    QCOMPARE(abos.match(films.at(3)), -1); // ZDF

    Abo b;
    b.name = QStringLiteral("Irgendwo");
    b.irgendwo = QStringLiteral("vorschau");
    b.durationMin = 5;
    b.durationIsMinimum = false; // max 5 min
    abos.add(b);
    QCOMPARE(abos.match(films.at(2)), 1);
    b.durationMin = 1;
    abos.update(1, b);
    QCOMPARE(abos.match(films.at(2)), -1);
    QCOMPARE(abos.match(films.at(2), false), 1);

    Abo inactive = a;
    inactive.active = false;
    abos.update(0, inactive);
    QCOMPARE(abos.match(films.at(0)), -1);

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("abos.json"));
    QVERIFY(abos.save(path));
    AboList again;
    QVERIFY(again.load(path));
    QCOMPARE(again.size(), 2);
    QCOMPARE(again.at(1).irgendwo, QStringLiteral("vorschau"));
    QVERIFY(!again.at(0).active);
}

void TstCore::blacklistAndFilter()
{
    FilmStore store;
    store.replace(sampleFilms(), FilmListMeta());
    Blacklist bl;
    BlacklistRule r;
    r.sender = QStringLiteral("ARD");
    r.themaTitle = QStringLiteral("trailer");
    bl.add(r);
    AppSettings s;
    FilmFilter::Context ctx;
    ctx.blacklist = &bl;
    ctx.settings = &s;

    FilmFilter f;
    QCOMPARE(f.apply(store, ctx).size(), 5);       // trailer removed
    s.blacklistIsWhitelist = true;
    QCOMPARE(f.apply(store, ctx), QVector<int>({2})); // only trailer
    s.blacklistIsWhitelist = false;
    s.blacklistEnabled = false;
    QCOMPARE(f.apply(store, ctx).size(), 6);

    f.sender = QStringLiteral("ARD");
    QCOMPARE(f.apply(store, ctx).size(), 3);
    f.text = QStringLiteral("gebärden");
    QCOMPARE(f.apply(store, ctx), QVector<int>({1}));
    f.sender.clear();
    f.text = QStringLiteral("äöü");
    QCOMPARE(f.apply(store, ctx).size(), 0);
    f.searchIn = FilmFilter::SearchIn::Everything;
    QCOMPARE(f.apply(store, ctx), QVector<int>({3}));

    FilmFilter g;
    g.onlyLivestreams = true;
    QCOMPARE(g.apply(store, ctx), QVector<int>({4}));
    FilmFilter h;
    h.onlyHd = true;
    QCOMPARE(h.apply(store, ctx), QVector<int>({0, 3}));
    FilmFilter d;
    d.minDurationMin = 20;
    QCOMPARE(d.apply(store, ctx), QVector<int>({3, 4, 5})); // livestream has no duration
    History seen{QString()};
    seen.add(store.at(0).url, QString());
    ctx.seen = &seen;
    FilmFilter hs;
    hs.hideSeen = true;
    QCOMPARE(hs.apply(store, ctx).size(), 5);
}

void TstCore::fileNames()
{
    const FilmVector films = sampleFilms();
    const Film &f = films.at(0);
    QCOMPARE(FileNameBuilder::urlHash(QStringLiteral("abc")), QStringLiteral("0000096354")); // Java "abc".hashCode()
    const QDateTime now(QDate(2026, 11, 28), QTime(8, 30, 5));
    const QString hd = f.urlFor(Resolution::High);
    QCOMPARE(FileNameBuilder::build(QStringLiteral("%s_%t_%T_%q.%S"), f, hd, 0, now),
             QStringLiteral("ARD_Tagesschau_Tagesschau 20_00 Uhr_HD.mp4"));
    QCOMPARE(FileNameBuilder::build(QStringLiteral("%t-%T"), f, f.url, 5, now), QStringLiteral("Tages-Tages"));
    const QString date = f.dateTime().toString(QStringLiteral("yyyyMMdd"));
    QCOMPARE(FileNameBuilder::build(QStringLiteral("%D_%H_%N"), f, f.url, 0, now),
             date + QStringLiteral("_20261128_2000"));
    QCOMPARE(FileNameBuilder::sanitize(QStringLiteral(" a/b:c?. ")), QStringLiteral("a_b_c_"));
    QCOMPARE(FileNameBuilder::suffixFromUrl(QStringLiteral("https://x/y/master.m3u8?x=1")), QStringLiteral("m3u8"));
}

void TstCore::ttml()
{
    const QByteArray in = R"(<?xml version="1.0" encoding="UTF-8"?>
<tt xmlns="http://www.w3.org/ns/ttml" xmlns:ttp="http://www.w3.org/ns/ttml#parameter" ttp:tickRate="10000000">
 <body><div>
  <p begin="00:00:01.500" end="00:00:03.000">Hallo<br/>Welt</p>
  <p begin="40000000t" end="60000000t"><span>Zweite</span> Zeile</p>
  <p begin="10:00:07:12" dur="2s">Frames</p>
 </div></body></tt>)";
    const QString srt = Subtitles::ttmlToSrt(in);
    QCOMPARE(srt, QStringLiteral("1\n00:00:01,500 --> 00:00:03,000\nHallo\nWelt\n\n"
                                 "2\n00:00:04,000 --> 00:00:06,000\nZweite Zeile\n\n"
                                 "3\n10:00:07,400 --> 10:00:09,400\nFrames\n"));
    QCOMPARE(Subtitles::guessSuffix(QString(), "WEBVTT\n\n"), QStringLiteral("vtt"));
}

void TstCore::historyRoundtrip()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("h.txt"));
    History h(path);
    h.add(QStringLiteral("https://a"), QStringLiteral("Titel\tmit Tab"));
    h.add(QStringLiteral("https://b"), QStringLiteral("B"));
    QVERIFY(h.save());
    History h2(path);
    QVERIFY(h2.load());
    QCOMPARE(h2.size(), 2);
    QVERIFY(h2.contains(QStringLiteral("https://a")));
    QCOMPARE(h2.entries().value(QStringLiteral("https://a")).title, QStringLiteral("Titel mit Tab"));
}

void TstCore::directDownload()
{
    // Minimal HTTP server delivering a fixed body.
    const QByteArray body(300 * 1024, 'x');
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    connect(&server, &QTcpServer::newConnection, &server, [&] {
        QTcpSocket *sock = server.nextPendingConnection();
        connect(sock, &QTcpSocket::readyRead, sock, [sock, body] {
            const QByteArray req = sock->readAll();
            if (!req.contains("\r\n\r\n"))
                return;
            QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: video/mp4\r\nContent-Length: "
                + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
            sock->write(resp);
            sock->disconnectFromHost();
        });
    });

    QTemporaryDir dir;
    AppSettings s;
    s.downloadDir = dir.path();
    s.fileNamePattern = QStringLiteral("%t-%T.%S");
    s.writeInfoFile = true;
    QNetworkAccessManager nam;
    History aboHist(dir.filePath(QStringLiteral("abo.txt")));
    DownloadManager dm(&nam, &s, &aboHist);

    Film f;
    f.sender = QStringLiteral("ARD");
    f.thema = QStringLiteral("Test");
    f.title = QStringLiteral("Film");
    f.url = QStringLiteral("http://127.0.0.1:%1/video.mp4").arg(server.serverPort());
    f.description = "Beschreibung";
    QSignalSpy spy(&dm, &DownloadManager::downloadFinished);
    const int id = dm.addFilm(f, Resolution::Normal, QStringLiteral("MeinAbo"));
    QVERIFY(id > 0);
    QCOMPARE(dm.addFilm(f, Resolution::Normal), 0); // duplicate
    QVERIFY(spy.wait(5000));
    QCOMPARE(spy.at(0).at(1).toBool(), true);
    const DownloadItem &it = dm.at(dm.rowOf(id));
    QCOMPARE(it.state, DownloadItem::State::Finished);
    const QString expected = dir.filePath(QStringLiteral("MeinAbo/Test-Film.mp4"));
    QCOMPARE(it.targetPath(), expected);
    QCOMPARE(QFileInfo(expected).size(), qint64(body.size()));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("MeinAbo/Test-Film.txt"))));
    QVERIFY(aboHist.contains(f.url));

    // Persistence
    const QString listPath = dir.filePath(QStringLiteral("downloads.json"));
    QVERIFY(dm.save(listPath));
    DownloadManager dm2(&nam, &s, &aboHist);
    QVERIFY(dm2.load(listPath));
    QCOMPARE(dm2.count(), 1);
    QCOMPARE(dm2.at(0).state, DownloadItem::State::Finished);

    // ffmpeg missing -> failure is reported, not a crash
    s.ffmpegPath = QStringLiteral("/nonexistent/ffmpeg");
    Film h = f;
    h.url = QStringLiteral("http://127.0.0.1:1/x.m3u8");
    const int hid = dm.addFilm(h, Resolution::Normal);
    QVERIFY(spy.wait(5000));
    QCOMPARE(dm.at(dm.rowOf(hid)).state, DownloadItem::State::Failed);
    QCOMPARE(dm.at(dm.rowOf(hid)).fileName, QStringLiteral("Test-Film.mp4"));
}

void TstCore::ffmpegDownload()
{
#ifdef Q_OS_UNIX
    QTemporaryDir dir;
    AppSettings s;
    s.downloadDir = dir.path();
    s.fileNamePattern = QStringLiteral("%s-%T");
    s.ffmpegPath = dataPath("fake_ffmpeg.sh");
    QNetworkAccessManager nam;
    DownloadManager dm(&nam, &s, nullptr);
    Film f;
    f.sender = QStringLiteral("ZDF");
    f.title = QStringLiteral("Stream");
    f.url = QStringLiteral("https://example.invalid/master.m3u8");
    QSignalSpy spy(&dm, &DownloadManager::downloadFinished);
    QSignalSpy changes(&dm, &DownloadManager::itemChanged);
    const int id = dm.addFilm(f, Resolution::Normal);
    QVERIFY(spy.wait(5000));
    const DownloadItem &it = dm.at(dm.rowOf(id));
    QCOMPARE(it.type, DownloadItem::Type::Ffmpeg);
    QCOMPARE(it.state, DownloadItem::State::Finished);
    QCOMPARE(it.fileName, QStringLiteral("ZDF-Stream.mp4"));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("ZDF-Stream.mp4"))));
    QCOMPARE(it.bytesDone, qint64(512 * 1024));
#else
    QSKIP("needs a POSIX shell");
#endif
}

QTEST_GUILESS_MAIN(TstCore)

void TstCore::prepareAndEditDownload()
{
    QTemporaryDir dir;
    AppSettings s;
    s.downloadDir = dir.filePath(QStringLiteral("default"));
    s.fileNamePattern = QStringLiteral("%t-%T");
    s.downloadSubtitles = true;
    QNetworkAccessManager nam;
    DownloadManager dm(&nam, &s, nullptr);

    Film f;
    f.sender = QStringLiteral("ZDF");
    f.thema = QStringLiteral("Doku");
    f.title = QStringLiteral("Berge");
    f.url = QStringLiteral("http://127.0.0.1:1/berge.mp4");
    f.urlHd = QStringLiteral("19|berge_hd.mp4");
    f.urlSubtitle = QStringLiteral("http://127.0.0.1:1/berge.xml");

    // the dialog prepares an item, changes folder/name/options, then adds it
    DownloadItem it = dm.prepareFilm(f, Resolution::High);
    QCOMPARE(it.url, QStringLiteral("http://127.0.0.1:1/berge_hd.mp4"));
    QCOMPARE(it.fileName, QStringLiteral("Doku-Berge.mp4"));
    QCOMPARE(it.targetDir, s.downloadDir);
    QVERIFY(it.saveSubtitle);
    it.targetDir = dir.filePath(QStringLiteral("chosen"));
    it.fileName = QStringLiteral("Mein Film.mp4");
    it.saveSubtitle = false;
    const int id = dm.addItem(it, false);
    QVERIFY(id > 0);
    QCOMPARE(dm.at(dm.rowOf(id)).targetPath(), dir.filePath(QStringLiteral("chosen/Mein Film.mp4")));

    // "Change download": a partial file moves along
    QDir().mkpath(dir.filePath(QStringLiteral("chosen")));
    QFile part(dir.filePath(QStringLiteral("chosen/Mein Film.mp4.part")));
    QVERIFY(part.open(QIODevice::WriteOnly));
    part.write("12345");
    part.close();
    QVERIFY(dm.edit(id, dir.filePath(QStringLiteral("other")), QStringLiteral("Neu.mp4"), true, true));
    const DownloadItem &e = dm.at(dm.rowOf(id));
    QCOMPARE(e.targetPath(), dir.filePath(QStringLiteral("other/Neu.mp4")));
    QVERIFY(e.saveSubtitle && e.writeInfo);
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("other/Neu.mp4.part"))));
    QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("chosen/Mein Film.mp4.part"))));

    // options survive saving and loading the download list
    const QString listPath = dir.filePath(QStringLiteral("downloads.json"));
    QVERIFY(dm.save(listPath));
    s.downloadSubtitles = false;
    DownloadManager dm2(&nam, &s, nullptr);
    QVERIFY(dm2.load(listPath));
    QVERIFY(dm2.at(0).saveSubtitle && dm2.at(0).writeInfo);
}

#include "tst_core.moc"
