// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"
#include "textmatcher.h"

#include <QObject>
#include <QVector>

struct BlacklistRule
{
    QString sender;      // exact, empty = any
    QString thema;       // exact (case-insensitive), empty = any
    QString title;       // TextMatcher on title
    QString themaTitle;  // TextMatcher on thema OR title
    bool active = true;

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
    void compile();
    QVector<BlacklistRule> m_rules;
    QVector<Compiled> m_compiled;
};
