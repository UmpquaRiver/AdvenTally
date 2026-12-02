// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target: ATEM packet headers, command splitting and every
// command handler, then the tally AdvenTally derives from the state.
#include "adapters/atem/atemprotocol.h"
#include "sources/atemadapter.h"

#include <cstddef>
#include <cstdint>

using namespace adv;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const QByteArrayView bytes(reinterpret_cast<const char *>(data), static_cast<qsizetype>(size));
    (void)atem::parseHeader(bytes);

    // Treat the input both as a whole datagram and as a bare payload.
    atem::SwitcherState state;
    const QByteArrayView payloads[] = {bytes, bytes.size() > 12 ? bytes.sliced(12) : QByteArrayView()};
    for (const auto payload : payloads)
        for (const auto &cmd : atem::splitCommands(payload))
            (void)atem::applyCommand(state, cmd);

    (void)AtemAdapter::bindableInputs(state);
    for (int me = 0; me < 5; ++me)
        (void)AtemAdapter::tallyFor(state, me);
    return 0;
}
