// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QAbstractTableModel>
#include <QSet>
#include <QVector>

class AppContext;
struct Film;

class FilmTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { ColNr, ColSender, ColThema, ColTitle, ColDate, ColTime, ColDuration, ColSize,
                  ColHd, ColSub, ColGeo, ColAbo, ColCount };

    explicit FilmTableModel(AppContext *ctx, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    void sort(int column, Qt::SortOrder order) override;

    void setRows(QVector<int> rows);
    // Index into FilmStore, or -1.
    int filmIndex(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row) : -1; }
    int rowOfFilm(int filmIndex) const { return m_rows.indexOf(filmIndex); }
    void setBookmarks(const QSet<QString> &urls) { m_bookmarks = urls; refreshAll(); }
    void refreshAll();

private:
    AppContext *m_ctx;
    QVector<int> m_rows;
    QSet<QString> m_bookmarks;
    int m_sortColumn = ColDate;
    Qt::SortOrder m_sortOrder = Qt::DescendingOrder;
};
