// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "history.h"

#include <QFile>
#include <QSaveFile>
#include <QTextStream>

History::History(const QString &path, QObject *parent) : QObject(parent), m_path(path) {}

void History::add(const QString &url, const QString &title)
{
    if (url.isEmpty() || m_entries.contains(url))
        return;
    QString t = title;
    t.replace(QLatin1Char('\t'), QLatin1Char(' ')).replace(QLatin1Char('\n'), QLatin1Char(' '));
    m_entries.insert(url, {QDate::currentDate(), t});
    emit changed();
}

void History::remove(const QString &url)
{
    if (m_entries.remove(url))
        emit changed();
}

void History::clear()
{
    m_entries.clear();
    emit changed();
}

bool History::load()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    QTextStream in(&f);
    in.setEncoding(QStringConverter::Utf8);
    m_entries.clear();
    while (!in.atEnd()) {
        const QString line = in.readLine();
        const QStringList p = line.split(QLatin1Char('\t'));
        if (p.size() < 3 || p.at(2).isEmpty())
            continue;
        m_entries.insert(p.at(2), {QDate::fromString(p.at(0), Qt::ISODate), p.at(1)});
    }
    emit changed();
    return true;
}

bool History::save() const
{
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        out << it.value().date.toString(Qt::ISODate) << '\t' << it.value().title << '\t' << it.key() << '\n';
    out.flush();
    return f.commit();
}
