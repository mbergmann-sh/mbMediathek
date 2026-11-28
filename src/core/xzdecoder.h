// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <functional>

// Streaming XZ decompressor based on liblzma.
class XzDecoder
{
    Q_DECLARE_TR_FUNCTIONS(XzDecoder)

public:
    using Sink = std::function<bool(const char *data, qsizetype len)>;

    XzDecoder();
    ~XzDecoder();
    XzDecoder(const XzDecoder &) = delete;
    XzDecoder &operator=(const XzDecoder &) = delete;

    // Feeds compressed data; decompressed output is passed to sink.
    // Returns false on error (see errorString()) or if the sink returned false.
    bool feed(const char *data, qsizetype len, const Sink &sink);
    bool finish(const Sink &sink);
    bool isFinished() const { return m_finished; }
    QString errorString() const { return m_error; }

private:
    bool run(int action, const Sink &sink);
    void *m_strm = nullptr;
    bool m_finished = false;
    QString m_error;
    QByteArray m_out;
};
