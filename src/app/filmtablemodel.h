// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QAbstractTableModel>
#include <QSet>
#include <QVector>

class AppContext;
class FilmStore;
struct Film;

class FilmTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { ColNr, ColSender, ColThema, ColTitle, ColDate, ColTime, ColDuration, ColSize,
                  ColHd, ColSub, ColGeo, ColAbo, ColEpisode, ColCount };

    // Shows films of the given store, which is not necessarily the film list.
    FilmTableModel(AppContext *ctx, const FilmStore *store, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    void sort(int column, Qt::SortOrder order) override;

    void setRows(QVector<int> rows);
    // Index into FilmStore, or -1.
    int filmIndex(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row) : -1; }
    const QVector<int> &rows() const { return m_rows; }
    void setBookmarks(const QSet<QString> &urls) { m_bookmarks = urls; refreshAll(); }
    void refreshAll();

private:
    int aboOf(int film) const;

    AppContext *m_ctx;
    const FilmStore *m_store;
    QVector<int> m_rows;
    QSet<QString> m_bookmarks;
    // Every cell of a row asks for the subscription: remember the last answer.
    mutable int m_aboFilm = -1;
    mutable int m_abo = -1;
    int m_sortColumn = ColDate;
    Qt::SortOrder m_sortOrder = Qt::DescendingOrder;
};
