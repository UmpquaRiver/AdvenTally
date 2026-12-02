// SPDX-License-Identifier: GPL-3.0-or-later
//
// One station on the Live screen: a block in its tally colour. Click it to
// include it in the next message. Details (remotes, flags) are in the
// tooltip so the tile itself stays plain.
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

    readonly property string details: {
        const lines = [qsTr("%n remote(s) watching", "", devices)]
        if (audioDevices > 0)
            lines.push(qsTr("%n with audio", "", audioDevices))
        if (!showOnTally)
            lines.push(qsTr("Hidden on remotes"))
        if (!commsEnabled)
            lines.push(qsTr("Messages off"))
        if (unacked > 0)
            lines.push(qsTr("%n message(s) not acknowledged", "", unacked))
        return lines.join("\n")
    }

    padding: 10
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    onClicked: if (commsEnabled) selectToggled()
    Keys.onSpacePressed: if (commsEnabled) selectToggled()
    Accessible.role: Accessible.CheckBox
    Accessible.checked: selected
    Accessible.name: qsTr("Station %1, %2, %3").arg(number).arg(name).arg(Theme.tallyLabel(tally))
    Accessible.description: details

    ToolTip.visible: hovered
    ToolTip.delay: 600
    ToolTip.text: details

    background: Item {
        // Selection ring, outside the coloured block.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: Theme.radius + 3
            color: "transparent"
            border.width: 2
            border.color: Theme.accent
            visible: tile.selected || tile.visualFocus
            opacity: tile.selected ? 1 : 0.6
        }
        Rectangle {
            id: block
            anchors.fill: parent
            radius: Theme.radius
            color: Theme.tallyColor(tile.tally)
            opacity: tile.showOnTally ? 1 : 0.45
            clip: true

            // NO TALLY: diagonal stripes, as on the remotes.
            Item {
                anchors.fill: parent
                visible: tile.tally === "unknown"
                Repeater {
                    model: Math.ceil((tile.width + tile.height) / 20)
                    Rectangle {
                        required property int index
                        x: index * 20 - tile.height
                        y: -tile.height * 0.2
                        width: 8
                        height: tile.height * 2
                        rotation: 45
                        color: Qt.rgba(1, 1, 1, 0.08)
                    }
                }
            }
            // Station accent colour.
            Rectangle {
                visible: tile.accent.length > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 4
                color: tile.accent || "transparent"
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 1
        opacity: tile.showOnTally ? 1 : 0.8
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Label {
                text: tile.number + " · " + tile.name
                font.weight: Font.Bold
                color: Theme.tallyText
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Rectangle {
                visible: tile.unacked > 0
                radius: height / 2
                color: "#ffffff"
                implicitHeight: 18
                implicitWidth: Math.max(18, unackedLabel.implicitWidth + 10)
                Label {
                    id: unackedLabel
                    anchors.centerIn: parent
                    text: tile.unacked
                    color: Theme.program
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.Bold
                }
            }
        }
        Label {
            text: Theme.tallyLabel(tile.tally)
            color: Theme.tallyText
            font.pixelSize: Theme.fontSmall
        }
        Item { Layout.fillHeight: true }
        // One dot per remote watching this station.
        Row {
            spacing: 4
            Repeater {
                model: Math.min(tile.devices, 8)
                Rectangle {
                    width: 7
                    height: 7
                    radius: 4
                    color: Theme.tallyText
                    opacity: 0.85
                }
            }
        }
    }
}
