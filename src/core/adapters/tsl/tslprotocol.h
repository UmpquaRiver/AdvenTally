// SPDX-License-Identifier: GPL-3.0-or-later
//
// TSL UMD protocol, versions 3.1 and 5.0: decoding what tally senders
// (vision mixers, routers, Companion) send to under-monitor displays, plus
// encoders for tests and simulators. No I/O here: everything works on bytes,
// so it can be unit-tested and fuzzed.
//
// v3.1: fixed 18-byte messages.
//   [0] 0x80 + address (0..126)
//   [1] control: bit0..3 tally 1..4, bit4..5 brightness, bit6..7 zero
//   [2..17] 16 characters of ASCII display text
//   Over UDP a datagram holds one or more messages; over TCP they are
//   simply concatenated.
//
// v5.0: little-endian packets.
//   PBC u16 (bytes that follow) | VER u8 | FLAGS u8 | SCREEN u16 | DMSG...
//   FLAGS bit0: text is UTF-16LE; bit1: screen control packet (no DMSGs).
//   DMSG: INDEX u16 | CONTROL u16 | LENGTH u16 | LENGTH bytes of text
//   CONTROL: bit0..1 right lamp, bit2..3 text tally, bit4..5 left lamp,
//            bit6..7 brightness, bit15 control data instead of text.
//   Lamp values: 0 off, 1 red, 2 green, 3 amber. Index/screen 0xFFFF = all.
//   Over TCP each packet is wrapped: DLE STX (0xFE 0x02) + packet, with any
//   0xFE inside the packet sent twice.
#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QString>

#include <array>
#include <cstdint>
#include <optional>

namespace adv::tsl {

inline constexpr int kV31MessageSize = 18;
inline constexpr int kV31MaxAddress = 126;
inline constexpr int kV50MaxPacket = 2048;
inline constexpr quint16 kBroadcast = 0xFFFF;

enum Lamp : int { Off = 0, Red = 1, Green = 2, Amber = 3 };

/** One display update, from either version. */
struct DisplayUpdate {
    int version = 5;       ///< 3 (3.1) or 5 (5.0)
    quint16 screen = 0;    ///< v5 only
    quint16 index = 0;     ///< v3.1 address or v5 display index (kBroadcast = all)
    std::optional<QString> text; ///< absent for v5 control-data messages
    /** v3.1: tally 1..4 as 0/1. v5: {right, text, left, unused} as Lamp values. */
    std::array<int, 4> tally{};
    int brightness = 0;    ///< 0..3

    friend bool operator==(const DisplayUpdate &, const DisplayUpdate &) = default;
};

// ---- v3.1 -----------------------------------------------------------------

/** Every valid 18-byte message in a UDP datagram; invalid ones are skipped. */
[[nodiscard]] QList<DisplayUpdate> parseV31Datagram(QByteArrayView data);

/** v3.1 over TCP: resynchronises on the next address byte after garbage. */
class V31StreamDecoder {
public:
    QList<DisplayUpdate> feed(QByteArrayView data);

private:
    QByteArray m_buffer;
};

[[nodiscard]] QByteArray encodeV31(int address, std::array<bool, 4> tally, const QString &text, int brightness = 3);

// ---- v5.0 -----------------------------------------------------------------

/**
 * Decode one v5.0 packet (a UDP datagram, or one unwrapped TCP packet).
 * Returns nullopt if the packet is malformed; screen-control packets decode
 * to an empty list.
 */
[[nodiscard]] std::optional<QList<DisplayUpdate>> parseV50Packet(QByteArrayView packet);

/**
 * v5.0 over TCP. The spec wraps each packet in DLE/STX with byte stuffing;
 * some senders skip that and send packets back to back. The first byte of a
 * connection decides which (0xFE: wrapped). Use one decoder per connection.
 */
class V50StreamDecoder {
public:
    QList<DisplayUpdate> feed(QByteArrayView data);

private:
    enum class Mode { Unknown, Wrapped, Raw };
    enum class State { Hunting, AfterDle, InPacket, InPacketAfterDle };
    void wrappedByte(char c, QList<DisplayUpdate> &out);
    void rawBytes(QByteArrayView data, QList<DisplayUpdate> &out);

    Mode m_mode = Mode::Unknown;
    State m_state = State::Hunting;
    QByteArray m_packet;
};

struct V50Message {
    quint16 index = 0;
    int right = Off;
    int textTally = Off;
    int left = Off;
    QString text;
    int brightness = 3;
};
[[nodiscard]] QByteArray encodeV50(quint16 screen, const QList<V50Message> &messages, bool utf16 = false);
/** Wrap a v5.0 packet for TCP (DLE/STX plus byte stuffing). */
[[nodiscard]] QByteArray wrapV50ForTcp(const QByteArray &packet);

} // namespace adv::tsl
