// SPDX-License-Identifier: GPL-3.0-or-later
//
// Live: every station's tally at a glance, and a quick message to the
// selected stations (or everyone). The screen to keep open during a show.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core
    property bool active

    /** Selected station numbers (for group messages). */
    property var selected: []

    function isSelected(n) { return selected.indexOf(n) >= 0 }
    function toggle(n) {
        const s = selected.slice()
        const i = s.indexOf(n)
        if (i >= 0) s.splice(i, 1)
        else s.push(n)
        s.sort((a, b) => a - b)
        selected = s
    }
    function selectAll() {
        const s = []
        for (let i = 0; i < core.stations.count; ++i)
            if (core.stations.at(i).commsEnabled)
                s.push(core.stations.at(i).number)
        selected = s
    }
    function send() {
        const text = messageField.text.trim()
        if (text.length === 0)
            return
        core.sendChat(selected, text)
        messageField.clear()
    }

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    Shortcut {
        enabled: page.active
        sequence: "Ctrl+L"
        onActivated: messageField.forceActiveFocus()
    }
    Shortcut {
        enabled: page.active && page.selected.length > 0
        sequence: "Esc"
        onActivated: page.selected = []
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("Live")
            subtitle: page.core.stations.count === 0
                      ? qsTr("No stations yet. Connect a switcher, or add stations on the Stations screen.")
                      : page.selected.length > 0
                        ? qsTr("%n station(s) selected for the next message. Esc clears.", "", page.selected.length)
                        : qsTr("Click stations to message a group.")

            Rectangle {
                visible: page.core.transition
                radius: 4
                color: Theme.program
                implicitWidth: transitionLabel.implicitWidth + 16
                implicitHeight: transitionLabel.implicitHeight + 8
                Label {
                    id: transitionLabel
                    anchors.centerIn: parent
                    text: qsTr("IN TRANSITION")
                    color: "#ffffff"
                    font.weight: Font.Bold
                }
            }
            Button {
                text: qsTr("Select all")
                enabled: page.core.stations.count > 0
                onClicked: page.selectAll()
            }
            Button {
                text: qsTr("Clear")
                enabled: page.selected.length > 0
                onClicked: page.selected = []
            }
        }

        GridView {
            id: grid
            objectName: "stationGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            readonly property int columns: Math.max(1, Math.floor(width / 210))
            cellWidth: Math.floor(width / columns)
            cellHeight: 150
            model: page.core.stations
            keyNavigationEnabled: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: cell
                required property int number
                required property string name
                required property string tally
                required property string color
                required property bool showOnTally
                required property bool commsEnabled
                required property int devices
                required property int audioDevices
                required property int unacked
                width: grid.cellWidth
                height: grid.cellHeight

                StationTile {
                    anchors.fill: parent
                    anchors.margins: 6
                    number: cell.number
                    name: cell.name
                    tally: cell.tally
                    accent: cell.color
                    showOnTally: cell.showOnTally
                    commsEnabled: cell.commsEnabled
                    devices: cell.devices
                    audioDevices: cell.audioDevices
                    unacked: cell.unacked
                    selected: page.isSelected(cell.number)
                    onSelectToggled: page.toggle(cell.number)
                }
            }
        }

        // ---- Quick message ----
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: composer.implicitHeight + 20
            radius: Theme.radius
            color: Theme.surface
            border.color: Theme.border

            RowLayout {
                id: composer
                anchors.fill: parent
                anchors.margins: 10
                spacing: 10
                Label {
                    text: page.selected.length === 0 ? qsTr("To everyone")
                                                     : qsTr("To %1").arg(page.selected.join(", "))
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    Layout.maximumWidth: 220
                }
                TextField {
                    id: messageField
                    objectName: "messageField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("Message to operators (Ctrl+L)")
                    maximumLength: 200
                    onAccepted: page.send()
                    Accessible.name: qsTr("Message")
                }
                Button {
                    text: qsTr("Send")
                    highlighted: true
                    enabled: messageField.text.trim().length > 0
                    onClicked: page.send()
                }
            }
        }
    }
}
