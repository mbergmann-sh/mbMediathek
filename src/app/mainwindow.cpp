// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "mainwindow.h"

#include "appcontext.h"
#include "downloadstab.h"
#include "filmstab.h"
#include "listtabs.h"
#include "sendericons.h"
#include "settingsdialog.h"
#include "themes.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QIcon>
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
#include <QVBoxLayout>

MainWindow::MainWindow(AppContext *ctx, QWidget *parent) : QMainWindow(parent), m_ctx(ctx)
{
    setWindowTitle(QStringLiteral("mbMediathek"));
    m_tabs = new QTabWidget;
    m_films = new FilmsTab(ctx);
    m_downloads = new DownloadsTab(ctx);
    m_abos = new AbosTab(ctx);
    m_bookmarks = new BookmarksTab(ctx);
    m_tabs->addTab(m_films, tr("Films"));
    m_tabs->addTab(m_downloads, tr("Downloads"));
    m_tabs->addTab(m_abos, tr("Subscriptions"));
    m_tabs->addTab(m_bookmarks, tr("Bookmarks"));
    setCentralWidget(m_tabs);

    m_listInfo = new QLabel;
    m_countInfo = new QLabel;
    m_progress = new QProgressBar;
    m_progress->setMaximumWidth(260);
    m_progress->setRange(0, 100);
    m_progress->hide();
    m_cancel = new QToolButton;
    m_cancel->setText(tr("Cancel"));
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
        statusBar()->showMessage((ok ? tr("Download finished: %1") : tr("Download failed: %1"))
                                     .arg(it.title), 8000);
    });

    QSettings s;
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    if (!s.contains(QStringLiteral("window/geometry")))
        resize(1400, 860);
    restoreState(s.value(QStringLiteral("window/state")).toByteArray());
    m_tabs->setCurrentIndex(s.value(QStringLiteral("window/tab"), 0).toInt());

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateStatus);
    timer->start(60 * 1000);
}

void MainWindow::createActions()
{
    QStyle *st = style();
    auto *aLoad = new QAction(st->standardIcon(QStyle::SP_BrowserReload), tr("Load film list"), this);
    aLoad->setShortcut(QKeySequence(Qt::Key_F5));
    connect(aLoad, &QAction::triggered, this, [this] { updateFilmList(false); });
    auto *aLoadFull = new QAction(tr("Reload complete film list"), this);
    connect(aLoadFull, &QAction::triggered, this, [this] { updateFilmList(true); });
    auto *aLoadFrom = new QAction(tr("Load film list from file/URL …"), this);
    connect(aLoadFrom, &QAction::triggered, this, &MainWindow::loadFromFileOrUrl);
    auto *aSettings = new QAction(tr("Settings …"), this);
    aSettings->setShortcut(QKeySequence::Preferences);
    connect(aSettings, &QAction::triggered, this, &MainWindow::openSettings);
    auto *aQuit = new QAction(tr("Quit"), this);
    aQuit->setShortcut(QKeySequence::Quit);
    connect(aQuit, &QAction::triggered, this, &QWidget::close);

    auto *aPlay = new QAction(SenderIcons::playIcon(), tr("Play"), this);
    aPlay->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
    connect(aPlay, &QAction::triggered, m_films, &FilmsTab::playSelected);
    auto *aSave = new QAction(st->standardIcon(QStyle::SP_ArrowDown), tr("Save"), this);
    aSave->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    connect(aSave, &QAction::triggered, m_films, &FilmsTab::downloadSelected);
    auto *aBookmark = new QAction(st->standardIcon(QStyle::SP_DialogYesButton), tr("Bookmark"), this);
    aBookmark->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    connect(aBookmark, &QAction::triggered, m_films, &FilmsTab::bookmarkSelected);
    auto *aSeen = new QAction(tr("Mark as watched"), this);
    aSeen->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    connect(aSeen, &QAction::triggered, m_films, [this] { m_films->markSeen(true); });
    auto *aUnseen = new QAction(tr("Mark as unwatched"), this);
    connect(aUnseen, &QAction::triggered, m_films, [this] { m_films->markSeen(false); });
    auto *aSearch = new QAction(tr("Search"), this);
    aSearch->setShortcut(QKeySequence::Find);
    connect(aSearch, &QAction::triggered, this, [this] {
        m_tabs->setCurrentWidget(m_films);
        m_films->focusSearch();
    });
    auto *aAbo = new QAction(tr("Create subscription from film …"), this);
    connect(aAbo, &QAction::triggered, m_films, &FilmsTab::createAboFromCurrent);
    auto *aBl = new QAction(tr("Blacklist entry from film …"), this);
    connect(aBl, &QAction::triggered, m_films, &FilmsTab::createBlacklistFromCurrent);
    auto *aBlacklist = new QAction(tr("Edit blacklist …"), this);
    connect(aBlacklist, &QAction::triggered, this, &MainWindow::openBlacklist);
    auto *aClearSeen = new QAction(tr("Clear watched history"), this);
    connect(aClearSeen, &QAction::triggered, this, [this] {
        if (QMessageBox::question(this, tr("History"), tr("Delete all %1 entries of the watched history?")
                                                                     .arg(m_ctx->seen.size())) == QMessageBox::Yes)
            m_ctx->seen.clear();
    });

    auto *aSearchAbos = new QAction(st->standardIcon(QStyle::SP_FileDialogContentsView), tr("Search subscriptions"), this);
    connect(aSearchAbos, &QAction::triggered, this, [this] {
        const int n = m_ctx->searchAbos();
        statusBar()->showMessage(tr("%1 new subscription downloads created").arg(n), 8000);
        if (n > 0)
            m_tabs->setCurrentWidget(m_downloads);
    });
    auto *aStartAll = new QAction(tr("Start all downloads"), this);
    connect(aStartAll, &QAction::triggered, &m_ctx->downloads, &DownloadManager::startAll);
    auto *aStopAll = new QAction(tr("Stop all downloads"), this);
    connect(aStopAll, &QAction::triggered, &m_ctx->downloads, &DownloadManager::stopAll);
    auto *aOpenDir = new QAction(tr("Open download folder"), this);
    connect(aOpenDir, &QAction::triggered, this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_ctx->settings.downloadDir));
    });

    auto *aAbout = new QAction(tr("About mbMediathek"), this);
    aAbout->setMenuRole(QAction::AboutRole);
    aAbout->setShortcut(QKeySequence::HelpContents);
    connect(aAbout, &QAction::triggered, this, &MainWindow::showAbout);
    auto *aDataDir = new QAction(tr("Open data folder"), this);
    connect(aDataDir, &QAction::triggered, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(AppSettings::dataDir())); });

    QMenu *mFile = menuBar()->addMenu(tr("&File"));
    mFile->addAction(aLoad);
    mFile->addAction(aLoadFull);
    mFile->addAction(aLoadFrom);
    mFile->addSeparator();
    mFile->addAction(aSettings);
    mFile->addAction(aDataDir);
    mFile->addSeparator();
    mFile->addAction(aQuit);
    QMenu *mFilms = menuBar()->addMenu(tr("F&ilms"));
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
    QMenu *mDl = menuBar()->addMenu(tr("D&ownloads"));
    mDl->addAction(aStartAll);
    mDl->addAction(aStopAll);
    mDl->addAction(aOpenDir);
    QMenu *mAbos = menuBar()->addMenu(tr("&Subscriptions"));
    mAbos->addAction(aSearchAbos);
    QMenu *mView = menuBar()->addMenu(tr("&View"));
    const struct { QWidget *page; const char *label; Qt::Key key; } views[] = {
        {m_films, QT_TR_NOOP("&Films"), Qt::Key_1}, {m_downloads, QT_TR_NOOP("&Downloads"), Qt::Key_2},
        {m_abos, QT_TR_NOOP("&Subscriptions"), Qt::Key_3}, {m_bookmarks, QT_TR_NOOP("&Bookmarks"), Qt::Key_4}};
    for (const auto &v : views) {
        QWidget *page = v.page;
        QAction *a = mView->addAction(tr(v.label));
        a->setShortcut(QKeySequence(Qt::CTRL | v.key));
        connect(a, &QAction::triggered, this, [this, page] { m_tabs->setCurrentWidget(page); page->setFocus(); });
    }
    mView->addSeparator();
    QMenu *mTheme = mView->addMenu(tr("&Theme"));
    m_themeGroup = new QActionGroup(this);
    for (const QString &id : Themes::available()) {
        QAction *t = mTheme->addAction(Themes::displayName(id));
        t->setCheckable(true);
        t->setData(id);
        m_themeGroup->addAction(t);
        connect(t, &QAction::triggered, this, [id] { Themes::apply(id); });
    }
    updateThemeMenu();

    QMenu *mHelp = menuBar()->addMenu(tr("&Help"));
    mHelp->addAction(aAbout);

    QToolBar *tb = addToolBar(tr("Tools"));
    tb->setObjectName(QStringLiteral("mainToolbar"));
    tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    tb->addAction(aLoad);
    tb->addSeparator();
    tb->addAction(aPlay);
    tb->addAction(aSave);
    tb->addAction(aBookmark);
    tb->addSeparator();
    tb->addAction(aSearchAbos);
    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    aAbout->setIcon(QIcon(QStringLiteral(":/icons/mbmediathek.png")));
    aAbout->setIconText(tr("About"));
    tb->addAction(aAbout);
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
            statusBar()->showMessage(tr("No film list yet – press F5 to download it."));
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
    box.setWindowTitle(tr("Load film list"));
    box.setText(tr("Where should the film list be loaded from?"));
    QPushButton *file = box.addButton(tr("File …"), QMessageBox::AcceptRole);
    QPushButton *url = box.addButton(tr("URL …"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    QString src;
    if (box.clickedButton() == file) {
        QSettings s;
        src = QFileDialog::getOpenFileName(this, tr("Film list"), s.value(QStringLiteral("paths/filmListFile")).toString(),
                                           tr("Film lists (*.xz *.json);;All files (*)"));
        if (!src.isEmpty())
            s.setValue(QStringLiteral("paths/filmListFile"), src);
    } else if (box.clickedButton() == url) {
        src = QInputDialog::getText(this, tr("Film list"), tr("URL:"), QLineEdit::Normal,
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
        QMessageBox::warning(this, tr("Film list"), message);
    updateStatus();
    if (ok && m_ctx->settings.searchAbosAfterLoad && m_ctx->abos.size() > 0) {
        const int n = m_ctx->searchAbos();
        if (n > 0)
            statusBar()->showMessage(tr("%1 — %2 new subscription downloads").arg(message).arg(n), 8000);
    }
    if (startup && m_ctx->settings.autoUpdateOnStart && m_ctx->store.needsUpdate())
        QTimer::singleShot(500, this, [this] { updateFilmList(false); });
}

void MainWindow::updateStatus()
{
    const FilmListMeta &m = m_ctx->store.meta();
    if (m.isValid()) {
        const qint64 age = m.ageSeconds();
        const QString ageText = age < 2 * 3600 ? tr("%1 minutes").arg(age / 60)
                              : age < 2 * 86400 ? tr("%1 hours").arg(age / 3600)
                                                : tr("%1 days").arg(age / 86400);
        m_listInfo->setText(tr("Film list from %1 (%2 ago)")
                                .arg(m.created.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm")), ageText));
    } else {
        m_listInfo->setText(tr("No film list"));
    }
    m_countInfo->setText(tr("%1 of %2 films").arg(QLocale().toString(m_films->visibleCount()),
                                                                QLocale().toString(m_ctx->store.size())));
}

void MainWindow::updateThemeMenu()
{
    const QString cur = Themes::current();
    for (QAction *a : m_themeGroup->actions())
        a->setChecked(a->data().toString() == cur);
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(m_ctx->settings, m_ctx->store.senders(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString oldLanguage = m_ctx->settings.language;
    m_ctx->settings = dlg.result();
    m_ctx->settings.save();
    if (dlg.theme() != Themes::current()) {
        Themes::apply(dlg.theme());
        updateThemeMenu();
    }
    if (m_ctx->settings.language != oldLanguage)
        QMessageBox::information(this, tr("Language"),
                                 tr("The new language will be used after restarting mbMediathek."));
}

void MainWindow::openBlacklist()
{
    BlacklistDialog dlg(m_ctx, this);
    dlg.exec();
}

void MainWindow::showAbout()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("About mbMediathek"));

    auto *icon = new QLabel;
    icon->setPixmap(QIcon(QStringLiteral(":/icons/mbmediathek.png")).pixmap(96, 96));
    icon->setAlignment(Qt::AlignTop | Qt::AlignHCenter);

    auto *text = new QLabel;
    text->setTextFormat(Qt::RichText);
    text->setOpenExternalLinks(true);
    text->setWordWrap(true);
    text->setTextInteractionFlags(Qt::TextBrowserInteraction);
    text->setText(
        tr("<h2 style=\"margin-bottom:0\">mbMediathek</h2>"
           "<p style=\"margin-top:2px\">Version %1</p>"
           "<p>Searches the media libraries of public broadcasters, plays films and downloads them.</p>"
           "<p><b>© %2 Michael Bergmann</b></p>"
           "<p>This program is free software, licensed under the "
           "<a href=\"https://www.gnu.org/licenses/gpl-3.0.html\">GNU General Public License, version 3 or later</a>. "
           "It comes with ABSOLUTELY NO WARRANTY.</p>"
           "<p>Source code: <a href=\"https://github.com/mbergmann-sh/mbmediathek\">github.com/mbergmann-sh/mbmediathek</a></p>"
           "<p>The film list is provided by the <a href=\"https://mediathekview.de\">MediathekView</a> project. "
           "Films and channel names belong to their respective broadcasters.</p>"
           "<p style=\"color:gray\">Built with Qt %3</p>")
            .arg(QApplication::applicationVersion(), QStringLiteral("2026"), QString::fromLatin1(qVersion())));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    QPushButton *qtButton = buttons->addButton(tr("About Qt"), QDialogButtonBox::HelpRole);
    connect(qtButton, &QPushButton::clicked, &dlg, [&dlg] { QMessageBox::aboutQt(&dlg); });
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

    auto *top = new QHBoxLayout;
    top->addWidget(icon);
    top->addSpacing(12);
    top->addWidget(text, 1);
    auto *lay = new QVBoxLayout(&dlg);
    lay->addLayout(top);
    lay->addWidget(buttons);
    text->setFixedWidth(400);
    lay->setSizeConstraint(QLayout::SetFixedSize);
    dlg.exec();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_ctx->downloads.runningCount() > 0) {
        const auto r = QMessageBox::question(this, tr("Quit"),
                                             tr("%1 downloads are still running. Quit anyway?")
                                                 .arg(m_ctx->downloads.runningCount()));
        if (r != QMessageBox::Yes) {
            e->ignore();
            return;
        }
    }
    QSettings s;
    if (!isFullScreen() && !isMinimized())
        s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    s.setValue(QStringLiteral("window/state"), saveState());
    s.setValue(QStringLiteral("window/tab"), m_tabs->currentIndex());
    m_ctx->downloads.stopAll();
    m_ctx->saveAll();
    e->accept();
}
