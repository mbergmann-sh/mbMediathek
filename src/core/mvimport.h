// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "abo.h"
#include "blacklist.h"
#include "history.h"

#include <QCoreApplication>

// Reads subscriptions, blacklist and histories from the settings folder of MediathekView
// (~/.mediathek3). Understands the XML/text files of older versions and the JSON/SQLite files
// of version 15 and later. The folder is never changed.
class MvImport
{
    Q_DECLARE_TR_FUNCTIONS(MvImport)

public:
    QVector<Abo> abos;
    QVector<BlacklistRule> rules;
    QHash<QString, History::Entry> seen;
    QHash<QString, History::Entry> aboHistory;
    QStringList errors;      // files that exist but could not be read

    bool isEmpty() const { return abos.isEmpty() && rules.isEmpty() && seen.isEmpty() && aboHistory.isEmpty(); }

    static QString defaultFolder();
    static MvImport read(const QString &folder);

private:
    void readXml(const QString &path, bool wantAbos, bool wantRules);
    bool readAboJson(const QString &path);
    bool readBlacklistJson(const QString &path);
    void readHistoryText(const QString &path, QHash<QString, History::Entry> &out);
    void readHistoryDb(const QString &path, const QString &table, QHash<QString, History::Entry> &out);
};
