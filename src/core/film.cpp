// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "film.h"

#include "episodes.h"

#include <QTimeZone>
#include <limits>

QString Film::expandUrl(const QString &compressed, const QString &base)
{
    const int pipe = compressed.indexOf(QLatin1Char('|'));
    if (pipe < 0)
        return compressed;
    bool ok = false;
    const int prefix = QStringView(compressed).left(pipe).toInt(&ok);
    if (!ok || prefix < 0 || prefix > base.size())
        return QString();
    return base.left(prefix) + compressed.mid(pipe + 1);
}

QString Film::urlFor(Resolution r) const
{
    const Url8 &raw = (r == Resolution::High) ? urlHd : (r == Resolution::Low ? urlLow : url);
    if (r == Resolution::Normal || raw.isEmpty())
        return url;
    const QString expanded = expandUrl(raw, url);
    return expanded.isEmpty() ? url.toString() : expanded;
}

QString Film::episodeString() const
{
    return SeasonEpisode{season, episode}.toString();
}

bool Film::isGeoBlocked(const QString &country) const
{
    if (geo.isEmpty() || country.isEmpty())
        return false;
    static const QStringList eu = {
        QStringLiteral("AT"), QStringLiteral("BE"), QStringLiteral("BG"), QStringLiteral("CY"), QStringLiteral("CZ"),
        QStringLiteral("DE"), QStringLiteral("DK"), QStringLiteral("EE"), QStringLiteral("ES"), QStringLiteral("FI"),
        QStringLiteral("FR"), QStringLiteral("GR"), QStringLiteral("HR"), QStringLiteral("HU"), QStringLiteral("IE"),
        QStringLiteral("IT"), QStringLiteral("LT"), QStringLiteral("LU"), QStringLiteral("LV"), QStringLiteral("MT"),
        QStringLiteral("NL"), QStringLiteral("PL"), QStringLiteral("PT"), QStringLiteral("RO"), QStringLiteral("SE"),
        QStringLiteral("SI"), QStringLiteral("SK")};
    for (QStringView part : QStringView(geo).split(QLatin1Char('-'))) {
        if (part == country || part == QLatin1String("WELT"))
            return false;
        if (part == QLatin1String("EU") && eu.contains(country))
            return false;
    }
    return true;
}

QDateTime Film::dateTime() const
{
    if (timestamp == 0)
        return QDateTime();
    return QDateTime::fromSecsSinceEpoch(timestamp).toLocalTime();
}

QString Film::dateString() const
{
    const QDateTime dt = dateTime();
    return dt.isValid() ? dt.toString(QStringLiteral("dd.MM.yyyy")) : QString();
}

QString Film::timeString() const
{
    const QDateTime dt = dateTime();
    return dt.isValid() ? dt.toString(QStringLiteral("HH:mm:ss")) : QString();
}

QString Film::durationString() const
{
    if (durationSecs <= 0)
        return QString();
    return QStringLiteral("%1:%2:%3")
        .arg(durationSecs / 3600, 2, 10, QLatin1Char('0'))
        .arg((durationSecs / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(durationSecs % 60, 2, 10, QLatin1Char('0'));
}

QString Film::identityKey() const
{
    return sender + QChar(0x1f) + thema + QChar(0x1f) + url.toString() + QChar(0x1f) + website.toString();
}

qint64 FilmListMeta::ageSeconds() const
{
    if (!created.isValid())
        return std::numeric_limits<qint64>::max();
    return created.secsTo(QDateTime::currentDateTimeUtc());
}

bool FilmListMeta::canUseDiff() const
{
    if (!created.isValid())
        return false;
    const QDateTime first(QDateTime::currentDateTimeUtc().date(), QTime(7, 0), QTimeZone::utc());
    return created > first;
}
