// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target: every TSL decoder, on arbitrary bytes.
#include "adapters/tsl/tslprotocol.h"
#include "sources/tsladapter.h"

#include <cstddef>
#include <cstdint>

using namespace adv;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const QByteArrayView bytes(reinterpret_cast<const char *>(data), static_cast<qsizetype>(size));
    const TslAdapter::Mapping mappings[] = {{3, 1, 2, QStringLiteral("any")}, {5, 1, 2, QStringLiteral("left")}};
    auto check = [&mappings](const QList<tsl::DisplayUpdate> &updates) {
        for (const auto &u : updates)
            for (const auto &m : mappings)
                (void)TslAdapter::flagsFor(u, m);
    };

    check(tsl::parseV31Datagram(bytes));
    if (auto v5 = tsl::parseV50Packet(bytes))
        check(*v5);

    // Streams, fed in two uneven pieces.
    const qsizetype cut = bytes.isEmpty() ? 0 : static_cast<qsizetype>(data[0]) % (bytes.size() + 1);
    tsl::V31StreamDecoder s31;
    check(s31.feed(bytes.first(cut)));
    check(s31.feed(bytes.sliced(cut)));
    tsl::V50StreamDecoder s50;
    check(s50.feed(bytes.first(cut)));
    check(s50.feed(bytes.sliced(cut)));
    return 0;
}
