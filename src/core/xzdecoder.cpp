// SPDX-License-Identifier: GPL-3.0-or-later
#include "xzdecoder.h"

#include <lzma.h>

static constexpr qsizetype OutChunk = 256 * 1024;

XzDecoder::XzDecoder()
{
    auto *s = new lzma_stream;
    *s = LZMA_STREAM_INIT;
    const lzma_ret r = lzma_stream_decoder(s, UINT64_MAX, LZMA_CONCATENATED);
    if (r != LZMA_OK)
        m_error = QStringLiteral("lzma init failed (%1)").arg(int(r));
    m_strm = s;
    m_out.resize(OutChunk);
}

XzDecoder::~XzDecoder()
{
    auto *s = static_cast<lzma_stream *>(m_strm);
    lzma_end(s);
    delete s;
}

bool XzDecoder::feed(const char *data, qsizetype len, const Sink &sink)
{
    if (!m_error.isEmpty())
        return false;
    if (m_finished)
        return true;
    auto *s = static_cast<lzma_stream *>(m_strm);
    s->next_in = reinterpret_cast<const uint8_t *>(data);
    s->avail_in = size_t(len);
    return run(LZMA_RUN, sink);
}

bool XzDecoder::finish(const Sink &sink)
{
    if (!m_error.isEmpty())
        return false;
    if (m_finished)
        return true;
    auto *s = static_cast<lzma_stream *>(m_strm);
    s->next_in = nullptr;
    s->avail_in = 0;
    if (!run(LZMA_FINISH, sink))
        return false;
    if (!m_finished) {
        m_error = QStringLiteral("XZ-Datenstrom unvollständig");
        return false;
    }
    return true;
}

bool XzDecoder::run(int action, const Sink &sink)
{
    auto *s = static_cast<lzma_stream *>(m_strm);
    for (;;) {
        s->next_out = reinterpret_cast<uint8_t *>(m_out.data());
        s->avail_out = size_t(m_out.size());
        const lzma_ret r = lzma_code(s, lzma_action(action));
        const qsizetype produced = m_out.size() - qsizetype(s->avail_out);
        if (produced > 0 && !sink(m_out.constData(), produced)) {
            m_error = QStringLiteral("abgebrochen");
            return false;
        }
        if (r == LZMA_STREAM_END) {
            m_finished = true;
            return true;
        }
        if (r != LZMA_OK && r != LZMA_BUF_ERROR) {
            m_error = QStringLiteral("XZ-Fehler (%1)").arg(int(r));
            return false;
        }
        if (r == LZMA_BUF_ERROR && produced == 0)
            return true; // needs more input
        if (s->avail_in == 0 && s->avail_out != 0)
            return true;
    }
}
