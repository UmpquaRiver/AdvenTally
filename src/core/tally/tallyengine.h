// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "config/appconfig.h"
#include "domain/source.h"
#include "domain/tally.h"

#include <QHash>
#include <QList>

namespace adv {

/** One station as tally displays and the admin see it. */
struct StationView {
    int number = 0;
    QString name; ///< effective name (override, else the bound input's name)
    bool showOnTally = true;
    bool commsEnabled = true;
    TallyState state = TallyState::Unknown;

    friend bool operator==(const StationView &, const StationView &) = default;
};

struct TallyView {
    QList<StationView> stations; ///< all stations, ordered by number
    bool inTransition = false;   ///< any connected source mid-transition

    friend bool operator==(const TallyView &, const TallyView &) = default;
};

/**
 * Station name shown to operators: the override if set, else the long name
 * of the first bound input (live, or last known while the source is
 * offline), else "Camera <number>".
 */
[[nodiscard]] QString effectiveStationName(const Station &station, const AppConfig &config,
                                           const QHash<QString, SourceState> &sources);

/** Pure function: configuration + live source states -> what every station shows. */
[[nodiscard]] TallyView computeTally(const AppConfig &config, const QHash<QString, SourceState> &sources);

} // namespace adv
