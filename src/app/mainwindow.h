// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QDateTime>
#include <QMainWindow>

class AppContext;
class FilmsTab;
class DownloadsTab;
class AbosTab;
class BookmarksTab;
class AudiothekTab;
class LiveTab;
class OnlineTab;
class FilmView;
class QActionGroup;
class QLabel;
class QProgressBar;
class QSystemTrayIcon;
class QTabWidget;
class QToolButton;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppContext *ctx, QWidget *parent = nullptr);

    void start();   // load cache, maybe update
    bool hasTray() const; // icon next to the clock
    void showWindow();

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void createActions();
    void updateFilmList(bool forceFull);
    void loadFromFileOrUrl();
    void openSettings();
    void openBlacklist();
    void onLoadFinished(bool ok, const QString &message, bool changed);
    FilmView *activeView() const;
    void searchAbos();
    void updateTray();
    void notify(const QString &title, const QString &text);
    void checkAutoUpdate();
    void saveState();
    void quit();
    void shutDown();
    void updateStatus();
    void showAbout();
    void updateThemeMenu();

    AppContext *m_ctx;
    QTabWidget *m_tabs;
    FilmsTab *m_films;
    QActionGroup *m_themeGroup = nullptr;
    DownloadsTab *m_downloads;
    AbosTab *m_abos;
    BookmarksTab *m_bookmarks;
    AudiothekTab *m_audiothek;
    LiveTab *m_live;
    OnlineTab *m_online;
    QSystemTrayIcon *m_tray = nullptr;
    QLabel *m_listInfo;
    QLabel *m_countInfo;
    QProgressBar *m_progress;
    QToolButton *m_cancel;
    bool m_startupPhase = true;
    bool m_automatic = false;     // the running update was not started by the user: no dialogs
    bool m_quitting = false;
    QDateTime m_nextAutoUpdate;
};
