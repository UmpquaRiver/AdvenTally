// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLatin1StringView>
#include <QStringView>

#include <cstdint>
#include <optional>
#include <span>

namespace adv {

/**
 * Tally state of one station, as shown on tally displays.
 *
 * Unknown is deliberately distinct from Off: when we cannot see the switcher
 * we must never claim a camera is safe to move.
 */
enum class TallyState : std::uint8_t {
    Off,
    Preview,
    Program,
    Unknown,
};

/** What one switcher binding currently reports for a station. */
struct BindingTally {
    bool sourceConnected = false; ///< the switcher behind this binding is connected
    bool program = false;         ///< bound input is on air (incl. mid-transition)
    bool preview = false;         ///< bound input is on preview
};

/**
 * Combine every binding of a station into one state.
 *
 *  - No bindings                         -> Off (station follows nothing)
 *  - Any connected binding on program    -> Program
 *  - Else any connected binding preview  -> Preview
 *  - Else every binding disconnected     -> Unknown
 *  - Else                                -> Off
 *
 * Program wins over preview so a camera live on any switcher shows red.
 */
[[nodiscard]] TallyState resolveStationTally(std::span<const BindingTally> bindings) noexcept;

/** Wire name used by the web-remote protocol ("off", "preview", "program", "unknown"). */
[[nodiscard]] QLatin1StringView toWireName(TallyState state) noexcept;

/** Inverse of toWireName(); std::nullopt for anything unrecognised. */
[[nodiscard]] std::optional<TallyState> tallyStateFromWireName(QStringView name) noexcept;

} // namespace adv
