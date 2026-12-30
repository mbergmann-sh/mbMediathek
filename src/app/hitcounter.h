// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "film.h"

#include <QFutureWatcher>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>

// Counts in the background how many films rules match. A new request replaces the running one.
class HitCounter : public QObject
{
    Q_OBJECT
public:
    using Function = std::function<QVector<int>(const std::atomic_bool *cancel)>;

    explicit HitCounter(QObject *parent = nullptr);
    ~HitCounter() override;

    void count(const Function &fn);
    void cancel();

signals:
    void counted(const QVector<int> &hits);

private:
    void start();
    Function m_fn;
    QTimer m_delay;
    std::shared_ptr<std::atomic_bool> m_cancel;
};
