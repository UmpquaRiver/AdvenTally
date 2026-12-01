// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Blackmagic ATEM UDP protocol: the subset AdvenTally needs for tally.
// Pure functions, no I/O: everything here is unit-testable with byte fixtures.
//
// Packet = 12-byte header + zero or more commands.
//   u16  flags(5 bits) << 11 | length(11 bits)
//   u16  session id
//   u16  ack'd packet id        (when AckReply)
//   u16  retransmit-from id     (when RetransmitRequest)
//   u16  unknown
//   u16  packet id              (when AckRequest)
// Command = u16 length (incl. 8-byte header), u16 reserved, char[4] name, body.

#include <QByteArray>
#include <QByteArrayView>
#include <QString>

#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace adv::atem {

inline constexpr std::uint16_t kDefaultPort = 9910;
inline constexpr std::uint16_t kMaxPacketId = 1U << 15;
inline constexpr qsizetype kHeaderSize = 12;

namespace Flag {
inline constexpr std::uint8_t AckRequest = 0x01;
inline constexpr std::uint8_t NewSessionId = 0x02;
inline constexpr std::uint8_t IsRetransmit = 0x04;
inline constexpr std::uint8_t RetransmitRequest = 0x08;
inline constexpr std::uint8_t AckReply = 0x10;
} // namespace Flag

struct PacketHeader {
    std::uint8_t flags = 0;
    std::uint16_t length = 0;
    std::uint16_t sessionId = 0;
    std::uint16_t ackedPacketId = 0;
    std::uint16_t retransmitFromId = 0;
    std::uint16_t packetId = 0;
};

/** Parse a datagram header. std::nullopt if too short or length mismatches the datagram. */
[[nodiscard]] std::optional<PacketHeader> parseHeader(QByteArrayView datagram) noexcept;

/** The fixed client "hello" that opens a session. */
[[nodiscard]] QByteArray buildHello();

/** Acknowledge everything up to and including packetId. */
[[nodiscard]] QByteArray buildAck(std::uint16_t sessionId, std::uint16_t packetId);

struct RawCommand {
    QByteArray name;      ///< 4 ASCII characters, e.g. "PrgI"
    QByteArrayView body;  ///< view into the datagram payload
};

/** Split a packet payload into commands. Stops (without throwing) at the first malformed length. */
[[nodiscard]] std::vector<RawCommand> splitCommands(QByteArrayView payload);

struct InputInfo {
    QString longName;
    QString shortName;
    std::uint8_t internalPortType = 0; ///< 0 = External (camera/SDI/HDMI input)
};

struct MixEffectState {
    std::uint16_t program = 0;
    std::uint16_t preview = 0;
    bool inTransition = false;
};

struct SourceTally {
    bool program = false;
    bool preview = false;
};

/** The parts of switcher state AdvenTally cares about. */
struct SwitcherState {
    std::uint32_t protocolVersion = 0;
    QString productName;
    std::uint8_t mixEffectCount = 0;
    std::map<std::uint16_t, InputInfo> inputs;
    std::vector<MixEffectState> mixEffects;
    std::map<std::uint16_t, SourceTally> tallyBySource; ///< from TlSr: the switcher's own computed tally
    bool initComplete = false;
};

/** What a command changed (bit flags). */
enum Change : unsigned {
    NoChange = 0,
    InfoChanged = 1U << 0,
    InputsChanged = 1U << 1,
    MixEffectChanged = 1U << 2,
    TallyChanged = 1U << 3,
    InitCompleted = 1U << 4,
};

/**
 * Apply one command to the state. Unknown commands and malformed bodies are
 * ignored (NoChange); this function never throws and never reads past the body.
 */
unsigned applyCommand(SwitcherState &state, const RawCommand &cmd);

} // namespace adv::atem
