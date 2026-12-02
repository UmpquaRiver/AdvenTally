// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "domain/source.h"
#include "domain/station.h"

#include <QHash>
#include <QJsonObject>
#include <QList>

#include <optional>

namespace adv {

inline constexpr int kConfigSchemaVersion = 2;
inline constexpr quint16 kDefaultWebPort = 8080;

/** Everything AdvenTally persists in config.json (chat lives elsewhere). */
struct AppConfig {
    int schemaVersion = kConfigSchemaVersion;
    quint16 webPort = kDefaultWebPort;
    QList<SourceConfig> sources;
    QList<Station> stations;
    /**
     * Inputs each source reported last time it was connected, so stations
     * keep sensible names (and can be bound) while a switcher is offline.
     */
    QHash<QString, QList<SourceInput>> lastKnownInputs;

    [[nodiscard]] const Station *stationByNumber(int number) const;
    [[nodiscard]] Station *stationByNumber(int number);
    [[nodiscard]] const SourceConfig *sourceById(const QString &id) const;

    friend bool operator==(const AppConfig &, const AppConfig &) = default;
};

/** Is this JSON a v1 (pre-2.0) config.json? */
[[nodiscard]] bool isV1Config(const QJsonObject &json);

/**
 * v1 -> v2. The ATEM IP becomes source "atem-1" (disabled when empty), and
 * each camera becomes a station with number = input, bound to that ATEM
 * input. enabled/operated map to showOnTally/commsEnabled. Station names are
 * left empty so they keep following the switcher, as in v1; the v1 names
 * seed lastKnownInputs for when the switcher is offline.
 */
[[nodiscard]] AppConfig migrateV1(const QJsonObject &v1);

/** Parse a v2 config. Unknown keys are ignored; invalid entries are dropped. */
[[nodiscard]] std::optional<AppConfig> configFromJson(const QJsonObject &json, QString *error = nullptr);
[[nodiscard]] QJsonObject configToJson(const AppConfig &config);

/** "#RRGGBB" -> "#rrggbb"; anything else -> empty (default colour). */
[[nodiscard]] QString normalizeColor(const QString &color);

/** A fresh config: one disabled ATEM source, no stations. */
[[nodiscard]] AppConfig defaultConfig();

/** The id migration gives the v1 ATEM. */
inline constexpr QLatin1StringView kV1AtemSourceId{"atem-1"};

} // namespace adv
