// SPDX-License-Identifier: GPL-3.0-or-later
//
// One station on the Live screen: tally colour, who is watching, unread
// acknowledgements, and a checkbox to include it in a group message.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: tile

    property int number
    property string name
    property string tally: "off"
    property string accent
    property bool showOnTally: true
    property bool commsEnabled: true
    property int devices
    property int audioDevices
    property int unacked
    property bool selected

    signal selectToggled()

    readonly property color fg: Theme.tallyTextColor(tally)

    checkable: false
    padding: 8
    leftPadding: accent.length > 0 ? 16 : 8
    focusPolicy: Qt.StrongFocus
    onClicked: selectToggled()
    Keys.onSpacePressed: selectToggled()
    Accessible.role: Accessible.CheckBox
    Accessible.checked: selected
    Accessible.name: qsTr("Station %1, %2, %3").arg(number).arg(name).arg(Theme.tallyLabel(tally))

    background: Rectangle {
        radius: Theme.radius + 2
        color: Theme.tallyColor(tile.tally)
        opacity: tile.showOnTally ? 1 : 0.55
        border.width: tile.selected || tile.visualFocus ? 3 : 1
        border.color: tile.selected ? Theme.accent : tile.visualFocus ? Theme.accent : Theme.border
        clip: true

        // NO TALLY: diagonal stripes, as on the remotes.
        Item {
            anchors.fill: parent
            visible: tile.tally === "unknown"
            clip: true
            Repeater {
                model: Math.ceil((tile.width + tile.height) / 24)
                Rectangle {
                    required property int index
                    x: index * 24 - tile.height
                    y: -tile.height * 0.2
                    width: 10
                    height: tile.height * 2
                    rotation: 45
                    color: Qt.rgba(0, 0, 0, Theme.dark ? 0.18 : 0.08)
                }
            }
        }
        // Station accent colour.
        Rectangle {
            visible: tile.accent.length > 0
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: tile.selected ? 3 : 1
            width: 6
            radius: 3
            color: tile.accent || "transparent"
        }
    }

    contentItem: ColumnLayout {
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: tile.number
                font.pixelSize: 30
                font.weight: Font.Bold
                color: tile.fg
                Layout.leftMargin: 6
            }
            Item { Layout.fillWidth: true }
            Rectangle {
                visible: tile.unacked > 0
                radius: height / 2
                color: "#ffffff"
                implicitHeight: 22
                implicitWidth: Math.max(22, unackedLabel.implicitWidth + 12)
                ToolTip.visible: unackedHover.hovered
                ToolTip.text: qsTr("%n message(s) not acknowledged yet", "", tile.unacked)
                HoverHandler { id: unackedHover }
                Label {
                    id: unackedLabel
                    anchors.centerIn: parent
                    text: tile.unacked
                    color: Theme.program
                    font.weight: Font.Bold
                }
            }
            CheckBox {
                checked: tile.selected
                focusPolicy: Qt.NoFocus
                onClicked: tile.selectToggled()
                Accessible.name: qsTr("Select station %1").arg(tile.number)
            }
        }
        Label {
            text: tile.name
            font.pixelSize: 16
            font.weight: Font.DemiBold
            color: tile.fg
            elide: Text.ElideRight
            Layout.fillWidth: true
            Layout.leftMargin: 6
        }
        Label {
            text: Theme.tallyLabel(tile.tally) + (tile.showOnTally ? "" : qsTr(" · hidden on remotes"))
            font.pixelSize: 12
            font.weight: Font.DemiBold
            font.letterSpacing: 1
            color: tile.fg
            opacity: 0.85
            Layout.leftMargin: 6
        }
        Item { Layout.fillHeight: true }
        RowLayout {
            Layout.leftMargin: 6
            spacing: 6
            Repeater {
                model: Math.min(tile.devices, 5)
                Rectangle {
                    width: 9
                    height: 9
                    radius: 5
                    color: tile.fg
                    opacity: 0.9
                }
            }
            Label {
                text: tile.devices === 0 ? qsTr("no remote") : tile.devices > 5 ? "+" + (tile.devices - 5) : ""
                visible: text.length > 0
                color: tile.fg
                opacity: 0.75
                font.pixelSize: 12
            }
            Item { Layout.fillWidth: true }
            Label {
                visible: tile.audioDevices > 0
                text: qsTr("AUDIO")
                font.pixelSize: 10
                font.weight: Font.Bold
                color: tile.fg
                padding: 3
                background: Rectangle {
                    radius: 3
                    color: "transparent"
                    border.color: tile.fg
                    opacity: 0.8
                }
            }
            Label {
                visible: !tile.commsEnabled
                text: qsTr("NO COMMS")
                font.pixelSize: 10
                font.weight: Font.Bold
                color: tile.fg
                opacity: 0.7
            }
        }
    }
}
