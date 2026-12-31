// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QDateTime>
#include <QObject>
#include <QVector>

class QNetworkAccessManager;

// Live streams of the channels with the current programme, from the Zapp service of the
// MediathekView project.
class LiveTv : public QObject
{
    Q_OBJECT
public:
    struct Channel
    {
        QString key, name, url;
        QString title, subtitle, description;   // current programme, may be empty
        QDateTime start, end;
        qint64 nextQueryMs = 0;
    };

    explicit LiveTv(QNetworkAccessManager *nam, QObject *parent = nullptr);

    const QVector<Channel> &channels() const { return m_channels; }
    void setBaseUrl(const QString &url) { m_base = url; }

    // Loads the channel list if necessary and the programme of all channels whose current
    // show has ended.
    void refresh();

    static QVector<Channel> parseChannels(const QByteArray &json);
    static bool parseShow(const QByteArray &json, Channel &channel, const QDateTime &now);

signals:
    void channelsLoaded();
    void channelChanged(int index);
    void failed(const QString &error);

private:
    void loadShow(int index);

    QNetworkAccessManager *m_nam;
    QString m_base = QStringLiteral("https://api.zapp.mediathekview.de");
    QVector<Channel> m_channels;
    bool m_loading = false;
};
