// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "audiothek.h"
#include "livetv.h"
#include "onlinesearch.h"

#include <QWidget>

class AppContext;
class FilmView;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTextBrowser;

// Tab "Audiothek": podcasts and radio programmes.
class AudiothekTab : public QWidget
{
    Q_OBJECT
public:
    explicit AudiothekTab(AppContext *ctx, QWidget *parent = nullptr);
    FilmView *view() const { return m_view; }
    Audiothek *source() { return &m_audiothek; }
signals:
    void statusMessage(const QString &text);
protected:
    void showEvent(QShowEvent *e) override;
private:
    void reloadLists();
    void applyFilter();
    AppContext *m_ctx;
    FilmStore m_store;
    Audiothek m_audiothek;
    bool m_opened = false, m_updating = false;
    QComboBox *m_sender, *m_thema;
    QLineEdit *m_search;
    QSpinBox *m_days;
    QPushButton *m_update;
    QLabel *m_info;
    FilmView *m_view;
};

// Tab "Livestreams": the channels with the current programme.
class LiveTab : public QWidget
{
    Q_OBJECT
public:
    explicit LiveTab(AppContext *ctx, QWidget *parent = nullptr);
    LiveTv *source() { return &m_live; }
signals:
    void statusMessage(const QString &text);
protected:
    void showEvent(QShowEvent *e) override;
private:
    int currentChannel() const;
    void rebuild();
    void updateRow(int channel);
    void updateDescription();
    void applySearch();
    void play();
    void showContextMenu(const QPoint &pos);
    AppContext *m_ctx;
    LiveTv m_live;
    QLineEdit *m_search;
    QLabel *m_info;
    QTableWidget *m_table;
    QTextBrowser *m_text;
};

// Tab "Online search": searches directly at ARD, ZDF and ARTE.
class OnlineTab : public QWidget
{
    Q_OBJECT
public:
    explicit OnlineTab(AppContext *ctx, QWidget *parent = nullptr);
    FilmView *view() const { return m_view; }
    OnlineSearch *source(int i) const { return m_search[i]; }
signals:
    void statusMessage(const QString &text);
private:
    void start();
    void more();
    void cancel();
    void showFound();
    void updateState();
    static constexpr int kProviders = 3;
    AppContext *m_ctx;
    OnlineSearch *m_search[kProviders];
    QString m_errors[kProviders];
    FilmStore m_store;
    FilmVector m_found;
    QTimer *m_refresh;
    QComboBox *m_provider;
    QLineEdit *m_text;
    QPushButton *m_go, *m_more;
    QLabel *m_info;
    FilmView *m_view;
    bool m_searched = false;
};
