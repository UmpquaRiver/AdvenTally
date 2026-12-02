// SPDX-License-Identifier: GPL-3.0-or-later
//
// Colours and sizes shared by every screen: a plain, flat look with grey
// panels and solid tally colours. Light and dark follow the system unless
// the admin picks one in Settings.
pragma Singleton
import QtQuick

QtObject {
    id: theme

    /** "system", "light" or "dark" (Settings). */
    property string mode: "system"
    readonly property bool dark: mode === "dark"
                                 || (mode === "system" && Application.styleHints.colorScheme === Qt.ColorScheme.Dark)

    // ---- Surfaces and text ----
    readonly property color window: dark ? "#1d1e21" : "#efefef"
    readonly property color header: dark ? "#26282c" : "#f8f8f8"
    readonly property color panel: dark ? "#232528" : "#e9e9e9"
    readonly property color surface: dark ? "#2c2e33" : "#ffffff"
    readonly property color surfaceAlt: dark ? "#34373d" : "#f2f2f2"
    readonly property color border: dark ? "#3d4046" : "#c6c6c6"
    readonly property color text: dark ? "#e6e6e6" : "#1e1e1e"
    readonly property color textMuted: dark ? "#9b9ea4" : "#666666"
    readonly property color accent: dark ? "#5b9bff" : "#2563c9"
    readonly property color accentText: "#ffffff"
    readonly property color selection: dark ? "#2a4673" : "#d6e4fa"

    // ---- Status ----
    readonly property color ok: dark ? "#3fc35e" : "#22a32e"
    readonly property color warn: dark ? "#e3a835" : "#c27d0e"
    readonly property color bad: dark ? "#ff6262" : "#cc1f1f"
    readonly property color idle: dark ? "#6e7178" : "#a0a0a0"

    // ---- Tally (same meaning as on the remotes). White text on all of them. ----
    readonly property color program: "#d40f0f"
    readonly property color preview: "#139a1d"
    readonly property color tallyOff: dark ? "#45484f" : "#3a3a3a"
    readonly property color tallyUnknown: dark ? "#55585f" : "#8a8a8a"
    readonly property color tallyText: "#ffffff"

    /** Accent colours a station can have (admin only). */
    readonly property var stationColors: ["#e53935", "#fb8c00", "#fdd835", "#43a047", "#00acc1", "#1e88e5",
                                          "#8e24aa", "#d81b60", "#6d4c41", "#757575"]

    function tallyColor(state) {
        switch (state) {
        case "program": return program
        case "preview": return preview
        case "unknown": return tallyUnknown
        default: return tallyOff
        }
    }
    function tallyTextColor(state) {
        return tallyText
    }
    function tallyLabel(state) {
        switch (state) {
        case "program": return qsTr("LIVE")
        case "preview": return qsTr("PREVIEW")
        case "unknown": return qsTr("NO TALLY")
        default: return qsTr("OFF")
        }
    }
    function statusColor(status) {
        switch (status) {
        case "connected": return ok
        case "connecting": return warn
        case "failed": return bad
        default: return idle
        }
    }
    function statusLabel(status) {
        switch (status) {
        case "connected": return qsTr("Connected")
        case "connecting": return qsTr("Connecting…")
        case "failed": return qsTr("Failed")
        default: return qsTr("Off")
        }
    }

    // ---- Sizes ----
    readonly property int radius: 4
    readonly property int gap: 10
    readonly property int pad: 12
    readonly property int fontSmall: 12
}
