// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "savedfilters.h"

#include "filmstore.h"
#include "jsonio.h"

#include <algorithm>

int SavedFilters::indexOf(const QString &name) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).name.compare(name, Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

void SavedFilters::sortItems()
{
    std::sort(m_items.begin(), m_items.end(), [](const Entry &a, const Entry &b) { return germanLess(a.name, b.name); });
}

void SavedFilters::set(const QString &name, const FilmFilter &filter)
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return;
    const int i = indexOf(n);
    if (i >= 0)
        m_items[i] = {n, filter};
    else
        m_items.append({n, filter});
    sortItems();
    emit changed();
}

bool SavedFilters::rename(int index, const QString &name)
{
    const QString n = name.trimmed();
    const int other = indexOf(n);
    if (index < 0 || index >= m_items.size() || n.isEmpty() || (other >= 0 && other != index))
        return false;
    m_items[index].name = n;
    sortItems();
    emit changed();
    return true;
}

void SavedFilters::removeAt(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items.removeAt(index);
    emit changed();
}

bool SavedFilters::load(const QString &path)
{
    QJsonArray arr;
    if (!JsonIo::readArray(path, arr))
        return false;
    m_items.clear();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString name = o.value(QLatin1String("name")).toString().trimmed();
        if (!name.isEmpty())
            m_items.append({name, FilmFilter::fromJson(o.value(QLatin1String("filter")).toObject())});
    }
    sortItems();
    emit changed();
    return true;
}

bool SavedFilters::save(const QString &path) const
{
    QJsonArray arr;
    for (const Entry &e : m_items)
        arr.append(QJsonObject{{QStringLiteral("name"), e.name}, {QStringLiteral("filter"), e.filter.toJson()}});
    return JsonIo::writeArray(path, arr);
}
