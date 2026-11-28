// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "abo.h"
#include "jsonio.h"

#include <QJsonObject>

AboList::AboList(QObject *parent) : QObject(parent) {}

void AboList::add(const Abo &abo)
{
    m_abos.append(abo);
    compile();
    emit changed();
}

void AboList::update(int index, const Abo &abo)
{
    if (index < 0 || index >= m_abos.size())
        return;
    m_abos[index] = abo;
    compile();
    emit changed();
}

void AboList::remove(int index)
{
    if (index < 0 || index >= m_abos.size())
        return;
    m_abos.removeAt(index);
    compile();
    emit changed();
}

void AboList::setLastDownload(int index, const QDate &d)
{
    if (index < 0 || index >= m_abos.size())
        return;
    m_abos[index].lastDownload = d;
    emit changed();
}

void AboList::compile()
{
    m_compiled.clear();
    for (int i = 0; i < m_abos.size(); ++i) {
        const Abo &a = m_abos.at(i);
        if (!a.active || a.isInvalid())
            continue;
        m_compiled.append({i, TextMatcher(a.title), TextMatcher(a.themaTitle), TextMatcher(a.irgendwo)});
    }
}

bool AboList::lengthOk(const Abo &a, int durationSecs)
{
    if (a.durationMin == 0 || durationSecs == 0)
        return true;
    const int limit = a.durationMin * 60;
    return a.durationIsMinimum ? durationSecs > limit : durationSecs < limit;
}

int AboList::match(const Film &f, bool checkLength) const
{
    int textMatch = -1;
    for (const Compiled &c : m_compiled) {
        const Abo &a = m_abos.at(c.index);
        if (!a.sender.isEmpty() && a.sender != f.sender)
            continue;
        if (!a.thema.isEmpty() && a.thema.compare(f.thema, Qt::CaseInsensitive) != 0)
            continue;
        if (!c.title.matches(f.title))
            continue;
        if (!c.themaTitle.isEmpty() && !c.themaTitle.matches(f.thema) && !c.themaTitle.matches(f.title))
            continue;
        if (!c.irgendwo.isEmpty() && !c.irgendwo.matches(f.description) && !c.irgendwo.matches(f.thema)
            && !c.irgendwo.matches(f.title))
            continue;
        if (!checkLength || lengthOk(a, f.durationSecs))
            return c.index;
        if (textMatch < 0)
            textMatch = c.index;
    }
    return checkLength ? -1 : textMatch;
}

bool AboList::load(const QString &path)
{
    QJsonArray arr;
    if (!JsonIo::readArray(path, arr))
        return false;
    m_abos.clear();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Abo a;
        a.active = o.value(QLatin1String("active")).toBool(true);
        a.name = o.value(QLatin1String("name")).toString();
        a.sender = o.value(QLatin1String("sender")).toString();
        a.thema = o.value(QLatin1String("thema")).toString();
        a.title = o.value(QLatin1String("title")).toString();
        a.themaTitle = o.value(QLatin1String("themaTitle")).toString();
        a.irgendwo = o.value(QLatin1String("irgendwo")).toString();
        a.durationMin = o.value(QLatin1String("durationMin")).toInt();
        a.durationIsMinimum = o.value(QLatin1String("durationIsMinimum")).toBool(true);
        a.subDir = o.value(QLatin1String("subDir")).toString();
        a.lastDownload = QDate::fromString(o.value(QLatin1String("lastDownload")).toString(), Qt::ISODate);
        a.noAutoStart = o.value(QLatin1String("noAutoStart")).toBool();
        m_abos.append(a);
    }
    compile();
    emit changed();
    return true;
}

bool AboList::save(const QString &path) const
{
    QJsonArray arr;
    for (const Abo &a : m_abos) {
        arr.append(QJsonObject{
            {QStringLiteral("active"), a.active},
            {QStringLiteral("name"), a.name},
            {QStringLiteral("sender"), a.sender},
            {QStringLiteral("thema"), a.thema},
            {QStringLiteral("title"), a.title},
            {QStringLiteral("themaTitle"), a.themaTitle},
            {QStringLiteral("irgendwo"), a.irgendwo},
            {QStringLiteral("durationMin"), a.durationMin},
            {QStringLiteral("durationIsMinimum"), a.durationIsMinimum},
            {QStringLiteral("subDir"), a.subDir},
            {QStringLiteral("lastDownload"), a.lastDownload.toString(Qt::ISODate)},
            {QStringLiteral("noAutoStart"), a.noAutoStart},
        });
    }
    return JsonIo::writeArray(path, arr);
}
