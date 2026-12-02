// SPDX-License-Identifier: GPL-3.0-or-later
#include "adapters/tsl/tslprotocol.h"

#include <algorithm>

namespace adv::tsl {

namespace {

constexpr char kDle = char(0xFE);
constexpr char kStx = 0x02;

quint8 byteAt(QByteArrayView d, qsizetype i) { return static_cast<quint8>(d[i]); }
quint16 u16At(QByteArrayView d, qsizetype i)
{
    return static_cast<quint16>(byteAt(d, i) | (byteAt(d, i + 1) << 8));
}

/** Display text as names: control characters become spaces, ends trimmed. */
QString cleanText(QString text)
{
    for (auto &ch : text)
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F)
            ch = QLatin1Char(' ');
    return text.trimmed();
}

/** A v3.1 message at the start of `d` (which holds at least 18 bytes). */
std::optional<DisplayUpdate> parseV31At(QByteArrayView d, bool strictText)
{
    const quint8 header = byteAt(d, 0);
    const quint8 control = byteAt(d, 1);
    if (header < 0x80 || header > 0x80 + kV31MaxAddress)
        return std::nullopt;
    if (control & 0xC0)
        return std::nullopt;
    if (strictText)
        for (qsizetype i = 2; i < kV31MessageSize; ++i)
            if (byteAt(d, i) >= 0x80)
                return std::nullopt;
    DisplayUpdate u;
    u.version = 3;
    u.index = static_cast<quint16>(header - 0x80);
    for (int i = 0; i < 4; ++i)
        u.tally[static_cast<std::size_t>(i)] = (control >> i) & 1;
    u.brightness = (control >> 4) & 3;
    u.text = cleanText(QString::fromLatin1(d.sliced(2, 16)));
    return u;
}

/** Scan for messages, stepping one byte past anything that is not one. */
QList<DisplayUpdate> scanV31(QByteArrayView d, qsizetype &consumed)
{
    QList<DisplayUpdate> out;
    qsizetype i = 0;
    while (d.size() - i >= kV31MessageSize) {
        if (auto u = parseV31At(d.sliced(i), true)) {
            out.append(*u);
            i += kV31MessageSize;
        } else {
            ++i;
        }
    }
    consumed = i;
    return out;
}

} // namespace

// ---- v3.1 -----------------------------------------------------------------

QList<DisplayUpdate> parseV31Datagram(QByteArrayView data)
{
    // The common case: whole messages. Be lenient about the text bytes there
    // (some senders use Latin-1); only resynchronise when the length is odd.
    if (!data.isEmpty() && data.size() % kV31MessageSize == 0) {
        QList<DisplayUpdate> out;
        for (qsizetype i = 0; i < data.size(); i += kV31MessageSize)
            if (auto u = parseV31At(data.sliced(i), false))
                out.append(*u);
        return out;
    }
    qsizetype consumed = 0;
    return scanV31(data, consumed);
}

QList<DisplayUpdate> V31StreamDecoder::feed(QByteArrayView data)
{
    m_buffer.append(data);
    qsizetype consumed = 0;
    auto out = scanV31(m_buffer, consumed);
    m_buffer.remove(0, consumed);
    return out;
}

QByteArray encodeV31(int address, std::array<bool, 4> tally, const QString &text, int brightness)
{
    QByteArray out(kV31MessageSize, ' ');
    out[0] = static_cast<char>(0x80 + std::clamp(address, 0, kV31MaxAddress));
    int control = (std::clamp(brightness, 0, 3) << 4);
    for (int i = 0; i < 4; ++i)
        if (tally[static_cast<std::size_t>(i)])
            control |= 1 << i;
    out[1] = static_cast<char>(control);
    const QByteArray latin = text.toLatin1().left(16);
    for (qsizetype i = 0; i < latin.size(); ++i)
        out[2 + i] = latin[i];
    return out;
}

// ---- v5.0 -----------------------------------------------------------------

std::optional<QList<DisplayUpdate>> parseV50Packet(QByteArrayView packet)
{
    if (packet.size() < 6 || packet.size() > kV50MaxPacket)
        return std::nullopt;
    const qsizetype end = qsizetype(u16At(packet, 0)) + 2;
    if (end < 6 || end > packet.size())
        return std::nullopt;
    const quint8 flags = byteAt(packet, 3);
    const quint16 screen = u16At(packet, 4);
    const bool utf16 = flags & 0x01;
    if (flags & 0x02)
        return QList<DisplayUpdate>{}; // screen control: nothing for tally

    QList<DisplayUpdate> out;
    qsizetype i = 6;
    while (i < end) {
        if (end - i < 6)
            return std::nullopt;
        DisplayUpdate u;
        u.version = 5;
        u.screen = screen;
        u.index = u16At(packet, i);
        const quint16 control = u16At(packet, i + 2);
        const qsizetype length = u16At(packet, i + 4);
        i += 6;
        if (length > end - i)
            return std::nullopt;
        u.tally = {control & 3, (control >> 2) & 3, (control >> 4) & 3, 0};
        u.brightness = (control >> 6) & 3;
        if (!(control & 0x8000)) {
            const auto bytes = packet.sliced(i, length);
            if (utf16) {
                QString text;
                for (qsizetype k = 0; k + 1 < bytes.size(); k += 2)
                    text.append(QChar(u16At(bytes, k)));
                u.text = cleanText(text);
            } else {
                u.text = cleanText(QString::fromUtf8(bytes));
            }
        }
        i += length;
        out.append(u);
    }
    return out;
}

QList<DisplayUpdate> V50StreamDecoder::feed(QByteArrayView data)
{
    QList<DisplayUpdate> out;
    if (data.isEmpty())
        return out;
    if (m_mode == Mode::Unknown)
        m_mode = data[0] == kDle ? Mode::Wrapped : Mode::Raw;
    if (m_mode == Mode::Raw) {
        rawBytes(data, out);
        return out;
    }
    for (const char c : data)
        wrappedByte(c, out);
    return out;
}

void V50StreamDecoder::wrappedByte(char c, QList<DisplayUpdate> &out)
{
    auto complete = [this] {
        return m_packet.size() >= 2 && m_packet.size() == qsizetype(u16At(m_packet, 0)) + 2;
    };
    switch (m_state) {
    case State::Hunting:
        if (c == kDle)
            m_state = State::AfterDle;
        return;
    case State::AfterDle:
        if (c == kStx) {
            m_packet.clear();
            m_state = State::InPacket;
        } else {
            m_state = State::Hunting;
        }
        return;
    case State::InPacket:
        if (c == kDle) {
            m_state = State::InPacketAfterDle;
            return;
        }
        m_packet.append(c);
        break;
    case State::InPacketAfterDle:
        if (c == kDle) {
            m_packet.append(c);
            m_state = State::InPacket;
            break;
        }
        // A new packet (or garbage) before this one was complete: drop it.
        m_packet.clear();
        m_state = c == kStx ? State::InPacket : State::Hunting;
        return;
    }
    if (m_packet.size() > kV50MaxPacket) {
        m_packet.clear();
        m_state = State::Hunting;
        return;
    }
    if (complete()) {
        if (auto updates = parseV50Packet(m_packet))
            out.append(*updates);
        m_packet.clear();
        m_state = State::Hunting;
    }
}

void V50StreamDecoder::rawBytes(QByteArrayView data, QList<DisplayUpdate> &out)
{
    m_packet.append(data);
    while (m_packet.size() >= 2) {
        const qsizetype size = qsizetype(u16At(m_packet, 0)) + 2;
        if (size < 6 || size > kV50MaxPacket) {
            // Lost sync; nothing to resynchronise on without framing.
            m_packet.clear();
            m_mode = Mode::Unknown;
            return;
        }
        if (m_packet.size() < size)
            return;
        if (auto updates = parseV50Packet(QByteArrayView(m_packet).first(size)))
            out.append(*updates);
        m_packet.remove(0, size);
    }
}

QByteArray encodeV50(quint16 screen, const QList<V50Message> &messages, bool utf16)
{
    QByteArray body;
    auto put16 = [&body](quint16 v) {
        body.append(static_cast<char>(v & 0xFF));
        body.append(static_cast<char>(v >> 8));
    };
    body.append(char(0));                    // VER
    body.append(static_cast<char>(utf16 ? 1 : 0)); // FLAGS
    put16(screen);
    for (const auto &m : messages) {
        put16(m.index);
        put16(static_cast<quint16>((m.right & 3) | ((m.textTally & 3) << 2) | ((m.left & 3) << 4)
                                   | ((m.brightness & 3) << 6)));
        QByteArray text;
        if (utf16) {
            for (const QChar ch : m.text) {
                text.append(static_cast<char>(ch.unicode() & 0xFF));
                text.append(static_cast<char>(ch.unicode() >> 8));
            }
        } else {
            text = m.text.toUtf8();
        }
        put16(static_cast<quint16>(text.size()));
        body.append(text);
    }
    QByteArray out;
    const auto pbc = static_cast<quint16>(body.size());
    out.append(static_cast<char>(pbc & 0xFF));
    out.append(static_cast<char>(pbc >> 8));
    out.append(body);
    return out;
}

QByteArray wrapV50ForTcp(const QByteArray &packet)
{
    QByteArray out;
    out.reserve(packet.size() + 8);
    out.append(kDle);
    out.append(kStx);
    for (const char c : packet) {
        out.append(c);
        if (c == kDle)
            out.append(kDle);
    }
    return out;
}

} // namespace adv::tsl
