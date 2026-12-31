// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
// Tests of the user interface. Run with QT_QPA_PLATFORM=offscreen where there is no screen.
#include "appcontext.h"
#include "filmstab.h"
#include "filmtablemodel.h"
#include "filmview.h"
#include "httpserver.h"
#include "listtabs.h"
#include "mainwindow.h"
#include "mvimport.h"
#include "onlinetabs.h"

#include <QAbstractItemModelTester>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableView>
#include <QTableWidget>
#include <QTabWidget>
#include <QtTest>

class TstApp : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup() { ctx.reset(); }
    void selectionSurvivesSorting();
    void selectionSurvivesUpdate();
    void savedFilters();
    void aboHits();
    void searchAbos();
    void importIsIdempotent();
    void onlineTab();
    void liveTab();
    void mainWindow();

private:
    std::unique_ptr<AppContext> ctx;
};

static FilmVector films(int n)
{
    FilmVector v;
    for (int i = 0; i < n; ++i) {
        Film f;
        f.sender = i % 2 ? QStringLiteral("ARD") : QStringLiteral("ZDF");
        f.thema = QStringLiteral("Thema %1").arg(i % 5);
        f.title = QStringLiteral("Titel %1").arg((i * 37) % n, 4, 10, QLatin1Char('0'));
        f.url = QStringLiteral("http://x/%1.mp4").arg(i);
        f.urlHd = QStringLiteral("http://x/%1_hd.mp4").arg(i);
        f.timestamp = 1700000000 + i * 1000;
        v.push_back(f);
    }
    return v;
}

void TstApp::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("mbMediathekTest"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_app"));
}

void TstApp::init()
{
    QSettings().clear();
    QDir(AppSettings::dataDir()).removeRecursively();
    ctx = std::make_unique<AppContext>();
    ctx->settings.trayIcon = false;
    ctx->settings.downloadDir = AppSettings::dataFile(QStringLiteral("dl"));
}

static QSet<QString> selectedUrls(const FilmView *v)
{
    QSet<QString> s;
    if (v->table()->selectionModel()->hasSelection())
        for (const Film &f : v->selectedFilms())
            s.insert(f.url);
    return s;
}

void TstApp::selectionSurvivesSorting()
{
    ctx->store.replace(films(100), FilmListMeta());
    FilmsTab tab(ctx.get());
    tab.reloadFilterLists();
    FilmView *v = tab.view();
    QAbstractItemModelTester tester(v->model(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    QCOMPARE(v->model()->rowCount(), 100);
    v->table()->selectRow(3);
    v->table()->selectionModel()->select(v->model()->index(10, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
    const QSet<QString> urls = selectedUrls(v);
    const QString current = ctx->store.at(v->currentFilm()).url;
    QCOMPARE(urls.size(), 2);
    for (int c = 0; c < FilmTableModel::ColCount; ++c)
        for (auto o : {Qt::AscendingOrder, Qt::DescendingOrder}) {
            v->table()->sortByColumn(c, o);
            QCOMPARE(selectedUrls(v), urls);
            QCOMPARE(ctx->store.at(v->currentFilm()).url.toString(), current);
        }
}

void TstApp::selectionSurvivesUpdate()
{
    ctx->store.replace(films(100), FilmListMeta());
    FilmsTab tab(ctx.get());
    tab.reloadFilterLists();
    FilmView *v = tab.view();
    v->table()->selectRow(20);
    const QString url = ctx->store.at(v->currentFilm()).url;
    FilmVector changed = films(150);
    std::reverse(changed.begin(), changed.end());
    ctx->store.replace(std::move(changed), FilmListMeta());
    QCOMPARE(v->model()->rowCount(), 150);
    QCOMPARE(ctx->store.at(v->currentFilm()).url.toString(), url);
    QCOMPARE(selectedUrls(v), QSet<QString>{url});
    ctx->store.replace(films(1), FilmListMeta()); // the film is gone
    QCOMPARE(v->currentFilm(), -1);
}

void TstApp::savedFilters()
{
    ctx->store.replace(films(100), FilmListMeta());
    FilmFilter f;
    f.sender = QStringLiteral("ARD");
    f.thema = QStringLiteral("Thema 1");
    ctx->filters.set(QStringLiteral("Mein Filter"), f);
    f.sender = QStringLiteral("Unbekannt");
    ctx->filters.set(QStringLiteral("Zweiter"), f);
    FilmsTab tab(ctx.get());
    tab.reloadFilterLists();
    QComboBox *box = nullptr;
    for (QComboBox *c : tab.findChildren<QComboBox *>())
        if (c->findText(QStringLiteral("Mein Filter")) > 0)
            box = c;
    QVERIFY(box);
    box->setCurrentIndex(1);
    emit box->activated(1);
    QCOMPARE(tab.visibleCount(), 10);
    box->setCurrentIndex(2);
    emit box->activated(2);
    QCOMPARE(tab.visibleCount(), 0); // not "all channels"
    tab.resetFilter();
    QCOMPARE(tab.visibleCount(), 100);
    QCOMPARE(box->currentIndex(), 0);
}

void TstApp::aboHits()
{
    ctx->store.replace(films(100), FilmListMeta());
    AbosTab tab(ctx.get());
    Abo a, b;
    a.name = a.thema = QStringLiteral("Thema 1");
    b.name = b.thema = QStringLiteral("nichts");
    ctx->abos.addAll({a, b});
    auto *t = tab.findChild<QTableWidget *>();
    QTRY_COMPARE(t->item(0, 2)->text(), QStringLiteral("20"));
    QCOMPARE(t->item(1, 2)->text(), QStringLiteral("0"));
    QVERIFY(t->item(1, 2)->foreground().color().red() > 200);
}

void TstApp::searchAbos()
{
    ctx->store.replace(films(100), FilmListMeta());
    Abo a;
    a.name = a.thema = QStringLiteral("Thema 1");
    ctx->abos.add(a);
    // One film was saved in another quality before: it must not come again.
    ctx->aboHistory.add(QStringLiteral("http://x/1.mp4"), QStringLiteral("x"));
    ctx->settings.resolution = Resolution::High;
    QCOMPARE(ctx->searchAbos(), 19);
    QCOMPARE(ctx->abos.at(0).lastDownload, QDate::currentDate());
    QCOMPARE(ctx->searchAbos(), 0);
}

void TstApp::importIsIdempotent()
{
    MvImport m;
    Abo a;
    a.name = a.thema = QStringLiteral("T");
    m.abos = {a, a};
    BlacklistRule r;
    r.thema = QStringLiteral("W");
    m.rules = {r};
    m.seen.insert(QStringLiteral("http://x/1.mp4"), {QDate(2026, 1, 1), QStringLiteral("x")});
    AppContext::ImportCount n = ctx->importData(m);
    QCOMPARE(n.abos, 1);
    QCOMPARE(n.rules, 1);
    QCOMPARE(n.seen, 1);
    n = ctx->importData(m);
    QCOMPARE(n.abos + n.rules + n.seen + n.aboHistory, 0);
    ctx->saveAll();
    AppContext again;
    again.loadAll();
    QCOMPARE(again.abos.size(), 1);
    QCOMPARE(again.blacklist.rules().size(), 1);
    QVERIFY(again.seen.contains(QStringLiteral("http://x/1.mp4")));
}

void TstApp::onlineTab()
{
    HttpServer server;
    server.handler = [](const HttpServer::Request &r) {
        if (r.path.contains("search-system"))
            return HttpServer::Response{"{\"pagination\":{\"totalElements\":2},\"teasers\":[{\"id\":\"a\"},{\"id\":\"b\"}]}"};
        if (r.path.contains("/item/"))
            return HttpServer::Response{"{\"widgets\":[{\"title\":\"Film " + r.path.right(1)
                + "\",\"mediaCollection\":{\"embedded\":{\"streams\":[{\"media\":[{\"url\":\"https://c/" + r.path.right(1)
                + ".mp4\",\"maxHResolutionPx\":960}]}]}}}]}"};
        return HttpServer::Response{"", 500};
    };
    OnlineTab tab(ctx.get());
    for (int i = 0; i < 3; ++i)
        tab.source(i)->setRequestHook([&](QNetworkRequest &r) { r.setUrl(QUrl(server.url(r.url().path() + QLatin1Char('?') + r.url().query()).remove(QRegularExpression(QStringLiteral("\\?$"))))); });
    tab.findChild<QLineEdit *>()->setText(QStringLiteral("film"));
    QTest::keyClick(tab.findChild<QLineEdit *>(), Qt::Key_Return);
    QTRY_COMPARE(tab.view()->model()->rowCount(), 2); // although ZDF and ARTE fail
    tab.view()->table()->selectRow(0);
    QVERIFY(tab.view()->selectedFilms().at(0).title.startsWith(QLatin1String("Film ")));
}

void TstApp::liveTab()
{
    HttpServer server;
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate), end = QDateTime::currentDateTimeUtc().addSecs(3600).toString(Qt::ISODate);
    server.handler = [&](const HttpServer::Request &r) {
        if (r.path.endsWith("channelinfolist"))
            return HttpServer::Response{"{\"zdf\":{\"name\":\"ZDF\",\"streamUrl\":\"https://z\"},\"arte\":{\"name\":\"arte\",\"streamUrl\":\"https://a\"}}"};
        return HttpServer::Response{("{\"shows\":[{\"title\":\"Sendung " + QString::fromLatin1(r.path.right(3)) + "\",\"startTime\":\"" + now + "\",\"endTime\":\"" + end + "\"}]}").toUtf8()};
    };
    LiveTab tab(ctx.get());
    tab.source()->setBaseUrl(server.url(QString()));
    tab.show();
    auto *t = tab.findChild<QTableWidget *>();
    QTRY_VERIFY(t->rowCount() == 2 && t->item(1, 3)->text() == QLatin1String("Sendung zdf"));
    QVERIFY(!t->item(0, 1)->text().isEmpty());
    tab.findChild<QLineEdit *>()->setText(QStringLiteral("zdf"));
    QVERIFY(t->isRowHidden(0) && !t->isRowHidden(1));
}

void TstApp::mainWindow()
{
    ctx->settings.autoUpdateOnStart = false;
    ctx->settings.save();
    MainWindow w(ctx.get());
    w.show();
    w.start();
    ctx->store.replace(films(50), FilmListMeta());
    auto *tabs = w.findChild<QTabWidget *>();
    QCOMPARE(tabs->count(), 7);
    QVERIFY(!QApplication::quitOnLastWindowClosed());
    for (int i = 0; i < 4; ++i)
        tabs->setCurrentIndex(i);
    w.close();
    QVERIFY(QFileInfo::exists(AppSettings::dataFile(QStringLiteral("filters.json"))));
}

QTEST_MAIN(TstApp)

#include "tst_app.moc"
