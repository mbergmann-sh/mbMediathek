// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "mvimport.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTextStream>
#include <QXmlStreamReader>

namespace {

bool isTrue(const QString &s) { return s.trimmed().compare(QLatin1String("true"), Qt::CaseInsensitive) == 0; }

QDate germanDate(const QString &s) { return QDate::fromString(s.trimmed(), QStringLiteral("dd.MM.yyyy")); }

// The array "rules" of a version-1 rule file; ok is false if the file is damaged.
QJsonArray rulesOf(const QString &path, bool &ok)
{
    QFile f(path);
    ok = false;
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    ok = doc.isObject() && doc.object().value(QLatin1String("rules")).isArray();
    return doc.object().value(QLatin1String("rules")).toArray();
}

} // namespace

QString MvImport::defaultFolder()
{
#ifdef Q_OS_MACOS
    const QString mac = QDir::home().filePath(QStringLiteral("Library/Application Support/MediathekView"));
    if (QFileInfo::exists(mac))
        return mac;
#endif
    return QDir::home().filePath(QStringLiteral(".mediathek3"));
}

MvImport MvImport::read(const QString &folder)
{
    MvImport r;
    const QDir dir(folder);
    auto path = [&dir](const char *name) { return dir.filePath(QLatin1String(name)); };

    // Newer versions keep the rules in JSON files and ignore the entries in mediathek.xml.
    const bool aboJson = QFileInfo::exists(path("abo-rules.json"));
    const bool blackJson = QFileInfo::exists(path("blacklist-rules.json"));
    const bool aboOk = aboJson && r.readAboJson(path("abo-rules.json"));
    const bool blackOk = blackJson && r.readBlacklistJson(path("blacklist-rules.json"));
    if ((!aboOk || !blackOk) && QFileInfo::exists(path("mediathek.xml")))
        r.readXml(path("mediathek.xml"), !aboOk, !blackOk);

    if (QFileInfo::exists(path("history.db")))
        r.readHistoryDb(path("history.db"), QStringLiteral("seen_history"), r.seen);
    if (QFileInfo::exists(path("history.txt")))
        r.readHistoryText(path("history.txt"), r.seen);
    if (QFileInfo::exists(path("abo-history.db")))
        r.readHistoryDb(path("abo-history.db"), QStringLiteral("abo_history"), r.aboHistory);
    if (QFileInfo::exists(path("downloadAbos.txt")))
        r.readHistoryText(path("downloadAbos.txt"), r.aboHistory);
    return r;
}

bool MvImport::readAboJson(const QString &path)
{
    bool ok = false;
    const QJsonArray arr = rulesOf(path, ok);
    if (!ok) {
        errors << QFileInfo(path).fileName();
        return false;
    }
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        auto text = [&o](const char *key) { return o.value(QLatin1String(key)).toString(); };
        if (o.value(QLatin1String("type")).toString(QStringLiteral("classic")) != QLatin1String("classic"))
            continue;
        Abo a;
        a.active = o.value(QLatin1String("active")).toBool(true);
        a.name = text("name");
        a.sender = text("sender");
        a.thema = text("topic");
        a.title = text("title");
        a.themaTitle = text("topicTitle");
        a.irgendwo = text("anywhere");
        a.durationMin = qMax(0, o.value(QLatin1String("minimumDurationMinutes")).toInt());
        a.durationIsMinimum = text("filmLengthMode") != QLatin1String("maximum");
        a.subDir = text("targetPath");
        a.lastDownload = QDate::fromString(text("lastDownloadDate"), Qt::ISODate);
        a.noAutoStart = o.value(QLatin1String("doNotStartAutomatically")).toBool();
        if (!a.isInvalid())
            abos.append(a);
    }
    return true;
}

bool MvImport::readBlacklistJson(const QString &path)
{
    bool ok = false;
    const QJsonArray arr = rulesOf(path, ok);
    if (!ok) {
        errors << QFileInfo(path).fileName();
        return false;
    }
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        BlacklistRule r;
        r.sender = o.value(QLatin1String("sender")).toString();
        r.thema = o.value(QLatin1String("topic")).toString();
        r.title = o.value(QLatin1String("title")).toString();
        r.themaTitle = o.value(QLatin1String("topicTitle")).toString();
        r.active = o.value(QLatin1String("active")).toBool(true);
        if (!r.isEmpty())
            rules.append(r);
    }
    return true;
}

void MvImport::readXml(const QString &path, bool wantAbos, bool wantRules)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        errors << QFileInfo(path).fileName();
        return;
    }
    QXmlStreamReader xml(&f);
    // Reads the children of the current element as name -> text.
    auto fields = [&xml] {
        QHash<QString, QString> h;
        while (xml.readNextStartElement()) {
            const QString name = xml.name().toString();
            h.insert(name, xml.readElementText(QXmlStreamReader::IncludeChildElements));
        }
        return h;
    };
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (wantAbos && xml.name() == QLatin1String("Abonnement")) {
            const auto h = fields();
            Abo a;
            a.active = isTrue(h.value(QStringLiteral("aktiv"), QStringLiteral("true")));
            a.name = h.value(QStringLiteral("Name"));
            a.sender = h.value(QStringLiteral("Sender"));
            a.thema = h.value(QStringLiteral("Thema"));
            a.title = h.value(QStringLiteral("Titel"));
            a.themaTitle = h.value(QStringLiteral("Thema-Titel"));
            a.irgendwo = h.value(QStringLiteral("Irgendwo"));
            a.durationMin = qMax(0, h.value(QStringLiteral("Mindestdauer")).toInt());
            a.durationIsMinimum = isTrue(h.value(QStringLiteral("min_max"), QStringLiteral("true")));
            a.subDir = h.value(QStringLiteral("Zielpfad"));
            a.lastDownload = germanDate(h.value(QStringLiteral("letztes_Abo")));
            a.noAutoStart = isTrue(h.value(QStringLiteral("nicht_automatisch_starten")));
            if (!a.isInvalid())
                abos.append(a);
        } else if (wantRules && xml.name() == QLatin1String("Blacklist")) {
            const auto h = fields();
            BlacklistRule r;
            r.sender = h.value(QStringLiteral("black-sender"));
            r.thema = h.value(QStringLiteral("black-thema"));
            r.title = h.value(QStringLiteral("black-titel"));
            r.themaTitle = h.value(QStringLiteral("black-thema-titel"));
            if (!r.isEmpty())
                rules.append(r);
        }
    }
    if (xml.hasError())
        errors << QStringLiteral("%1 (%2)").arg(QFileInfo(path).fileName(), xml.errorString());
}

void MvImport::readHistoryText(const QString &path, QHash<QString, History::Entry> &out)
{
    // dd.MM.yyyy |#| topic |#| title  |###|  url      (very old files: only the url)
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        errors << QFileInfo(path).fileName();
        return;
    }
    QTextStream in(&f);
    in.setEncoding(QStringConverter::Utf8);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        const int cut = line.lastIndexOf(QLatin1String("|###|"));
        const QString url = (cut < 0 ? line : line.mid(cut + 5)).trimmed();
        if (!url.startsWith(QLatin1String("http")) || out.contains(url))
            continue;
        History::Entry e;
        if (cut > 0) {
            const QStringList p = line.left(cut).split(QLatin1String("|#|"));
            e.date = germanDate(p.value(0));
            e.title = p.value(1).trimmed() + QStringLiteral(" - ") + p.mid(2).join(QLatin1String("|#|")).trimmed();
        }
        out.insert(url, e);
    }
}

void MvImport::readHistoryDb(const QString &path, const QString &table, QHash<QString, History::Entry> &out)
{
    // Work on a copy: MediathekView may be running, and SQLite would write next to the original.
    QTemporaryDir tmp;
    const QString copy = tmp.filePath(QStringLiteral("history.db"));
    bool ok = tmp.isValid() && QFile::copy(path, copy);
    if (ok && QFileInfo::exists(path + QStringLiteral("-wal")))
        ok = QFile::copy(path + QStringLiteral("-wal"), copy + QStringLiteral("-wal"));
    const QString name = QStringLiteral("mvimport");
    if (ok) {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(copy);
        ok = db.open();
        if (ok) {
            QSqlQuery q(db);
            // Since version 15 the table also holds audio entries; older ones have no such column.
            const bool hasSource = q.exec(QStringLiteral("SELECT source FROM %1 LIMIT 1").arg(table));
            q.finish();
            ok = q.exec(QStringLiteral("SELECT datum, thema, titel, url FROM %1%2")
                            .arg(table, hasSource ? QStringLiteral(" WHERE source = 'FILM'") : QString()));
            while (ok && q.next()) {
                const QString url = q.value(3).toString();
                if (!url.isEmpty())
                    out.insert(url, {QDate::fromString(q.value(0).toString().left(10), Qt::ISODate),
                                     q.value(1).toString() + QStringLiteral(" - ") + q.value(2).toString()});
            }
            q.finish();
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    if (!ok)
        errors << QFileInfo(path).fileName();
}
