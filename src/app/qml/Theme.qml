// SPDX-License-Identifier: GPL-3.0-or-later
//
// Colours and sizes shared by every screen. Light and dark follow the
// system unless the admin picks one in Settings.
pragma Singleton
import QtQuick

QtObject {
    id: theme

    /** "system", "light" or "dark" (Settings). */
    property string mode: "system"
    readonly property bool dark: mode === "dark"
                                 || (mode === "system" && Application.styleHints.colorScheme === Qt.ColorScheme.Dark)

    // ---- Surfaces and text ----
    readonly property color window: dark ? "#15171c" : "#f3f4f6"
    readonly property color sidebar: dark ? "#1b1e24" : "#e9ebef"
    readonly property color surface: dark ? "#20242b" : "#ffffff"
    readonly property color surfaceAlt: dark ? "#292e37" : "#f0f2f5"
    readonly property color border: dark ? "#353b46" : "#d6dae1"
    readonly property color text: dark ? "#e9ebef" : "#1a1d23"
    readonly property color textMuted: dark ? "#98a0ad" : "#5d6573"
    readonly property color accent: dark ? "#5b9bff" : "#1f63d6"
    readonly property color accentText: "#ffffff"
    readonly property color selection: dark ? "#2b4e86" : "#d4e3fc"

    // ---- Status ----
    readonly property color ok: dark ? "#3fbf6a" : "#1e8e46"
    readonly property color warn: dark ? "#e0a93b" : "#b7791f"
    readonly property color bad: dark ? "#ff6b6b" : "#c62828"
    readonly property color idle: dark ? "#6b7280" : "#9aa1ac"

    // ---- Tally (same meaning as on the remotes) ----
    readonly property color program: "#d71a1a"
    readonly property color preview: "#16a03c"
    readonly property color tallyOff: dark ? "#2a2f38" : "#dde1e7"
    readonly property color tallyUnknown: dark ? "#3a3f48" : "#c4c9d1"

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
        return state === "program" || state === "preview" ? "#ffffff" : text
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
    readonly property int radius: 8
    readonly property int gap: 12
    readonly property int pad: 20
}
