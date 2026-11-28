// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QDate>
#include <QObject>
#include <QVector>

struct Bookmark
{
    QString sender, thema, title, url, website;
    qint64 timestamp = 0;
    qint32 durationSecs = 0;
    QString note;
    QDate added;

    static Bookmark fromFilm(const Film &f);
};

class Bookmarks : public QObject
{
    Q_OBJECT
public:
    explicit Bookmarks(QObject *parent = nullptr);

    const QVector<Bookmark> &items() const { return m_items; }
    int size() const { return int(m_items.size()); }
    bool contains(const QString &url) const;
    void add(const Film &f);
    void toggle(const Film &f);
    void removeAt(int index);
    void removeUrl(const QString &url);
    void setNote(int index, const QString &note);

    bool load(const QString &path);
    bool save(const QString &path) const;

signals:
    void changed();

private:
    QVector<Bookmark> m_items;
};
