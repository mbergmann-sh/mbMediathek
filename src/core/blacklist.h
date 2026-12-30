// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"
#include "textmatcher.h"

#include <QObject>
#include <QVector>
#include <atomic>

struct BlacklistRule
{
    QString sender;      // exact, empty = any
    QString thema;       // exact (case-insensitive), empty = any
    QString title;       // TextMatcher on title
    QString themaTitle;  // TextMatcher on thema OR title
    bool active = true;

    bool operator==(const BlacklistRule &o) const
    {
        return sender == o.sender && thema == o.thema && title == o.title && themaTitle == o.themaTitle;
    }
    bool isEmpty() const { return sender.isEmpty() && thema.isEmpty() && title.isEmpty() && themaTitle.isEmpty(); }
};

class Blacklist : public QObject
{
    Q_OBJECT
public:
    explicit Blacklist(QObject *parent = nullptr);

    const QVector<BlacklistRule> &rules() const { return m_rules; }
    void setRules(const QVector<BlacklistRule> &rules);
    void add(const BlacklistRule &rule);

    // True if any active rule matches the film.
    bool matches(const Film &f) const;

    // Number of films each rule matches (active or not), -1 for an empty rule. Thread-safe, blocking.
    static QVector<int> countMatches(const QVector<BlacklistRule> &rules, const FilmVector &films,
                                     const std::atomic_bool *cancel = nullptr);

    bool load(const QString &path);
    bool save(const QString &path) const;

signals:
    void changed();

private:
    struct Compiled
    {
        QString sender, thema;
        TextMatcher title, themaTitle;
    };
    static Compiled compileRule(const BlacklistRule &r);
    static bool matches(const Compiled &c, const Film &f);
    void compile();
    QVector<BlacklistRule> m_rules;
    QVector<Compiled> m_compiled;
};
