// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QVariantMap>

namespace adv {

/** A configured switcher (or other tally source). */
struct SourceConfig {
    QString id;      ///< stable, e.g. "atem-1"
    QString type;    ///< "atem" | "sim"
    QString name;    ///< shown in the admin UI
    bool enabled = true;
    /** Adapter parameters. ATEM: host, port, meIndex. */
    QVariantMap params;

    friend bool operator==(const SourceConfig &, const SourceConfig &) = default;
};

enum class SourceStatus {
    Disabled,   ///< not configured to run (no host, or switched off)
    Connecting, ///< trying to reach it, or lost it and retrying
    Connected,
    Failed,     ///< adapter unresponsive or misconfigured
};

/** An input the source reports (camera, HDMI port, OBS scene, ...). */
struct SourceInput {
    QString key;       ///< identity within the source
    QString longName;
    QString shortName;

    friend bool operator==(const SourceInput &, const SourceInput &) = default;
};

/** Full on-air snapshot from one source. Adapters never send deltas. */
struct SourceTally {
    struct Flags {
        bool program = false; ///< on air, including mid-transition
        bool preview = false;
        friend bool operator==(const Flags &, const Flags &) = default;
    };
    QHash<QString, Flags> byInput; ///< inputs not listed are off
    bool inTransition = false;

    friend bool operator==(const SourceTally &, const SourceTally &) = default;
};

/** What the core currently knows about one source. */
struct SourceState {
    SourceConfig config;
    SourceStatus status = SourceStatus::Disabled;
    QString detail;    ///< error text or model name
    QList<SourceInput> inputs;
    SourceTally tally; ///< meaningful only while Connected
};

[[nodiscard]] inline QString statusName(SourceStatus s)
{
    switch (s) {
    case SourceStatus::Disabled: return QStringLiteral("disabled");
    case SourceStatus::Connecting: return QStringLiteral("connecting");
    case SourceStatus::Connected: return QStringLiteral("connected");
    case SourceStatus::Failed: return QStringLiteral("failed");
    }
    return QStringLiteral("failed");
}

} // namespace adv

Q_DECLARE_METATYPE(adv::SourceStatus)
Q_DECLARE_METATYPE(adv::SourceInput)
Q_DECLARE_METATYPE(adv::SourceTally)
