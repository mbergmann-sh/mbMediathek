// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QDate>
#include <QHash>
#include <QObject>
#include <QString>

// A persistent set of film URLs with date and title, used for
// "gesehen" (watched) and the abo download history.
// Stored as a tab separated text file: date \t title \t url
class History : public QObject
{
    Q_OBJECT
public:
    struct Entry
    {
        QDate date;
        QString title;
    };

    explicit History(const QString &path, QObject *parent = nullptr);

    bool contains(const QString &url) const { return m_entries.contains(url); }
    void add(const QString &url, const QString &title);
    // Adds entries that are not known yet with a single changed(). Returns the number of new ones.
    int addAll(const QHash<QString, Entry> &entries);
    void remove(const QString &url);
    void clear();
    int size() const { return int(m_entries.size()); }
    const QHash<QString, Entry> &entries() const { return m_entries; }

    bool load();
    bool save() const;

signals:
    void changed();

private:
    QString m_path;
    QHash<QString, Entry> m_entries;
};
