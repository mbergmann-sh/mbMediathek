// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "blacklist.h"
#include "jsonio.h"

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
        m_compiled.append({r.sender, r.thema, TextMatcher(r.title), TextMatcher(r.themaTitle)});
    }
}

bool Blacklist::matches(const Film &f) const
{
    for (const Compiled &c : m_compiled) {
        if (!c.sender.isEmpty() && c.sender != f.sender)
            continue;
        if (!c.thema.isEmpty() && c.thema.compare(f.thema, Qt::CaseInsensitive) != 0)
            continue;
        if (!c.title.matches(f.title))
            continue;
        if (!c.themaTitle.isEmpty() && !c.themaTitle.matches(f.thema) && !c.themaTitle.matches(f.title))
            continue;
        return true;
    }
    return false;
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
