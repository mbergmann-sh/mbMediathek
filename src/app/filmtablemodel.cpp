// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmtablemodel.h"
#include "sendericons.h"

#include "appcontext.h"

#include <QBrush>
#include <functional>
#include <QFont>
#include <QPalette>
#include <QGuiApplication>
#include <algorithm>

FilmTableModel::FilmTableModel(AppContext *ctx, const FilmStore *store, QObject *parent)
    : QAbstractTableModel(parent), m_ctx(ctx), m_store(store)
{
}

int FilmTableModel::aboOf(int film) const
{
    if (m_store != &m_ctx->store)
        return -1; // subscriptions apply to the film list only
    if (film != m_aboFilm) {
        m_aboFilm = film;
        m_abo = m_ctx->abos.match(m_store->at(film));
    }
    return m_abo;
}

int FilmTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

int FilmTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant FilmTableModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case ColNr: return tr("No.");
    case ColSender: return tr("Channel");
    case ColThema: return tr("Topic");
    case ColTitle: return tr("Title");
    case ColDate: return tr("Date");
    case ColTime: return tr("Time");
    case ColDuration: return tr("Duration");
    case ColSize: return tr("Size [MB]");
    case ColHd: return QStringLiteral("HD");
    case ColSub: return tr("Sub");
    case ColGeo: return tr("Geo");
    case ColAbo: return tr("Subscription");
    case ColEpisode: return tr("Episode");
    }
    return QVariant();
}

QVariant FilmTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return QVariant();
    const int film = m_rows.at(index.row());
    const Film &f = m_store->at(film);
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColNr: return index.row() + 1;
        case ColSender: return f.sender;
        case ColThema: return f.thema;
        case ColTitle: return f.title;
        case ColDate: return f.dateString();
        case ColTime: return f.timeString();
        case ColDuration: return f.durationString();
        case ColSize: return f.sizeMb > 0 ? QVariant(f.sizeMb) : QVariant();
        case ColHd: return f.hasHd() ? QStringLiteral("HD") : QString();
        case ColSub: return f.hasSubtitle() ? tr("Sub") : QString();
        case ColGeo: return f.geo;
        case ColAbo: {
            const int a = aboOf(film);
            return a >= 0 ? m_ctx->abos.at(a).name : QString();
        }
        case ColEpisode: return f.episodeString();
        }
    } else if (role == Qt::DecorationRole && index.column() == ColSender) {
        return SenderIcons::icon(f.sender);
    } else if (role == Qt::ToolTipRole && index.column() == ColSender) {
        return f.sender;
    } else if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColNr: case ColSize: return int(Qt::AlignRight | Qt::AlignVCenter);
        case ColDate: case ColTime: case ColDuration: case ColHd: case ColSub:
        case ColEpisode: return int(Qt::AlignCenter);
        }
    } else if (role == Qt::ForegroundRole) {
        if (m_ctx->seen.contains(f.url))
            return QBrush(QGuiApplication::palette().color(QPalette::Disabled, QPalette::Text));
        if (aboOf(film) >= 0)
            return QBrush(QColor(0x1a, 0x73, 0xe8));
    } else if (role == Qt::FontRole) {
        if (m_bookmarks.contains(f.url) || f.has(Film::New)) {
            QFont font;
            if (m_bookmarks.contains(f.url))
                font.setBold(true);
            if (f.has(Film::New))
                font.setItalic(true);
            return font;
        }
    } else if (role == Qt::ToolTipRole && index.column() == ColTitle) {
        return f.title;
    }
    return QVariant();
}

void FilmTableModel::setRows(QVector<int> rows)
{
    beginResetModel();
    m_rows = std::move(rows);
    m_aboFilm = -1;
    endResetModel();
    sort(m_sortColumn, m_sortOrder);
}

void FilmTableModel::refreshAll()
{
    m_aboFilm = -1;
    if (!m_rows.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_rows.size()) - 1, ColCount - 1));
}

void FilmTableModel::sort(int column, Qt::SortOrder order)
{
    m_sortColumn = column;
    m_sortOrder = order;
    if (column == ColNr)
        return;
    const FilmVector &films = m_store->films();
    const FilmData &d = m_store->data();

    // Texts are compared by the rank calculated when the list was loaded.
    std::function<bool(int, int)> less;
    switch (column) {
    case ColSender: less = [&](int a, int b) { return d.rankSender[a] < d.rankSender[b]; }; break;
    case ColThema: less = [&](int a, int b) { return d.rankThema[a] < d.rankThema[b]; }; break;
    case ColTitle: less = [&](int a, int b) { return d.rankTitle[a] < d.rankTitle[b]; }; break;
    case ColDate:
    case ColTime: less = [&](int a, int b) { return films[a].timestamp < films[b].timestamp; }; break;
    case ColDuration: less = [&](int a, int b) { return films[a].durationSecs < films[b].durationSecs; }; break;
    case ColSize: less = [&](int a, int b) { return films[a].sizeMb < films[b].sizeMb; }; break;
    case ColHd: less = [&](int a, int b) { return films[a].hasHd() < films[b].hasHd(); }; break;
    case ColSub: less = [&](int a, int b) { return films[a].hasSubtitle() < films[b].hasSubtitle(); }; break;
    case ColGeo: less = [&](int a, int b) { return films[a].geo < films[b].geo; }; break;
    case ColEpisode:
        less = [&](int a, int b) {
            return films[a].season != films[b].season ? films[a].season < films[b].season
                                                      : films[a].episode < films[b].episode;
        };
        break;
    default: return;
    }
    emit layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);
    // Selection and current row belong to a film, not to a row number.
    const QModelIndexList before = persistentIndexList();
    QHash<int, int> rowOf; // film -> new row
    QVector<int> filmsBefore;
    filmsBefore.reserve(before.size());
    for (const QModelIndex &i : before) {
        filmsBefore.append(m_rows.at(i.row()));
        rowOf.insert(filmsBefore.last(), -1);
    }
    if (order == Qt::AscendingOrder)
        std::stable_sort(m_rows.begin(), m_rows.end(), less);
    else
        std::stable_sort(m_rows.begin(), m_rows.end(), [&](int a, int b) { return less(b, a); });
    if (!before.isEmpty()) {
        for (int r = 0; r < m_rows.size(); ++r)
            if (const auto it = rowOf.find(m_rows.at(r)); it != rowOf.end())
                it.value() = r;
        QModelIndexList after;
        after.reserve(before.size());
        for (int i = 0; i < before.size(); ++i)
            after.append(index(rowOf.value(filmsBefore.at(i)), before.at(i).column()));
        changePersistentIndexList(before, after);
    }
    emit layoutChanged({}, QAbstractItemModel::VerticalSortHint);
}
