// SPDX-License-Identifier: GPL-3.0-or-later
#include "adapters/atem/atemprotocol.h"

#include <QtEndian>

namespace adv::atem {
namespace {

std::uint16_t be16(QByteArrayView d, qsizetype offset) noexcept
{
    return qFromBigEndian<quint16>(d.data() + offset);
}

std::uint32_t be32(QByteArrayView d, qsizetype offset) noexcept
{
    return qFromBigEndian<quint32>(d.data() + offset);
}

std::uint8_t u8(QByteArrayView d, qsizetype offset) noexcept
{
    return static_cast<std::uint8_t>(d[offset]);
}

/** Null-terminated UTF-8 string inside a fixed-size field. */
QString fixedString(QByteArrayView d, qsizetype offset, qsizetype size)
{
    QByteArrayView field = d.sliced(offset, size);
    const qsizetype nul = field.indexOf('\0');
    if (nul >= 0)
        field = field.first(nul);
    return QString::fromUtf8(field);
}

void writeBe16(QByteArray &buf, qsizetype offset, std::uint16_t value) noexcept
{
    qToBigEndian<quint16>(value, buf.data() + offset);
}

MixEffectState *mixEffect(SwitcherState &state, std::uint8_t index)
{
    // Ignore M/E indices the topology did not announce (as atem-connection does).
    if (index >= state.mixEffectCount)
        return nullptr;
    if (state.mixEffects.size() < state.mixEffectCount)
        state.mixEffects.resize(state.mixEffectCount);
    return &state.mixEffects[index];
}

} // namespace

std::optional<PacketHeader> parseHeader(QByteArrayView datagram) noexcept
{
    if (datagram.size() < kHeaderSize)
        return std::nullopt;
    const std::uint16_t word0 = be16(datagram, 0);
    PacketHeader h;
    h.flags = static_cast<std::uint8_t>(word0 >> 11);
    h.length = static_cast<std::uint16_t>(word0 & 0x07FF);
    if (h.length != datagram.size())
        return std::nullopt;
    h.sessionId = be16(datagram, 2);
    h.ackedPacketId = be16(datagram, 4);
    h.retransmitFromId = be16(datagram, 6);
    h.packetId = be16(datagram, 10);
    return h;
}

QByteArray buildHello()
{
    // Same bytes as the official clients: NewSessionId flag, length 20,
    // client session 0x53AB, "connect" opcode 0x01 at byte 12.
    static constexpr unsigned char kHello[] = {
        0x10, 0x14, 0x53, 0xAB, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3A,
        0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    return {reinterpret_cast<const char *>(kHello), sizeof kHello};
}

QByteArray buildAck(std::uint16_t sessionId, std::uint16_t packetId)
{
    QByteArray buf(kHeaderSize, '\0');
    writeBe16(buf, 0, static_cast<std::uint16_t>((Flag::AckReply << 11) | kHeaderSize));
    writeBe16(buf, 2, sessionId);
    writeBe16(buf, 4, packetId);
    return buf;
}

std::vector<RawCommand> splitCommands(QByteArrayView payload)
{
    std::vector<RawCommand> out;
    qsizetype pos = 0;
    while (payload.size() - pos >= 8) {
        const std::uint16_t length = be16(payload, pos);
        if (length < 8 || pos + length > payload.size())
            break; // malformed: stop rather than guess
        out.push_back({payload.sliced(pos + 4, 4).toByteArray(), payload.sliced(pos + 8, length - 8)});
        pos += length;
    }
    return out;
}

unsigned applyCommand(SwitcherState &state, const RawCommand &cmd)
{
    const QByteArrayView b = cmd.body;
    const QByteArray &n = cmd.name;

    if (n == "_ver" && b.size() >= 4) {
        state.protocolVersion = be32(b, 0);
        return InfoChanged;
    }
    if (n == "_pin" && b.size() >= 40) {
        state.productName = fixedString(b, 0, 40);
        return InfoChanged;
    }
    if (n == "_top" && b.size() >= 1) {
        state.mixEffectCount = u8(b, 0);
        state.mixEffects.resize(state.mixEffectCount);
        return InfoChanged;
    }
    if (n == "InPr" && b.size() >= 36) {
        InputInfo info{fixedString(b, 2, 20), fixedString(b, 22, 4), u8(b, 32)};
        state.inputs[be16(b, 0)] = std::move(info);
        return InputsChanged;
    }
    if ((n == "PrgI" || n == "PrvI") && b.size() >= 4) {
        MixEffectState *me = mixEffect(state, u8(b, 0));
        if (!me)
            return NoChange;
        (n == "PrgI" ? me->program : me->preview) = be16(b, 2);
        return MixEffectChanged;
    }
    if (n == "TrPs" && b.size() >= 2) {
        MixEffectState *me = mixEffect(state, u8(b, 0));
        if (!me)
            return NoChange;
        me->inTransition = u8(b, 1) != 0;
        return MixEffectChanged;
    }
    if (n == "TlSr" && b.size() >= 2) {
        const std::uint16_t count = be16(b, 0);
        if (b.size() < 2 + qsizetype{count} * 3)
            return NoChange;
        std::map<std::uint16_t, SourceTally> tally;
        for (qsizetype i = 0; i < count; ++i) {
            const std::uint8_t flags = u8(b, 4 + i * 3);
            tally[be16(b, 2 + i * 3)] = {(flags & 0x01) != 0, (flags & 0x02) != 0};
        }
        state.tallyBySource = std::move(tally);
        return TallyChanged;
    }
    if (n == "InCm") {
        state.initComplete = true;
        return InitCompleted;
    }
    return NoChange;
}

} // namespace adv::atem
