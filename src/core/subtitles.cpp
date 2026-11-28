// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "subtitles.h"

#include <QRegularExpression>
#include <QStringList>
#include <QXmlStreamReader>

namespace Subtitles {

namespace {

struct Timing
{
    double frameRate = 30.0;
    double tickRate = 1.0;
};

// Returns milliseconds or -1.
qint64 parseTime(const QString &s, const Timing &t)
{
    const QString v = s.trimmed();
    if (v.isEmpty())
        return -1;
    static const QRegularExpression clock(QStringLiteral("^(\\d+):(\\d{2}):(\\d{2})(?:([.,]\\d+)|:(\\d+))?$"));
    const QRegularExpressionMatch m = clock.match(v);
    if (m.hasMatch()) {
        qint64 ms = (m.captured(1).toLongLong() * 3600 + m.captured(2).toLongLong() * 60 + m.captured(3).toLongLong()) * 1000;
        if (!m.captured(4).isEmpty())
            ms += qRound64(QStringView(m.captured(4)).mid(1).toString().prepend(QStringLiteral("0.")).toDouble() * 1000.0);
        else if (!m.captured(5).isEmpty())
            ms += qRound64(m.captured(5).toDouble() * 1000.0 / t.frameRate);
        return ms;
    }
    static const QRegularExpression offset(QStringLiteral("^([\\d.]+)(h|ms|m|s|f|t)$"));
    const QRegularExpressionMatch o = offset.match(v);
    if (o.hasMatch()) {
        const double n = o.captured(1).toDouble();
        const QString u = o.captured(2);
        if (u == QLatin1String("h")) return qRound64(n * 3600000.0);
        if (u == QLatin1String("m")) return qRound64(n * 60000.0);
        if (u == QLatin1String("s")) return qRound64(n * 1000.0);
        if (u == QLatin1String("ms")) return qRound64(n);
        if (u == QLatin1String("f")) return qRound64(n * 1000.0 / t.frameRate);
        if (u == QLatin1String("t")) return qRound64(n * 1000.0 / t.tickRate);
    }
    return -1;
}

QString srtTime(qint64 ms)
{
    return QStringLiteral("%1:%2:%3,%4")
        .arg(ms / 3600000, 2, 10, QLatin1Char('0'))
        .arg((ms / 60000) % 60, 2, 10, QLatin1Char('0'))
        .arg((ms / 1000) % 60, 2, 10, QLatin1Char('0'))
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

} // namespace

QString ttmlToSrt(const QByteArray &ttml)
{
    QXmlStreamReader xml(ttml);
    Timing timing;
    QStringList out;
    int counter = 0;

    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        const QStringView name = xml.name();
        if (name == QLatin1String("tt")) {
            const QXmlStreamAttributes a = xml.attributes();
            for (const QXmlStreamAttribute &attr : a) {
                if (attr.name() == QLatin1String("frameRate"))
                    timing.frameRate = qMax(1.0, attr.value().toDouble());
                else if (attr.name() == QLatin1String("tickRate"))
                    timing.tickRate = qMax(1.0, attr.value().toDouble());
            }
        } else if (name == QLatin1String("p")) {
            const QXmlStreamAttributes a = xml.attributes();
            const qint64 begin = parseTime(a.value(QLatin1String("begin")).toString(), timing);
            qint64 end = parseTime(a.value(QLatin1String("end")).toString(), timing);
            if (end < 0) {
                const qint64 dur = parseTime(a.value(QLatin1String("dur")).toString(), timing);
                if (dur >= 0 && begin >= 0)
                    end = begin + dur;
            }
            // Collect text until </p>, translating <br/> into line breaks.
            QString text;
            int depth = 1;
            while (!xml.atEnd() && depth > 0) {
                xml.readNext();
                if (xml.isStartElement()) {
                    ++depth;
                    if (xml.name() == QLatin1String("br"))
                        text += QLatin1Char('\n');
                } else if (xml.isEndElement()) {
                    --depth;
                } else if (xml.isCharacters()) {
                    text += xml.text().toString();
                }
            }
            QStringList lines;
            for (const QString &l : text.split(QLatin1Char('\n'))) {
                const QString s = l.simplified();
                if (!s.isEmpty())
                    lines << s;
            }
            if (begin < 0 || end < 0 || lines.isEmpty())
                continue;
            out << QString::number(++counter) << srtTime(begin) + QStringLiteral(" --> ") + srtTime(end)
                << lines.join(QLatin1Char('\n')) << QString();
        }
    }
    if (counter == 0)
        return QString();
    return out.join(QLatin1Char('\n'));
}

QString guessSuffix(const QString &url, const QByteArray &content)
{
    const QByteArray head = content.left(512).trimmed();
    if (head.startsWith("WEBVTT"))
        return QStringLiteral("vtt");
    if (head.startsWith("<?xml") || head.startsWith("<tt"))
        return QStringLiteral("ttml");
    const QString lower = url.toLower();
    if (lower.contains(QLatin1String(".vtt")))
        return QStringLiteral("vtt");
    if (lower.contains(QLatin1String(".srt")))
        return QStringLiteral("srt");
    return QStringLiteral("ttml");
}

} // namespace Subtitles
