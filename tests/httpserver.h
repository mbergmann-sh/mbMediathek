// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QTcpServer>
#include <QTcpSocket>
#include <functional>

// Small HTTP server for the tests: one answer per connection.
class HttpServer : public QTcpServer
{
public:
    struct Request
    {
        QByteArray path;      // with query
        QByteArray head;      // all headers
        QByteArray header(const QByteArray &name) const
        {
            for (const QByteArray &l : head.split('\n'))
                if (l.toLower().startsWith(name.toLower() + ':'))
                    return l.mid(name.size() + 1).trimmed();
            return QByteArray();
        }
    };
    struct Response
    {
        QByteArray body;
        int status = 200;
        QByteArray headers = {};   // "Name: value\r\n"
        qint64 cutAfter = -1;      // close the connection after that many bytes
        bool hang = false;         // never finish
    };
    std::function<Response(const Request &)> handler;
    QList<Request> requests;

    HttpServer()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, s, [this, s] {
                    const QByteArray in = s->property("in").toByteArray() + s->readAll();
                    s->setProperty("in", in);
                    if (!in.contains("\r\n\r\n") || s->property("done").toBool())
                        return;
                    s->setProperty("done", true);
                    const Request r{in.split(' ').value(1), in};
                    requests.append(r);
                    const Response a = handler(r);
                    s->write("HTTP/1.1 " + QByteArray::number(a.status) + " X\r\nConnection: close\r\nContent-Length: "
                             + QByteArray::number(a.body.size()) + "\r\n" + a.headers + "\r\n");
                    s->write(a.cutAfter >= 0 ? a.body.left(a.cutAfter) : a.body);
                    if (!a.hang)
                        s->disconnectFromHost();
                });
            }
        });
    }
    QString url(const QString &path) const { return QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path); }
};
