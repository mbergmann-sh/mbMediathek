// SPDX-License-Identifier: GPL-3.0-or-later
#include "mainwindow.h"

#include "appcontext.h"
#include "downloadstab.h"
#include "filmstab.h"
#include "listtabs.h"
#include "settingsdialog.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>

MainWindow::MainWindow(AppContext *ctx, QWidget *parent) : QMainWindow(parent), m_ctx(ctx)
{
    setWindowTitle(QStringLiteral("mbMediathek"));
    m_tabs = new QTabWidget;
    m_films = new FilmsTab(ctx);
    m_downloads = new DownloadsTab(ctx);
    m_abos = new AbosTab(ctx);
    m_bookmarks = new BookmarksTab(ctx);
    m_tabs->addTab(m_films, QStringLiteral("Filme"));
    m_tabs->addTab(m_downloads, QStringLiteral("Downloads"));
    m_tabs->addTab(m_abos, QStringLiteral("Abos"));
    m_tabs->addTab(m_bookmarks, QStringLiteral("Merkliste"));
    setCentralWidget(m_tabs);

    m_listInfo = new QLabel;
    m_countInfo = new QLabel;
    m_progress = new QProgressBar;
    m_progress->setMaximumWidth(260);
    m_progress->setRange(0, 100);
    m_progress->hide();
    m_cancel = new QToolButton;
    m_cancel->setText(QStringLiteral("Abbrechen"));
    m_cancel->hide();
    connect(m_cancel, &QToolButton::clicked, &ctx->loader, &FilmListLoader::cancel);
    statusBar()->addWidget(m_countInfo);
    statusBar()->addPermanentWidget(m_progress);
    statusBar()->addPermanentWidget(m_cancel);
    statusBar()->addPermanentWidget(m_listInfo);

    createActions();

    auto status = [this](const QString &t) { statusBar()->showMessage(t, 5000); };
    connect(m_films, &FilmsTab::statusMessage, this, status);
    connect(m_downloads, &DownloadsTab::statusMessage, this, status);
    connect(m_abos, &AbosTab::statusMessage, this, status);
    connect(m_bookmarks, &BookmarksTab::statusMessage, this, status);
    connect(m_films, &FilmsTab::filterApplied, this, &MainWindow::updateStatus);
    connect(&ctx->loader, &FilmListLoader::progress, this, [this](const QString &text, int pct) {
        if (pct < 0) {
            m_progress->hide();
            m_cancel->hide();
            return;
        }
        m_progress->show();
        m_cancel->show();
        m_progress->setValue(pct);
        m_progress->setFormat(text + QStringLiteral(" %p %"));
    });
    connect(&ctx->loader, &FilmListLoader::finished, this, &MainWindow::onLoadFinished);
    connect(&ctx->downloads, &DownloadManager::downloadFinished, this, [this](int id, bool ok) {
        const int row = m_ctx->downloads.rowOf(id);
        if (row < 0)
            return;
        const DownloadItem &it = m_ctx->downloads.at(row);
        statusBar()->showMessage((ok ? QStringLiteral("Download fertig: %1") : QStringLiteral("Download fehlgeschlagen: %1"))
                                     .arg(it.title), 8000);
    });

    QSettings s;
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    if (!s.contains(QStringLiteral("window/geometry")))
        resize(1400, 860);
    m_tabs->setCurrentIndex(s.value(QStringLiteral("window/tab"), 0).toInt());

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateStatus);
    timer->start(60 * 1000);
}

void MainWindow::createActions()
{
    QStyle *st = style();
    auto *aLoad = new QAction(st->standardIcon(QStyle::SP_BrowserReload), QStringLiteral("Filmliste laden"), this);
    aLoad->setShortcut(QKeySequence(Qt::Key_F5));
    connect(aLoad, &QAction::triggered, this, [this] { updateFilmList(false); });
    auto *aLoadFull = new QAction(QStringLiteral("Komplette Filmliste neu laden"), this);
    connect(aLoadFull, &QAction::triggered, this, [this] { updateFilmList(true); });
    auto *aLoadFrom = new QAction(QStringLiteral("Filmliste aus Datei/URL laden …"), this);
    connect(aLoadFrom, &QAction::triggered, this, &MainWindow::loadFromFileOrUrl);
    auto *aSettings = new QAction(QStringLiteral("Einstellungen …"), this);
    aSettings->setShortcut(QKeySequence::Preferences);
    connect(aSettings, &QAction::triggered, this, &MainWindow::openSettings);
    auto *aQuit = new QAction(QStringLiteral("Beenden"), this);
    aQuit->setShortcut(QKeySequence::Quit);
    connect(aQuit, &QAction::triggered, this, &QWidget::close);

    auto *aPlay = new QAction(st->standardIcon(QStyle::SP_MediaPlay), QStringLiteral("Abspielen"), this);
    aPlay->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
    connect(aPlay, &QAction::triggered, m_films, &FilmsTab::playSelected);
    auto *aSave = new QAction(st->standardIcon(QStyle::SP_ArrowDown), QStringLiteral("Speichern"), this);
    aSave->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    connect(aSave, &QAction::triggered, m_films, &FilmsTab::downloadSelected);
    auto *aBookmark = new QAction(st->standardIcon(QStyle::SP_DialogYesButton), QStringLiteral("Merken"), this);
    aBookmark->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    connect(aBookmark, &QAction::triggered, m_films, &FilmsTab::bookmarkSelected);
    auto *aSeen = new QAction(QStringLiteral("Als gesehen markieren"), this);
    aSeen->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    connect(aSeen, &QAction::triggered, m_films, [this] { m_films->markSeen(true); });
    auto *aUnseen = new QAction(QStringLiteral("Als ungesehen markieren"), this);
    connect(aUnseen, &QAction::triggered, m_films, [this] { m_films->markSeen(false); });
    auto *aSearch = new QAction(QStringLiteral("Suchen"), this);
    aSearch->setShortcut(QKeySequence::Find);
    connect(aSearch, &QAction::triggered, this, [this] {
        m_tabs->setCurrentWidget(m_films);
        m_films->focusSearch();
    });
    auto *aAbo = new QAction(QStringLiteral("Abo aus Film anlegen …"), this);
    connect(aAbo, &QAction::triggered, m_films, &FilmsTab::createAboFromCurrent);
    auto *aBl = new QAction(QStringLiteral("Blacklist-Eintrag aus Film …"), this);
    connect(aBl, &QAction::triggered, m_films, &FilmsTab::createBlacklistFromCurrent);
    auto *aBlacklist = new QAction(QStringLiteral("Blacklist bearbeiten …"), this);
    connect(aBlacklist, &QAction::triggered, this, &MainWindow::openBlacklist);
    auto *aClearSeen = new QAction(QStringLiteral("Gesehen-Historie löschen"), this);
    connect(aClearSeen, &QAction::triggered, this, [this] {
        if (QMessageBox::question(this, QStringLiteral("Historie"), QStringLiteral("Alle %1 Einträge der Gesehen-Historie löschen?")
                                                                     .arg(m_ctx->seen.size())) == QMessageBox::Yes)
            m_ctx->seen.clear();
    });

    auto *aSearchAbos = new QAction(st->standardIcon(QStyle::SP_FileDialogContentsView), QStringLiteral("Abos suchen"), this);
    connect(aSearchAbos, &QAction::triggered, this, [this] {
        const int n = m_ctx->searchAbos();
        statusBar()->showMessage(QStringLiteral("%1 neue Abo-Downloads angelegt").arg(n), 8000);
        if (n > 0)
            m_tabs->setCurrentWidget(m_downloads);
    });
    auto *aStartAll = new QAction(QStringLiteral("Alle Downloads starten"), this);
    connect(aStartAll, &QAction::triggered, &m_ctx->downloads, &DownloadManager::startAll);
    auto *aStopAll = new QAction(QStringLiteral("Alle Downloads stoppen"), this);
    connect(aStopAll, &QAction::triggered, &m_ctx->downloads, &DownloadManager::stopAll);
    auto *aOpenDir = new QAction(QStringLiteral("Downloadordner öffnen"), this);
    connect(aOpenDir, &QAction::triggered, this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_ctx->settings.downloadDir));
    });

    auto *aAbout = new QAction(QStringLiteral("Über mbMediathek"), this);
    connect(aAbout, &QAction::triggered, this, &MainWindow::showAbout);
    auto *aDataDir = new QAction(QStringLiteral("Datenordner öffnen"), this);
    connect(aDataDir, &QAction::triggered, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(AppSettings::dataDir())); });

    QMenu *mFile = menuBar()->addMenu(QStringLiteral("&Datei"));
    mFile->addAction(aLoad);
    mFile->addAction(aLoadFull);
    mFile->addAction(aLoadFrom);
    mFile->addSeparator();
    mFile->addAction(aSettings);
    mFile->addAction(aDataDir);
    mFile->addSeparator();
    mFile->addAction(aQuit);
    QMenu *mFilms = menuBar()->addMenu(QStringLiteral("&Filme"));
    mFilms->addAction(aSearch);
    mFilms->addAction(aPlay);
    mFilms->addAction(aSave);
    mFilms->addAction(aBookmark);
    mFilms->addAction(aSeen);
    mFilms->addAction(aUnseen);
    mFilms->addSeparator();
    mFilms->addAction(aAbo);
    mFilms->addAction(aBl);
    mFilms->addAction(aBlacklist);
    mFilms->addSeparator();
    mFilms->addAction(aClearSeen);
    QMenu *mDl = menuBar()->addMenu(QStringLiteral("D&ownloads"));
    mDl->addAction(aStartAll);
    mDl->addAction(aStopAll);
    mDl->addAction(aOpenDir);
    QMenu *mAbos = menuBar()->addMenu(QStringLiteral("&Abos"));
    mAbos->addAction(aSearchAbos);
    QMenu *mHelp = menuBar()->addMenu(QStringLiteral("&Hilfe"));
    mHelp->addAction(aAbout);

    QToolBar *tb = addToolBar(QStringLiteral("Werkzeuge"));
    tb->setObjectName(QStringLiteral("mainToolbar"));
    tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    tb->addAction(aLoad);
    tb->addSeparator();
    tb->addAction(aPlay);
    tb->addAction(aSave);
    tb->addAction(aBookmark);
    tb->addSeparator();
    tb->addAction(aSearchAbos);
}

void MainWindow::start()
{
    m_ctx->loadAll();
    if (QFileInfo::exists(FilmListLoader::cacheFullPath())) {
        m_ctx->loader.loadCached(m_ctx->settings.loadOptions);
    } else {
        m_startupPhase = false;
        updateStatus();
        if (m_ctx->settings.autoUpdateOnStart)
            updateFilmList(true);
        else
            statusBar()->showMessage(QStringLiteral("Noch keine Filmliste vorhanden – F5 lädt sie herunter."));
    }
}

void MainWindow::updateFilmList(bool forceFull)
{
    if (m_ctx->loader.isBusy())
        return;
    m_ctx->loader.update(m_ctx->settings, forceFull);
}

void MainWindow::loadFromFileOrUrl()
{
    if (m_ctx->loader.isBusy())
        return;
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Filmliste laden"));
    box.setText(QStringLiteral("Woher soll die Filmliste geladen werden?"));
    QPushButton *file = box.addButton(QStringLiteral("Datei …"), QMessageBox::AcceptRole);
    QPushButton *url = box.addButton(QStringLiteral("URL …"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    QString src;
    if (box.clickedButton() == file) {
        src = QFileDialog::getOpenFileName(this, QStringLiteral("Filmliste"), QString(),
                                           QStringLiteral("Filmlisten (*.xz *.json);;Alle Dateien (*)"));
    } else if (box.clickedButton() == url) {
        src = QInputDialog::getText(this, QStringLiteral("Filmliste"), QStringLiteral("URL:"), QLineEdit::Normal,
                                    m_ctx->settings.filmListUrl);
    }
    if (!src.trimmed().isEmpty())
        m_ctx->loader.loadFrom(src.trimmed(), m_ctx->settings.loadOptions);
}

void MainWindow::onLoadFinished(bool ok, const QString &message)
{
    const bool startup = m_startupPhase;
    m_startupPhase = false;
    statusBar()->showMessage(message, 8000);
    if (!ok && !startup)
        QMessageBox::warning(this, QStringLiteral("Filmliste"), message);
    updateStatus();
    if (ok && m_ctx->settings.searchAbosAfterLoad && m_ctx->abos.size() > 0) {
        const int n = m_ctx->searchAbos();
        if (n > 0)
            statusBar()->showMessage(QStringLiteral("%1 — %2 neue Abo-Downloads").arg(message).arg(n), 8000);
    }
    if (startup && m_ctx->settings.autoUpdateOnStart && m_ctx->store.needsUpdate())
        QTimer::singleShot(500, this, [this] { updateFilmList(false); });
}

void MainWindow::updateStatus()
{
    const FilmListMeta &m = m_ctx->store.meta();
    if (m.isValid()) {
        const qint64 age = m.ageSeconds();
        const QString ageText = age < 2 * 3600 ? QStringLiteral("%1 Minuten").arg(age / 60)
                              : age < 2 * 86400 ? QStringLiteral("%1 Stunden").arg(age / 3600)
                                                : QStringLiteral("%1 Tagen").arg(age / 86400);
        m_listInfo->setText(QStringLiteral("Filmliste vom %1 (vor %2)")
                                .arg(m.created.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm")), ageText));
    } else {
        m_listInfo->setText(QStringLiteral("Keine Filmliste"));
    }
    m_countInfo->setText(QStringLiteral("%1 von %2 Filmen").arg(QLocale().toString(m_films->visibleCount()),
                                                                QLocale().toString(m_ctx->store.size())));
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(m_ctx->settings, m_ctx->store.senders(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_ctx->settings = dlg.result();
    m_ctx->settings.save();
}

void MainWindow::openBlacklist()
{
    BlacklistDialog dlg(m_ctx, this);
    dlg.exec();
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, QStringLiteral("Über mbMediathek"),
                       QStringLiteral("<h3>mbMediathek 0.1</h3>"
                                      "<p>Durchsucht die Mediatheken öffentlich-rechtlicher Sender auf Basis der "
                                      "Filmliste von MediathekView, spielt Filme ab und lädt sie herunter.</p>"
                                      "<p>Qt %1 · Lizenz: GPL-3.0-or-later</p>"
                                      "<p>Die Filmliste stammt vom Projekt "
                                      "<a href=\"https://mediathekview.de\">MediathekView</a>.</p>")
                           .arg(QString::fromLatin1(qVersion())));
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_ctx->downloads.runningCount() > 0) {
        const auto r = QMessageBox::question(this, QStringLiteral("Beenden"),
                                             QStringLiteral("Es laufen noch %1 Downloads. Trotzdem beenden?")
                                                 .arg(m_ctx->downloads.runningCount()));
        if (r != QMessageBox::Yes) {
            e->ignore();
            return;
        }
    }
    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    s.setValue(QStringLiteral("window/tab"), m_tabs->currentIndex());
    m_ctx->downloads.stopAll();
    m_ctx->saveAll();
    e->accept();
}
