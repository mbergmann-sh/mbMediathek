// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "abo.h"
#include "jsonio.h"
#include "parallel.h"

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

void AboList::setLastDownload(const QSet<int> &indexes, const QDate &d)
{
    bool any = false;
    for (int i : indexes) {
        if (i < 0 || i >= m_abos.size())
            continue;
        m_abos[i].lastDownload = d;
        any = true;
    }
    if (any)
        emit changed();
}

void AboList::addAll(const QVector<Abo> &abos)
{
    if (abos.isEmpty())
        return;
    m_abos += abos;
    compile();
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

bool AboList::matchesText(const Abo &a, const Compiled &c, const Film &f)
{
    if (!a.sender.isEmpty() && a.sender != f.sender)
        return false;
    if (!a.thema.isEmpty() && a.thema.compare(f.thema, Qt::CaseInsensitive) != 0)
        return false;
    if (!c.title.matches(f.title))
        return false;
    if (!c.themaTitle.isEmpty() && !c.themaTitle.matches(f.thema) && !c.themaTitle.matches(f.title))
        return false;
    return c.irgendwo.isEmpty() || c.irgendwo.matches(f.description) || c.irgendwo.matches(f.thema)
        || c.irgendwo.matches(f.title);
}

int AboList::match(const Film &f, bool checkLength) const
{
    for (const Compiled &c : m_compiled) {
        const Abo &a = m_abos.at(c.index);
        if (matchesText(a, c, f) && (!checkLength || lengthOk(a, f.durationSecs)))
            return c.index;
    }
    return -1;
}

QVector<int> AboList::countMatches(const QVector<Abo> &abos, const FilmVector &films, const std::atomic_bool *cancel)
{
    const int n = int(abos.size());
    QVector<Compiled> compiled;
    for (int i = 0; i < n; ++i)
        compiled.append({i, TextMatcher(abos.at(i).title), TextMatcher(abos.at(i).themaTitle),
                         TextMatcher(abos.at(i).irgendwo)});
    QVector<QVector<int>> parts(chunkCount());
    QVector<int> *out = parts.data();
    parallelChunks(int(films.size()), [&, out](int chunk, int from, int to) {
        QVector<int> counts(n, 0);
        for (int i = from; i < to; ++i) {
            if (cancel && (i & 0xfff) == 0 && cancel->load())
                return;
            for (int k = 0; k < n; ++k)
                if (lengthOk(abos.at(k), films.at(i).durationSecs) && matchesText(abos.at(k), compiled.at(k), films.at(i)))
                    ++counts[k];
        }
        out[chunk] = counts;
    });
    if (cancel && cancel->load())
        return {};
    QVector<int> total(n, 0);
    for (int k = 0; k < n; ++k) {
        for (const QVector<int> &p : std::as_const(parts))
            total[k] += p.value(k);
        if (abos.at(k).isInvalid())
            total[k] = -1;
    }
    return total;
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
