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
    // Dark follows SeventhSlide's console palette (its src/ui/Style.qml),
    // lifted a step so panels separate from the page, with a brighter blue
    // and softer status colours. Greys stay neutral (equal R, G and B).
    readonly property color window: dark ? "#101010" : "#efefef"      // pageBg #0d0d0d
    readonly property color header: dark ? "#1b1b1b" : "#f8f8f8"      // headerBg
    readonly property color panel: dark ? "#171717" : "#e9e9e9"       // panelBg #141414
    readonly property color surface: dark ? "#0e0e0e" : "#ffffff"     // fieldFace #101010
    readonly property color surfaceAlt: dark ? "#242424" : "#f2f2f2"  // tileBg #232323
    readonly property color border: dark ? "#2a2a2a" : "#c6c6c6"      // border #252525
    readonly property color controlEdge: dark ? "#3a3a3a" : "#a6a6a6" // controlEdge #333333
    readonly property color text: dark ? "#d8d8d8" : "#1e1e1e"        // text #d4d4d4
    readonly property color textMuted: dark ? "#8e8e8e" : "#666666"   // textCaption #8a8a8a
    readonly property color accent: dark ? "#1d5ba3" : "#2563c9"      // accent #004791 (fills)
    readonly property color accentText: "#ffffff"
    /** Focus rings, the current tab, chosen stations: an accent that shows on dark. */
    readonly property color focus: dark ? "#4a92de" : "#2563c9"       // focusEdge #3a8ad8
    readonly property color selection: dark ? "#173a60" : "#d6e4fa"   // liveRow #093e73

    // ---- Status ----
    readonly property color ok: dark ? "#47a866" : "#22a32e"          // runningDot #3f9d5a
    readonly property color warn: dark ? "#d2a93a" : "#c27d0e"        // textWarning #c9a227
    readonly property color bad: dark ? "#d97474" : "#cc1f1f"         // textDanger #c07070
    /** Behind white text: error banner, unread badge. */
    readonly property color badFill: dark ? "#b83636" : "#cc1f1f"     // btnBlankOnBot #a83030
    readonly property color idle: dark ? "#686868" : "#a0a0a0"        // textFaint #666666

    // ---- Tally (same meaning as on the remotes). White text on all of them. ----
    readonly property color program: "#d40f0f"
    readonly property color preview: "#139a1d"
    readonly property color tallyOff: dark ? "#2c2c2c" : "#3a3a3a"
    readonly property color tallyUnknown: dark ? "#363636" : "#8a8a8a"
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
