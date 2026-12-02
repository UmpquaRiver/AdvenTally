// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target: the vMix TCP stream splitter and XML state parser.
#include "adapters/vmix/vmixprotocol.h"
#include "sources/vmixadapter.h"

#include <cstddef>
#include <cstdint>

using namespace adv;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const QByteArrayView bytes(reinterpret_cast<const char *>(data), static_cast<qsizetype>(size));

    vmix::StreamParser parser;
    QList<vmix::Message> messages;
    // Feed in pieces of varying size to exercise reassembly.
    qsizetype pos = 0;
    std::size_t step = 1;
    while (pos < bytes.size()) {
        const qsizetype n = std::min<qsizetype>(static_cast<qsizetype>(step), bytes.size() - pos);
        messages += parser.feed(bytes.sliced(pos, n));
        pos += n;
        step = step * 3 + 1;
    }
    QList<int> tally;
    for (const auto &m : messages)
        if (m.command == QLatin1StringView("TALLY"))
            tally = vmix::parseTally(m.detail);

    if (auto state = vmix::parseXml(bytes)) {
        (void)VmixAdapter::inputsFor(*state);
        (void)VmixAdapter::tallyFor(*state, tally);
    }
    return 0;
}
