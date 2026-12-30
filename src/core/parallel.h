// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QThread>
#include <QVector>
#include <QtConcurrent/QtConcurrentMap>

// Splits 0..n-1 into one chunk per CPU core and calls fn(chunk, from, to) in parallel.
// Returns after all chunks are done. chunkCount() tells how many results to expect.
inline int chunkCount() { return qMax(1, QThread::idealThreadCount()); }

template<typename Fn>
void parallelChunks(int n, Fn fn)
{
    const int chunks = chunkCount();
    const int size = (n + chunks - 1) / chunks;
    QVector<int> ids(chunks);
    for (int i = 0; i < chunks; ++i)
        ids[i] = i;
    QtConcurrent::blockingMap(ids, [&](int c) {
        const int from = qMin(n, c * size);
        fn(c, from, qMin(n, from + size));
    });
}
