// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"
#include "textmatcher.h"

#include <QDate>
#include <QObject>
#include <QVector>

struct Abo
{
    bool active = true;
    QString name;
    QString sender;        // exact, empty = any
    QString thema;         // exact (case-insensitive), empty = any
    QString title;         // TextMatcher on title
    QString themaTitle;    // TextMatcher on thema OR title
    QString irgendwo;      // TextMatcher on description OR thema OR title
    int durationMin = 0;   // 0 = no length check
    bool durationIsMinimum = true;
    QString subDir;        // relative to the download dir (or absolute)
    QDate lastDownload;
    bool noAutoStart = false;

    bool isInvalid() const
    {
        return sender.isEmpty() && thema.isEmpty() && title.isEmpty() && themaTitle.isEmpty() && irgendwo.isEmpty();
    }
};

class AboList : public QObject
{
    Q_OBJECT
public:
    explicit AboList(QObject *parent = nullptr);

    const QVector<Abo> &abos() const { return m_abos; }
    int size() const { return int(m_abos.size()); }
    const Abo &at(int i) const { return m_abos.at(i); }

    void add(const Abo &abo);
    void update(int index, const Abo &abo);
    void remove(int index);
    void setLastDownload(int index, const QDate &d);

    // Index of the first active abo matching the film (text and length), or -1.
    // With checkLength=false the first text match is returned regardless of the length rule.
    int match(const Film &f, bool checkLength = true) const;

    bool load(const QString &path);
    bool save(const QString &path) const;

    static bool lengthOk(const Abo &a, int durationSecs);

signals:
    void changed();

private:
    struct Compiled
    {
        int index;
        TextMatcher title, themaTitle, irgendwo;
    };
    void compile();
    QVector<Abo> m_abos;
    QVector<Compiled> m_compiled;
};
