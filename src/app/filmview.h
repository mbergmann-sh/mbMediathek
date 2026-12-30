// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QSplitter>
#include <QVector>

class AppContext;
class FilmStore;
class FilmTableModel;
class QMenu;
class QTableView;
class QTextBrowser;

// Table of films with the description below, including everything one can do with a film.
// Used by all tabs that show films or podcasts.
class FilmView : public QSplitter
{
    Q_OBJECT
public:
    // name: prefix of the object names, under which column widths etc. are remembered
    FilmView(AppContext *ctx, FilmStore *store, const QString &name, QWidget *parent = nullptr);

    FilmTableModel *model() const { return m_model; }
    QTableView *table() const { return m_table; }

    // Shows these films of the store. Selected films stay selected if they are still there.
    void setRows(const QVector<int> &rows);

    // Index into the store of the current film, or -1.
    int currentFilm() const;
    // The selected films as copies: the store may change at any time.
    QVector<Film> selectedFilms() const;
    bool isFilmList() const;     // false for Audiothek and online search

public slots:
    void play();
    void save(bool forceDialog = false);
    void bookmark();
    void markSeen(bool seen);

signals:
    void statusMessage(const QString &text);
    // Lets the owner add entries.
    void aboutToShowMenu(QMenu *menu, const Film &film);

private:
    QVector<int> selectedIndexes() const;
    void playFilm(const Film &film, Resolution res);
    void rememberSelection();
    void updateDescription();
    void showContextMenu(const QPoint &pos);

    AppContext *m_ctx;
    FilmStore *m_store;
    FilmTableModel *m_model;
    QTableView *m_table;
    QTextBrowser *m_info;
    QString m_html;
    // Selection while the store is being replaced
    QStringList m_selectedUrls;
    QString m_currentUrl;
};
