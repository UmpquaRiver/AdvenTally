// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QUuid>

namespace adv {

/** Which input of which source a station follows. */
struct Binding {
    QString sourceId; ///< SourceConfig::id
    QString inputKey; ///< adapter-specific input id, e.g. "3" for ATEM input 3

    friend bool operator==(const Binding &, const Binding &) = default;
};

/**
 * One operating position (a camera and its operator). The identity is the
 * station, not the switcher input: a station can follow inputs on several
 * switchers, and re-patching a switcher does not change who is who.
 */
struct Station {
    QUuid id;
    /** Stable 1..99 number. v1 web remotes see it as the camera "input". */
    int number = 0;
    /** Operator-chosen name. Empty: follow the first bound input's name. */
    QString name;
    bool showOnTally = true;  ///< v1 "enabled"
    bool commsEnabled = true; ///< v1 "operated": may send, receive and ack messages
    /** Admin-only accent colour, "#rrggbb"; empty for the default. */
    QString color;
    QList<Binding> bindings;

    friend bool operator==(const Station &, const Station &) = default;
};

inline constexpr int kMinStationNumber = 1;
inline constexpr int kMaxStationNumber = 99;

} // namespace adv
