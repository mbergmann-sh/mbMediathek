// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QMainWindow>

class AppContext;
class FilmsTab;
class DownloadsTab;
class AbosTab;
class BookmarksTab;
class QActionGroup;
class QLabel;
class QProgressBar;
class QTabWidget;
class QToolButton;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppContext *ctx, QWidget *parent = nullptr);

    void start();   // load cache, maybe update

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void createActions();
    void updateFilmList(bool forceFull);
    void loadFromFileOrUrl();
    void openSettings();
    void openBlacklist();
    void onLoadFinished(bool ok, const QString &message);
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
    QLabel *m_listInfo;
    QLabel *m_countInfo;
    QProgressBar *m_progress;
    QToolButton *m_cancel;
    bool m_startupPhase = true;
};
