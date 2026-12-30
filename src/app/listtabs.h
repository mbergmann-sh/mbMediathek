// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "blacklist.h"

#include <QDialog>
#include <QWidget>

class AppContext;
class HitCounter;
class QTableWidget;
class QCheckBox;
class QSpinBox;
class QLabel;

// Tab "Abos": list of subscriptions.
class AbosTab : public QWidget
{
    Q_OBJECT
public:
    explicit AbosTab(AppContext *ctx, QWidget *parent = nullptr);
signals:
    void statusMessage(const QString &text);
private:
    void rebuild();
    void countHits();
    void editCurrent();
    int currentRow() const;
    AppContext *m_ctx;
    QTableWidget *m_table;
    HitCounter *m_counter;
    QVector<int> m_hits;
};

// Tab "Merkliste": bookmarked films.
class BookmarksTab : public QWidget
{
    Q_OBJECT
public:
    explicit BookmarksTab(AppContext *ctx, QWidget *parent = nullptr);
signals:
    void statusMessage(const QString &text);
private:
    void rebuild();
    int currentRow() const;
    int filmFor(int row) const;
    void play();
    void download();
    void editNote();
    AppContext *m_ctx;
    QTableWidget *m_table;
};

// Dialog "Blacklist".
class BlacklistDialog : public QDialog
{
    Q_OBJECT
public:
    explicit BlacklistDialog(AppContext *ctx, QWidget *parent = nullptr);
    void accept() override;
private:
    void addRow(const BlacklistRule &r);
    void updateCount();
    QVector<BlacklistRule> rules(bool withEmpty) const;
    AppContext *m_ctx;
    QTableWidget *m_table;
    QCheckBox *m_enabled, *m_whitelist, *m_forAbos, *m_hideFuture;
    QSpinBox *m_minDuration;
    QLabel *m_count;
    HitCounter *m_counter;
};
