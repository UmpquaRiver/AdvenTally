// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stations: the operating positions remotes show. Each has a number, a name
// (or follows its switcher input), a colour, and bindings to switcher inputs.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    Panel {
        anchors.fill: parent
        title: qsTr("Stations")
        padding: 0

        actions: [
            Button {
                text: qsTr("Add station…")
                enabled: page.core.stations.count < 99
                onClicked: dialog.openFor({})
            }
        ]

        Label {
            anchors.centerIn: parent
            visible: page.core.stations.count === 0
            width: parent.width - 40
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("No stations yet. They are created from the first switcher that connects, or add them here.")
            color: Theme.textMuted
        }

        ListView {
            id: list
            anchors.fill: parent
            clip: true
            model: page.core.stations
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: row
                required property int index
                required property string uid
                required property int number
                required property string name
                required property string customName
                required property string color
                required property string tally
                required property bool showOnTally
                required property bool commsEnabled
                required property string bindingText

                width: ListView.view.width
                implicitHeight: 48

                Rectangle {
                    visible: row.index > 0
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    height: 1
                    color: Theme.border
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 12
                    spacing: 12

                    // Number in its tally colour, with the station colour underneath.
                    Rectangle {
                        implicitWidth: 36
                        implicitHeight: 30
                        radius: Theme.radius
                        color: Theme.tallyColor(row.tally)
                        clip: true
                        Label {
                            anchors.centerIn: parent
                            text: row.number
                            font.weight: Font.Bold
                            color: Theme.tallyText
                        }
                        Rectangle {
                            visible: row.color.length > 0
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 4
                            color: row.color || "transparent"
                        }
                    }
                    Label {
                        text: row.name
                        font.weight: Font.Bold
                        color: Theme.text
                        elide: Text.ElideRight
                        Layout.maximumWidth: 220
                    }
                    Label {
                        text: row.bindingText
                        color: Theme.textMuted
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Check {
                        text: qsTr("Tally")
                        checked: row.showOnTally
                        Accessible.name: qsTr("Show station %1 on remotes").arg(row.number)
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Show this station on the remotes")
                        onToggled: page.core.setStationFlags(row.number, checked, row.commsEnabled)
                    }
                    Check {
                        text: qsTr("Comms")
                        checked: row.commsEnabled
                        Accessible.name: qsTr("Messages for station %1").arg(row.number)
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("This station can send and receive messages")
                        onToggled: page.core.setStationFlags(row.number, row.showOnTally, checked)
                    }
                    Button {
                        text: qsTr("Edit…")
                        onClicked: dialog.openFor(page.core.stations.get(row.uid))
                    }
                    Button {
                        text: qsTr("Delete…")
                        onClicked: {
                            confirmDelete.uid = row.uid
                            confirmDelete.label = row.number + " · " + row.name
                            confirmDelete.open()
                        }
                    }
                }
            }
        }
    }

    StationDialog {
        id: dialog
        objectName: "stationDialog"
        core: page.core
        anchors.centerIn: parent
    }

    Dialog {
        id: confirmDelete
        property string uid
        property string label
        anchors.centerIn: parent
        modal: true
        title: qsTr("Delete station %1?").arg(label)
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Remotes showing this station switch to all cameras.")
            color: Theme.text
        }
        onAccepted: page.core.removeStation(uid)
    }
}
