// SPDX-License-Identifier: GPL-3.0-or-later
//
// What AdvenTally keeps of OBS's state (scenes, what is in them, program and
// preview) and how that becomes tally. No I/O here.
#pragma once

#include "domain/source.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace adv::obs {

struct SceneItem {
    int id = 0;
    QString sourceName;
    bool enabled = true;
    bool isScene = false; ///< a nested scene
    bool isGroup = false;
    friend bool operator==(const SceneItem &, const SceneItem &) = default;
};

struct Model {
    QStringList scenes;                      ///< in the order OBS lists them
    QHash<QString, QList<SceneItem>> items;  ///< by scene or group name
    QString program;
    QString preview;   ///< empty unless studio mode is on
    QString fadingOut; ///< previous program scene while a transition runs
    bool transitioning = false;
};

/** "scene:<name>" for every scene, then "source:<name>" for every source. */
[[nodiscard]] QList<SourceInput> inputsFor(const Model &model);
[[nodiscard]] SourceTally tallyFor(const Model &model);

/** The obs-websocket v5 authentication string. */
[[nodiscard]] QString authResponse(const QString &password, const QString &salt, const QString &challenge);

inline constexpr quint16 kDefaultPort = 4455;

} // namespace adv::obs
