// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "livetv.h"

#include "filmstore.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <algorithm>

static QNetworkRequest request(const QString &url)
{
    QNetworkRequest r{QUrl(url)};
    r.setHeader(QNetworkRequest::UserAgentHeader,
                QStringLiteral("mbMediathek/") + QCoreApplication::applicationVersion());
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setTransferTimeout(20000);
    return r;
}

LiveTv::LiveTv(QNetworkAccessManager *nam, QObject *parent) : QObject(parent), m_nam(nam) {}

QVector<LiveTv::Channel> LiveTv::parseChannels(const QByteArray &json)
{
    QVector<Channel> out;
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        Channel c;
        c.key = it.key();
        c.name = it.value().toObject().value(QLatin1String("name")).toString();
        c.url = it.value().toObject().value(QLatin1String("streamUrl")).toString();
        if (!c.name.isEmpty() && !c.url.isEmpty())
            out.append(c);
    }
    std::sort(out.begin(), out.end(), [](const Channel &a, const Channel &b) { return germanLess(a.name, b.name); });
    return out;
}

bool LiveTv::parseShow(const QByteArray &json, Channel &c, const QDateTime &now)
{
    c.title.clear();
    c.subtitle.clear();
    c.description.clear();
    c.start = c.end = QDateTime();
    for (const QJsonValue &v : QJsonDocument::fromJson(json).object().value(QLatin1String("shows")).toArray()) {
        const QJsonObject o = v.toObject();
        const QDateTime end = QDateTime::fromString(o.value(QLatin1String("endTime")).toString(), Qt::ISODateWithMs);
        if (end.isValid() && end <= now)
            continue;
        c.title = o.value(QLatin1String("title")).toString();
        c.subtitle = o.value(QLatin1String("subtitle")).toString();
        c.description = o.value(QLatin1String("description")).toString();
        c.start = QDateTime::fromString(o.value(QLatin1String("startTime")).toString(), Qt::ISODateWithMs).toLocalTime();
        c.end = end.toLocalTime();
        return true;
    }
    return false;
}

void LiveTv::refresh()
{
    if (m_loading)
        return;
    if (!m_channels.isEmpty()) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (int i = 0; i < m_channels.size(); ++i)
            if (m_channels.at(i).nextQueryMs <= now)
                loadShow(i);
        return;
    }
    m_loading = true;
    QNetworkReply *reply = m_nam->get(request(m_base + QStringLiteral("/v1/channelinfolist")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_loading = false;
        const QVector<Channel> list = parseChannels(reply->readAll());
        if (reply->error() != QNetworkReply::NoError || list.isEmpty()) {
            emit failed(reply->error() != QNetworkReply::NoError ? reply->errorString() : tr("No channels received"));
            return;
        }
        m_channels = list;
        emit channelsLoaded();
        refresh();
    });
}

void LiveTv::loadShow(int index)
{
    // Do not ask again before the answer is there, and at most every five minutes on errors.
    m_channels[index].nextQueryMs = QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000;
    const QString key = QString::fromLatin1(QUrl::toPercentEncoding(m_channels.at(index).key));
    QNetworkReply *reply = m_nam->get(request(m_base + QStringLiteral("/v1/shows/") + key));
    connect(reply, &QNetworkReply::finished, this, [this, reply, index] {
        reply->deleteLater();
        Channel &c = m_channels[index];
        if (parseShow(reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray(), c,
                      QDateTime::currentDateTimeUtc())
            && c.end.isValid())
            c.nextQueryMs = c.end.toMSecsSinceEpoch() + 1000;
        emit channelChanged(index);
    });
}
