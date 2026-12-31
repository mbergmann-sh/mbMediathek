// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "listcache.h"

#include <QDataStream>
#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QSet>
#include <QtConcurrent/QtConcurrentMap>
#include <atomic>
#include <cstring>

namespace {

const char kMagic[] = "mbMediathek film cache 1";
constexpr int kBlockFilms = 8192;   // films that are packed together, all blocks are read in parallel

class Writer
{
public:
    template<typename T> void number(T v) { m_out.append(reinterpret_cast<const char *>(&v), sizeof v); }
    void bytes(const QByteArray &b)
    {
        number(quint32(b.size()));
        m_out.append(b);
    }
    void text(const QString &s)
    {
        number(quint32(s.size()));
        m_out.append(reinterpret_cast<const char *>(s.constData()), s.size() * 2);
    }
    QByteArray m_out;
};

class Reader
{
public:
    explicit Reader(const QByteArray &d) : m_pos(d.constData()), m_end(m_pos + d.size()) {}

    template<typename T> T number()
    {
        T v{};
        if (const char *p = take(sizeof v))
            memcpy(&v, p, sizeof v);
        return v;
    }
    QByteArray bytes()
    {
        const quint32 n = number<quint32>();
        const char *p = take(n);
        return p && n ? QByteArray(p, qsizetype(n)) : QByteArray();
    }
    QString text()
    {
        const quint32 n = number<quint32>();
        const char *p = take(qint64(n) * 2);
        if (!p || !n)
            return QString();
        QString s(qsizetype(n), Qt::Uninitialized);
        memcpy(s.data(), p, size_t(n) * 2);
        return s;
    }
    bool ok() const { return m_ok; }
    bool atEnd() const { return m_pos == m_end; }

private:
    const char *take(qint64 n)
    {
        if (!m_ok || n > m_end - m_pos) {
            m_ok = false;
            return nullptr;
        }
        const char *p = m_pos;
        m_pos += n;
        return p;
    }
    const char *m_pos, *m_end;
    bool m_ok = true;
};

struct Block
{
    int from = 0, to = 0;
    QByteArray packed;
};

QVector<Block> makeBlocks(int films)
{
    QVector<Block> blocks;
    for (int i = 0; i < films; i += kBlockFilms)
        blocks.append({i, qMin(films, i + kBlockFilms), {}});
    return blocks;
}

void pack(const FilmData &d, const QHash<QString, int> &senders, Block &b)
{
    Writer w;
    w.m_out.reserve((b.to - b.from) * 700);
    const QChar *lastThema = nullptr;
    for (int i = b.from; i < b.to; ++i) {
        const Film &f = d.films.at(i);
        w.number(quint16(senders.value(f.sender)));
        const bool sameThema = i > b.from && f.thema.constData() == lastThema;
        lastThema = f.thema.constData();
        w.number(quint8(sameThema));
        if (!sameThema)
            w.text(f.thema);
        w.text(f.title);
        w.bytes(f.description);
        w.bytes(f.url.bytes());
        w.bytes(f.urlLow.bytes());
        w.bytes(f.urlHd.bytes());
        w.bytes(f.urlSubtitle.bytes());
        w.bytes(f.website.bytes());
        w.text(f.geo);
        w.number(f.timestamp);
        w.number(f.durationSecs);
        w.number(f.sizeMb);
        w.number(f.episode);
        w.number(f.season);
        w.number(f.flags);
        w.number(qint32(d.rankSender.at(i)));
        w.number(qint32(d.rankThema.at(i)));
        w.number(qint32(d.rankTitle.at(i)));
    }
    b.packed = qCompress(w.m_out, 1);
}

struct Target
{
    Film *films;
    int *rankSender, *rankThema, *rankTitle;
    int count;
};

bool unpack(const Block &b, const QStringList &senders, const Target &t)
{
    const QByteArray raw = qUncompress(b.packed);   // checks a checksum, too
    Reader r(raw);
    QString thema;
    QSet<QString> geos;   // few different values, share them
    auto rank = [&](int &out) {
        out = r.number<qint32>();
        return out >= 0 && out < t.count;
    };
    for (int i = b.from; i < b.to; ++i) {
        Film &f = t.films[i];
        const int sender = r.number<quint16>();
        if (sender >= senders.size())
            return false;
        f.sender = senders.at(sender);
        if (!r.number<quint8>())
            thema = r.text();
        f.thema = thema;
        f.title = r.text();
        f.description = r.bytes();
        f.url = Url8(r.bytes());
        f.urlLow = Url8(r.bytes());
        f.urlHd = Url8(r.bytes());
        f.urlSubtitle = Url8(r.bytes());
        f.website = Url8(r.bytes());
        const QString geo = r.text();
        if (!geo.isEmpty())
            f.geo = *geos.insert(geo);
        f.timestamp = r.number<qint64>();
        f.durationSecs = r.number<qint32>();
        f.sizeMb = r.number<qint32>();
        f.episode = r.number<qint32>();
        f.season = r.number<qint16>();
        f.flags = r.number<quint16>();
        if (!rank(t.rankSender[i]) || !rank(t.rankThema[i]) || !rank(t.rankTitle[i]) || !r.ok())
            return false;
    }
    return r.atEnd();
}

} // namespace

bool ListCache::write(const QString &path, const FilmData &data, const QByteArray &key)
{
    QHash<QString, int> senders;
    for (const QString &s : data.senders)
        senders.insert(s, int(senders.size()));
    if (senders.size() > 0xFFFF)
        return false;
    QVector<Block> blocks = makeBlocks(int(data.films.size()));
    // One after the other: nobody waits for this, and searching must stay fast meanwhile.
    for (Block &b : blocks)
        pack(data, senders, b);

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    QDataStream s(&f);
    s.setVersion(QDataStream::Qt_6_0);
    s << QByteArray(kMagic) << key << data.meta.created << data.meta.id << data.senders << data.themen
      << qint32(data.films.size());
    for (const Block &b : std::as_const(blocks))
        s << b.packed;
    return s.status() == QDataStream::Ok && f.commit();
}

bool ListCache::read(const QString &path, const QByteArray &key, FilmData *data)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QDataStream s(&f);
    s.setVersion(QDataStream::Qt_6_0);
    QByteArray magic, savedKey;
    s >> magic;
    if (magic != kMagic)
        return false;
    s >> savedKey;
    if (savedKey != key)
        return false;
    FilmData d;
    qint32 count = 0;
    s >> d.meta.created >> d.meta.id >> d.senders >> d.themen >> count;
    if (s.status() != QDataStream::Ok || count <= 0 || count > f.size())
        return false;
    QVector<Block> blocks = makeBlocks(count);
    for (Block &b : blocks)
        s >> b.packed;
    if (s.status() != QDataStream::Ok)
        return false;

    d.films.resize(count);
    d.rankSender.resize(count);
    d.rankThema.resize(count);
    d.rankTitle.resize(count);
    const Target target{d.films.data(), d.rankSender.data(), d.rankThema.data(), d.rankTitle.data(), count};
    std::atomic_bool ok{true};
    QtConcurrent::blockingMap(blocks, [&](Block &b) {
        if (!unpack(b, d.senders, target))
            ok = false;
        b.packed.clear();
    });
    if (!ok)
        return false;

    // Same result as in FilmData::build(): of films with the same URL the one that is no duplicate counts.
    d.urlIndex.reserve(count);
    for (int i = 0; i < count; ++i) {
        const Film &film = target.films[i];
        if (!film.has(Film::Duplicate) || !d.urlIndex.contains(film.url.bytes()))
            d.urlIndex.insert(film.url.bytes(), i);
    }
    *data = std::move(d);
    return true;
}
