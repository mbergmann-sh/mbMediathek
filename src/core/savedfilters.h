// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "filmfilter.h"

#include <QObject>
#include <QVector>

// Named film filters of the user.
class SavedFilters : public QObject
{
    Q_OBJECT
public:
    struct Entry
    {
        QString name;
        FilmFilter filter;
    };

    using QObject::QObject;

    const QVector<Entry> &items() const { return m_items; }
    int size() const { return int(m_items.size()); }
    int indexOf(const QString &name) const;       // case-insensitive, -1 = none
    // Adds the filter or replaces the one with the same name. The list stays sorted by name.
    void set(const QString &name, const FilmFilter &filter);
    bool rename(int index, const QString &name);  // false if the name is empty or taken
    void removeAt(int index);

    bool load(const QString &path);
    bool save(const QString &path) const;

signals:
    void changed();

private:
    void sortItems();
    QVector<Entry> m_items;
};
