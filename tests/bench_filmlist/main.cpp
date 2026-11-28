// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "appsettings.h"
#include "filmfilter.h"
#include "filmlistloader.h"
#include "filmstore.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <cstdio>

static long rssMb()
{
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    for (const QByteArray &l : f.readAll().split('\n'))
        if (l.startsWith("VmRSS:"))
            return l.mid(6).trimmed().split(' ').first().toLong() / 1024;
    return -1;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        fprintf(stderr, "usage: bench_filmlist <file> [search]\n");
        return 2;
    }
    QElapsedTimer t;
    t.start();
    FilmListParseResult r = FilmListLoader::parseFile(QString::fromLocal8Bit(argv[1]), FilmListLoadOptions());
    if (!r.ok) {
        fprintf(stderr, "error: %s\n", qPrintable(r.error));
        return 1;
    }
    printf("parsed %lld films (%lld total) in %lld ms, RSS %ld MB\n", qlonglong(r.films.size()), r.total, t.elapsed(), rssMb());
    FilmStore store;
    t.restart();
    store.replace(std::move(r.films), r.meta);
    printf("indexed in %lld ms, %d senders\n", t.elapsed(), int(store.senders().size()));
    AppSettings s;
    FilmFilter::Context ctx;
    ctx.settings = &s;
    FilmFilter f;
    f.text = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("tatort");
    for (int mode = 0; mode < 4; ++mode) {
        f.searchIn = FilmFilter::SearchIn(mode);
        t.restart();
        const QVector<int> rows = f.apply(store, ctx);
        printf("filter '%s' mode %d: %d hits in %lld ms\n", qPrintable(f.text), mode, int(rows.size()), t.elapsed());
    }
    t.restart();
    const QStringList th = store.themen(QString());
    printf("themen: %d in %lld ms\n", int(th.size()), t.elapsed());
    return 0;
}
