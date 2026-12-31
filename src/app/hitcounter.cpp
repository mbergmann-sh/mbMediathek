// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "hitcounter.h"

#include <QtConcurrent/QtConcurrentRun>

HitCounter::HitCounter(QObject *parent) : QObject(parent)
{
    m_delay.setSingleShot(true);
    m_delay.setInterval(200);
    connect(&m_delay, &QTimer::timeout, this, &HitCounter::start);
}

HitCounter::~HitCounter() { cancel(); }

void HitCounter::cancel()
{
    m_delay.stop();
    m_fn = {};
    if (m_cancel)
        m_cancel->store(true);
    m_cancel.reset();
}

void HitCounter::count(const Function &fn)
{
    cancel();
    m_fn = fn;
    m_delay.start();
}

void HitCounter::start()
{
    const Function fn = std::exchange(m_fn, {});
    const auto cancel = m_cancel = std::make_shared<std::atomic_bool>(false);
    auto *watcher = new QFutureWatcher<QVector<int>>(this);
    connect(watcher, &QFutureWatcher<QVector<int>>::finished, this, [this, watcher, cancel] {
        watcher->deleteLater();
        if (!cancel->load())
            emit counted(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([fn, cancel] { return fn(cancel.get()); }));
}
