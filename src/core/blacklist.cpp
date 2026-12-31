// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "blacklist.h"
#include "jsonio.h"
#include "parallel.h"

#include <QJsonArray>
#include <QJsonObject>

Blacklist::Blacklist(QObject *parent) : QObject(parent) {}

void Blacklist::setRules(const QVector<BlacklistRule> &rules)
{
    m_rules = rules;
    compile();
    emit changed();
}

void Blacklist::add(const BlacklistRule &rule)
{
    if (rule.isEmpty())
        return;
    m_rules.append(rule);
    compile();
    emit changed();
}

void Blacklist::compile()
{
    m_compiled.clear();
    for (const BlacklistRule &r : std::as_const(m_rules)) {
        if (!r.active || r.isEmpty())
            continue;
        m_compiled.append(compileRule(r));
    }
}

Blacklist::Compiled Blacklist::compileRule(const BlacklistRule &r)
{
    return {r.sender, r.thema, TextMatcher(r.title), TextMatcher(r.themaTitle)};
}

bool Blacklist::matches(const Compiled &c, const Film &f)
{
    if (!c.sender.isEmpty() && c.sender != f.sender)
        return false;
    if (!c.thema.isEmpty() && c.thema.compare(f.thema, Qt::CaseInsensitive) != 0)
        return false;
    if (!c.title.matches(f.title))
        return false;
    return c.themaTitle.isEmpty() || c.themaTitle.matches(f.thema) || c.themaTitle.matches(f.title);
}

bool Blacklist::matches(const Film &f) const
{
    for (const Compiled &c : m_compiled)
        if (matches(c, f))
            return true;
    return false;
}

QVector<int> Blacklist::countMatches(const QVector<BlacklistRule> &rules, const FilmVector &films,
                                     const std::atomic_bool *cancel)
{
    const int n = int(rules.size());
    QVector<Compiled> compiled;
    for (const BlacklistRule &r : rules)
        compiled.append(compileRule(r));
    QVector<QVector<int>> parts(chunkCount());
    QVector<int> *out = parts.data();
    parallelChunks(int(films.size()), [&, out](int chunk, int from, int to) {
        QVector<int> counts(n, 0);
        for (int i = from; i < to; ++i) {
            if (cancel && (i & 0xfff) == 0 && cancel->load())
                return;
            for (int k = 0; k < n; ++k)
                if (matches(compiled.at(k), films.at(i)))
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
        if (rules.at(k).isEmpty())
            total[k] = -1;
    }
    return total;
}

bool Blacklist::load(const QString &path)
{
    QJsonArray arr;
    if (!JsonIo::readArray(path, arr))
        return false;
    QVector<BlacklistRule> rules;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        BlacklistRule r;
        r.sender = o.value(QLatin1String("sender")).toString();
        r.thema = o.value(QLatin1String("thema")).toString();
        r.title = o.value(QLatin1String("title")).toString();
        r.themaTitle = o.value(QLatin1String("themaTitle")).toString();
        r.active = o.value(QLatin1String("active")).toBool(true);
        rules.append(r);
    }
    setRules(rules);
    return true;
}

bool Blacklist::save(const QString &path) const
{
    QJsonArray arr;
    for (const BlacklistRule &r : m_rules) {
        arr.append(QJsonObject{{QStringLiteral("sender"), r.sender},
                               {QStringLiteral("thema"), r.thema},
                               {QStringLiteral("title"), r.title},
                               {QStringLiteral("themaTitle"), r.themaTitle},
                               {QStringLiteral("active"), r.active}});
    }
    return JsonIo::writeArray(path, arr);
}
