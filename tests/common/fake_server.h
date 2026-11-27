// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// A tiny HTTP/1.1 server on 127.0.0.1 for the Windows-icon download tests. Serves SYNTHETIC icons only (never a Windows icon).
#pragma once
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <functional>

struct FakeReply {
    enum Mode { Normal, Stall, Endless, Slow } mode = Normal;
    int status = 200;
    QByteArray body;
    QByteArray location;                 // for 3xx
    QByteArray contentLength;            // overrides the real one ("" = real)
};

class FakeServer : public QObject {
public:
    explicit FakeServer(QObject* parent = nullptr) : QObject(parent) {
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while(QTcpSocket* socket = server_.nextPendingConnection()) {
                socket->setParent(this);
                auto* buffer = new QByteArray;
                connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer] {
                    *buffer += socket->readAll();
                    if(!buffer->contains("\r\n\r\n")) return;
                    const QByteArray line = buffer->left(buffer->indexOf("\r\n"));
                    const QList<QByteArray> parts = line.split(' ');
                    buffer->clear();
                    if(parts.size() < 2) { socket->disconnectFromHost(); return; }
                    respond(socket, QString::fromUtf8(parts.at(1)));
                });
                connect(socket, &QTcpSocket::disconnected, socket, [socket, buffer] { delete buffer; socket->deleteLater(); });
            }
        });
        listening_ = server_.listen(QHostAddress::LocalHost, 0);
    }
    bool listening() const { return listening_; }
    quint16 port() const { return server_.serverPort(); }
    void close() { server_.close(); }
    std::function<FakeReply(const QString& path)> handler;
    QStringList requests;                // every path asked, in order

private:
    void respond(QTcpSocket* socket, const QString& path) {
        requests << path;
        const FakeReply reply = handler ? handler(path) : FakeReply{FakeReply::Normal, 404, {}, {}, {}};
        if(reply.mode == FakeReply::Stall) return;                       // the connection just stays open
        QByteArray head = "HTTP/1.1 " + QByteArray::number(reply.status) + " X\r\nConnection: close\r\n";
        if(!reply.location.isEmpty()) head += "Location: " + reply.location + "\r\n";
        if(reply.mode == FakeReply::Endless) {
            socket->write(head + "\r\n");
            auto* timer = new QTimer(socket);
            connect(timer, &QTimer::timeout, socket, [socket] { socket->write(QByteArray(16384, '\0')); });
            timer->start(1);
            return;
        }
        head += "Content-Length: " + (reply.contentLength.isEmpty() ? QByteArray::number(reply.body.size()) : reply.contentLength) + "\r\n\r\n";
        if(reply.mode == FakeReply::Slow) {
            socket->write(head);
            auto* timer = new QTimer(socket);
            auto* offset = new int(0);
            connect(timer, &QTimer::timeout, socket, [socket, timer, offset, body = reply.body] {
                if(*offset >= body.size()) { timer->stop(); socket->disconnectFromHost(); return; }
                socket->write(body.mid(*offset, 512));
                *offset += 512;
            });
            connect(socket, &QObject::destroyed, [offset] { delete offset; });
            timer->start(60);
            return;
        }
        socket->write(head + reply.body);
        socket->disconnectFromHost();
    }
    QTcpServer server_;
    bool listening_ = false;
};
