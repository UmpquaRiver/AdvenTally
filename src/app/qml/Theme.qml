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
    // Dark matches SeventhSlide's console palette (its src/ui/Style.qml), so
    // the two apps look alike side by side.
    readonly property color window: dark ? "#0d0d0d" : "#efefef"      // pageBg
    readonly property color header: dark ? "#1b1b1b" : "#f8f8f8"      // headerBg
    readonly property color panel: dark ? "#141414" : "#e9e9e9"       // panelBg
    readonly property color surface: dark ? "#101010" : "#ffffff"     // fieldFace
    readonly property color surfaceAlt: dark ? "#232323" : "#f2f2f2"  // tileBg
    readonly property color border: dark ? "#252525" : "#c6c6c6"      // border
    readonly property color controlEdge: dark ? "#333333" : "#a6a6a6" // controlEdge
    readonly property color text: dark ? "#d4d4d4" : "#1e1e1e"        // text
    readonly property color textMuted: dark ? "#8a8a8a" : "#666666"   // textCaption
    readonly property color accent: dark ? "#004791" : "#2563c9"      // accent (fills)
    readonly property color accentText: "#ffffff"
    /** Focus rings, the current tab, chosen stations: an accent that shows on dark. */
    readonly property color focus: dark ? "#3a8ad8" : "#2563c9"       // focusEdge
    readonly property color selection: dark ? "#093e73" : "#d6e4fa"   // liveRow

    // ---- Status ----
    readonly property color ok: dark ? "#3f9d5a" : "#22a32e"          // runningDot
    readonly property color warn: dark ? "#c9a227" : "#c27d0e"        // textWarning
    readonly property color bad: dark ? "#c07070" : "#cc1f1f"         // textDanger
    /** Behind white text: error banner, unread badge. */
    readonly property color badFill: dark ? "#a83030" : "#cc1f1f"     // btnBlankOnBot
    readonly property color idle: dark ? "#666666" : "#a0a0a0"        // textFaint

    // ---- Tally (same meaning as on the remotes). White text on all of them. ----
    readonly property color program: "#d40f0f"
    readonly property color preview: "#139a1d"
    readonly property color tallyOff: dark ? "#2a2a2a" : "#3a3a3a"
    readonly property color tallyUnknown: dark ? "#333333" : "#8a8a8a"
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
