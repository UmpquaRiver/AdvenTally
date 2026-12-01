// SPDX-License-Identifier: GPL-3.0-or-later
#include "domain/tally.h"

#include <algorithm>

namespace adv {

TallyState resolveStationTally(std::span<const BindingTally> bindings) noexcept
{
    if (bindings.empty())
        return TallyState::Off;

    const auto connected = [](const BindingTally &b) { return b.sourceConnected; };

    if (std::ranges::any_of(bindings, [&](const BindingTally &b) { return connected(b) && b.program; }))
        return TallyState::Program;
    if (std::ranges::any_of(bindings, [&](const BindingTally &b) { return connected(b) && b.preview; }))
        return TallyState::Preview;
    if (std::ranges::none_of(bindings, connected))
        return TallyState::Unknown;
    return TallyState::Off;
}

QLatin1StringView toWireName(TallyState state) noexcept
{
    using namespace Qt::StringLiterals;
    switch (state) {
    case TallyState::Off:
        return "off"_L1;
    case TallyState::Preview:
        return "preview"_L1;
    case TallyState::Program:
        return "program"_L1;
    case TallyState::Unknown:
        return "unknown"_L1;
    }
    return "unknown"_L1;
}

std::optional<TallyState> tallyStateFromWireName(QStringView name) noexcept
{
    for (auto s : {TallyState::Off, TallyState::Preview, TallyState::Program, TallyState::Unknown}) {
        if (name == toWireName(s))
            return s;
    }
    return std::nullopt;
}

} // namespace adv
