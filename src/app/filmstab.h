// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"
#include "filmfilter.h"

#include <QWidget>

class AppContext;
class FilmTableModel;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableView;
class QTextBrowser;
class QTimer;

class FilmsTab : public QWidget
{
    Q_OBJECT
public:
    explicit FilmsTab(AppContext *ctx, QWidget *parent = nullptr);

    // Index into the FilmStore of the current film, or -1.
    int currentFilm() const;
    QVector<int> selectedFilms() const;
    int visibleCount() const;

public slots:
    void reloadFilterLists();   // after the film list changed
    void applyFilter();
    void playSelected();
    void downloadSelected();
    void bookmarkSelected();
    void markSeen(bool seen);
    void createAboFromCurrent();
    void createBlacklistFromCurrent();
    void resetFilter();
    void focusSearch();

signals:
    void statusMessage(const QString &text);
    void filterApplied(int count);

private:
    FilmFilter currentFilter() const;
    void updateDescription();
    void showContextMenu(const QPoint &pos);
    void saveFilterState() const;
    void saveSelected(bool forceDialog);
    void restoreFilterState();

    AppContext *m_ctx;
    FilmTableModel *m_model;
    QTableView *m_table;
    QTextBrowser *m_info;
    QComboBox *m_sender;
    QComboBox *m_thema;
    QLineEdit *m_search;
    QComboBox *m_searchIn;
    QSpinBox *m_minDur;
    QSpinBox *m_maxDur;
    QSpinBox *m_days;
    QCheckBox *m_onlyNew, *m_onlyHd, *m_onlySub, *m_onlyBookmarks, *m_hideSeen, *m_hideAbos,
        *m_hideTrailer, *m_hideAd, *m_hideSign, *m_onlyLive, *m_hideLive;
    QTimer *m_debounce;
    bool m_updatingLists = false;
    QString m_savedSender, m_savedThema;   // restored once the film list is loaded
    bool m_selectionPending = false;
};
