// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "bookmarks.h"
#include "jsonio.h"

#include <QJsonObject>

Bookmark Bookmark::fromFilm(const Film &f)
{
    Bookmark b;
    b.sender = f.sender;
    b.thema = f.thema;
    b.title = f.title;
    b.url = f.url;
    b.website = f.website;
    b.timestamp = f.timestamp;
    b.durationSecs = f.durationSecs;
    b.added = QDate::currentDate();
    return b;
}

Bookmarks::Bookmarks(QObject *parent) : QObject(parent) {}

bool Bookmarks::contains(const QString &url) const
{
    for (const Bookmark &b : m_items)
        if (b.url == url)
            return true;
    return false;
}

void Bookmarks::add(const Film &f)
{
    if (contains(f.url))
        return;
    m_items.append(Bookmark::fromFilm(f));
    emit changed();
}

void Bookmarks::toggle(const Film &f)
{
    if (contains(f.url))
        removeUrl(f.url);
    else
        add(f);
}

void Bookmarks::removeAt(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items.removeAt(index);
    emit changed();
}

void Bookmarks::removeUrl(const QString &url)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).url == url) {
            removeAt(i);
            return;
        }
    }
}

void Bookmarks::setNote(int index, const QString &note)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items[index].note = note;
    emit changed();
}

bool Bookmarks::load(const QString &path)
{
    QJsonArray arr;
    if (!JsonIo::readArray(path, arr))
        return false;
    m_items.clear();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Bookmark b;
        b.sender = o.value(QLatin1String("sender")).toString();
        b.thema = o.value(QLatin1String("thema")).toString();
        b.title = o.value(QLatin1String("title")).toString();
        b.url = o.value(QLatin1String("url")).toString();
        b.website = o.value(QLatin1String("website")).toString();
        b.timestamp = qint64(o.value(QLatin1String("timestamp")).toDouble());
        b.durationSecs = o.value(QLatin1String("duration")).toInt();
        b.note = o.value(QLatin1String("note")).toString();
        b.added = QDate::fromString(o.value(QLatin1String("added")).toString(), Qt::ISODate);
        m_items.append(b);
    }
    emit changed();
    return true;
}

bool Bookmarks::save(const QString &path) const
{
    QJsonArray arr;
    for (const Bookmark &b : m_items) {
        arr.append(QJsonObject{
            {QStringLiteral("sender"), b.sender},
            {QStringLiteral("thema"), b.thema},
            {QStringLiteral("title"), b.title},
            {QStringLiteral("url"), b.url},
            {QStringLiteral("website"), b.website},
            {QStringLiteral("timestamp"), double(b.timestamp)},
            {QStringLiteral("duration"), b.durationSecs},
            {QStringLiteral("note"), b.note},
            {QStringLiteral("added"), b.added.toString(Qt::ISODate)},
        });
    }
    return JsonIo::writeArray(path, arr);
}
