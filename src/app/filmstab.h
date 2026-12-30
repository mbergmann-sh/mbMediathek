// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"
#include "filmfilter.h"

#include <QWidget>

class AppContext;
class FilmView;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QMenu;
class QSpinBox;
class QTimer;
class QToolButton;

class FilmsTab : public QWidget
{
    Q_OBJECT
public:
    explicit FilmsTab(AppContext *ctx, QWidget *parent = nullptr);

    FilmView *view() const { return m_view; }
    int visibleCount() const;

public slots:
    void reloadFilterLists();   // after the film list changed
    void applyFilter();
    void createAboFromCurrent();
    void createBlacklistFromCurrent();
    void resetFilter();
    void focusSearch();

signals:
    void statusMessage(const QString &text);
    void filterApplied(int count);

private:
    FilmFilter currentFilter() const;
    void setFilter(const FilmFilter &f);
    void extendMenu(QMenu *menu, const Film &f);
    void reloadSavedFilters(const QString &current);
    void fillSavedMenu(QMenu *menu);
    void saveFilterState() const;
    void restoreFilterState();

    AppContext *m_ctx;
    FilmView *m_view;
    QComboBox *m_sender;
    QComboBox *m_thema;
    QLineEdit *m_search;
    QComboBox *m_searchIn;
    QSpinBox *m_minDur;
    QSpinBox *m_maxDur;
    QSpinBox *m_days;
    QCheckBox *m_onlyNew, *m_onlyHd, *m_onlySub, *m_onlyBookmarks, *m_hideSeen, *m_hideAbos,
        *m_hideTrailer, *m_hideAd, *m_hideSign, *m_onlyLive, *m_hideLive, *m_hideDuplicates, *m_hideGeo;
    QComboBox *m_saved;
    QToolButton *m_savedMenuButton;
    QTimer *m_debounce;
    bool m_updatingLists = false;
    QString m_savedSender, m_savedThema;   // restored once the film list is loaded
    bool m_selectionPending = false;
};
