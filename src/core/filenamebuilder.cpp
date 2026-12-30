// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filenamebuilder.h"

#include <QUrl>

namespace FileNameBuilder {

QString sanitize(const QString &name)
{
    QString out;
    out.reserve(name.size());
    for (QChar c : name) {
        switch (c.unicode()) {
        case '/': case '\\': case ':': case '*': case '?': case '"': case '<': case '>': case '|':
            out += QLatin1Char('_');
            break;
        case '\n': case '\r': case '\t':
            out += QLatin1Char(' ');
            break;
        default:
            if (c.unicode() < 0x20)
                break;
            out += c;
        }
    }
    out = out.trimmed();
    while (out.endsWith(QLatin1Char('.')))
        out.chop(1);
    return out;
}

QString suffixFromUrl(const QString &url)
{
    QString path = QUrl(url).path();
    if (path.isEmpty())
        path = url;
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    if (dot < 0 || dot < slash)
        return QString();
    QString s = path.mid(dot + 1);
    if (s.size() > 5)
        return QStringLiteral("---");
    return s;
}

QString urlHash(const QString &url)
{
    // Same algorithm as java.lang.String#hashCode so names match MediathekView.
    qint32 h = 0;
    for (QChar c : url)
        h = qint32(quint32(31) * quint32(h) + c.unicode());
    const qint64 a = qAbs(qint64(h));
    return QString::number(a).rightJustified(10, QLatin1Char('0'));
}

QString fileNameFromUrl(const QString &url)
{
    QString path = QUrl(url).path();
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

static QString stripSuffix(const QString &name)
{
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? name.left(dot) : name;
}

static QString field(const QString &v, int maxLen)
{
    QString s = sanitize(v);
    if (maxLen > 0 && s.size() > maxLen)
        s = s.left(maxLen).trimmed();
    return s;
}

QString build(const QString &pattern, const Film &film, const QString &downloadUrl, int maxFieldLength,
              const QDateTime &now)
{
    const QDateTime sent = film.dateTime().isValid() ? film.dateTime() : now;
    QString quality;
    if (downloadUrl == film.urlFor(Resolution::High) && film.hasHd())
        quality = QStringLiteral("HD");
    else if (downloadUrl == film.url)
        quality = QStringLiteral("H");
    else if (downloadUrl == film.urlFor(Resolution::Low))
        quality = QStringLiteral("L");

    const QString suffix = suffixFromUrl(downloadUrl);
    const QString hash = urlHash(downloadUrl);

    QString out;
    out.reserve(pattern.size() * 3);
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if (c != QLatin1Char('%') || i + 1 >= pattern.size()) {
            out += c;
            continue;
        }
        const QChar k = pattern.at(++i);
        switch (k.unicode()) {
        case 't': out += field(film.thema, maxFieldLength); break;
        case 'T': out += field(film.title, maxFieldLength); break;
        case 's': out += field(film.sender, maxFieldLength); break;
        case 'N': out += field(stripSuffix(fileNameFromUrl(downloadUrl)), maxFieldLength); break;
        case 'D': out += sent.toString(QStringLiteral("yyyyMMdd")); break;
        case 'd': out += sent.toString(QStringLiteral("HHmmss")); break;
        case 'H': out += now.toString(QStringLiteral("yyyyMMdd")); break;
        case 'h': out += now.toString(QStringLiteral("HHmmss")); break;
        case '1': out += sent.toString(QStringLiteral("dd")); break;
        case '2': out += sent.toString(QStringLiteral("MM")); break;
        case '3': out += sent.toString(QStringLiteral("yyyy")); break;
        case '4': out += sent.toString(QStringLiteral("HH")); break;
        case '5': out += sent.toString(QStringLiteral("mm")); break;
        case '6': out += sent.toString(QStringLiteral("ss")); break;
        case 'i': out += QString::number(now.toMSecsSinceEpoch()); break;
        case 'q': out += quality; break;
        case 'S': out += suffix; break;
        case 'Z': out += hash; break;
        case 'E': {
            // season and episode; if unknown the following separator is dropped, too
            const QString se = film.episodeString();
            out += se;
            if (se.isEmpty() && i + 1 < pattern.size() && QStringLiteral("-_ ").contains(pattern.at(i + 1)))
                ++i;
            break;
        }
        case 'z': out += hash + QLatin1Char('.') + suffix; break;
        case '%': out += QLatin1Char('%'); break;
        default:
            out += QLatin1Char('%');
            out += k;
        }
    }
    out = sanitize(out);
    if (out.isEmpty())
        out = now.toString(QStringLiteral("yyyyMMdd")) + QLatin1Char('_') + field(film.thema, maxFieldLength)
            + QLatin1Char('-') + field(film.title, maxFieldLength) + QStringLiteral(".mp4");
    return out;
}

} // namespace FileNameBuilder
