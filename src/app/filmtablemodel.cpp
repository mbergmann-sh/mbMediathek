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

FilmTableModel::FilmTableModel(AppContext *ctx, QObject *parent) : QAbstractTableModel(parent), m_ctx(ctx) {}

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
    }
    return QVariant();
}

QVariant FilmTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return QVariant();
    const Film &f = m_ctx->store.at(m_rows.at(index.row()));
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
            const int a = m_ctx->abos.match(f);
            return a >= 0 ? m_ctx->abos.at(a).name : QString();
        }
        }
    } else if (role == Qt::DecorationRole && index.column() == ColSender) {
        return SenderIcons::icon(f.sender);
    } else if (role == Qt::ToolTipRole && index.column() == ColSender) {
        return f.sender;
    } else if (role == Qt::TextAlignmentRole) {
        switch (index.column()) {
        case ColNr: case ColSize: return int(Qt::AlignRight | Qt::AlignVCenter);
        case ColDate: case ColTime: case ColDuration: case ColHd: case ColSub: return int(Qt::AlignCenter);
        }
    } else if (role == Qt::ForegroundRole) {
        if (m_ctx->seen.contains(f.url))
            return QBrush(QGuiApplication::palette().color(QPalette::Disabled, QPalette::Text));
        if (m_ctx->abos.match(f) >= 0)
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
    endResetModel();
    sort(m_sortColumn, m_sortOrder);
}

void FilmTableModel::refreshAll()
{
    if (!m_rows.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_rows.size()) - 1, ColCount - 1));
}

void FilmTableModel::sort(int column, Qt::SortOrder order)
{
    m_sortColumn = column;
    m_sortOrder = order;
    if (column == ColNr)
        return;
    const FilmVector &films = m_ctx->store.films();
    // Case-insensitive compare is much faster than QCollator on ~700k rows.
    auto cmp = [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; };

    std::function<bool(int, int)> less;
    switch (column) {
    case ColSender: less = [&](int a, int b) { return cmp(films[a].sender, films[b].sender); }; break;
    case ColThema: less = [&](int a, int b) { return cmp(films[a].thema, films[b].thema); }; break;
    case ColTitle: less = [&](int a, int b) { return cmp(films[a].title, films[b].title); }; break;
    case ColDate:
    case ColTime: less = [&](int a, int b) { return films[a].timestamp < films[b].timestamp; }; break;
    case ColDuration: less = [&](int a, int b) { return films[a].durationSecs < films[b].durationSecs; }; break;
    case ColSize: less = [&](int a, int b) { return films[a].sizeMb < films[b].sizeMb; }; break;
    case ColHd: less = [&](int a, int b) { return films[a].hasHd() < films[b].hasHd(); }; break;
    case ColSub: less = [&](int a, int b) { return films[a].hasSubtitle() < films[b].hasSubtitle(); }; break;
    case ColGeo: less = [&](int a, int b) { return films[a].geo < films[b].geo; }; break;
    default: return;
    }
    emit layoutAboutToBeChanged();
    if (order == Qt::AscendingOrder)
        std::stable_sort(m_rows.begin(), m_rows.end(), less);
    else
        std::stable_sort(m_rows.begin(), m_rows.end(), [&](int a, int b) { return less(b, a); });
    emit layoutChanged();
}
