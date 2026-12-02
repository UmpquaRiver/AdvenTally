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

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("Stations")
            subtitle: qsTr("Remotes pick a station by number. Hidden stations are left off the remotes' tally; stations without comms cannot send or receive messages.")
            Button {
                text: qsTr("Add station…")
                highlighted: true
                enabled: page.core.stations.count < 99
                onClicked: dialog.openFor({})
            }
        }

        Label {
            visible: page.core.stations.count === 0
            text: qsTr("No stations yet. They are created automatically from the first switcher that connects, or add them here.")
            color: Theme.textMuted
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: page.core.stations
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: row
                required property string uid
                required property int number
                required property string name
                required property string customName
                required property string color
                required property string tally
                required property bool showOnTally
                required property bool commsEnabled
                required property string bindingText

                width: ListView.view.width - 14
                implicitHeight: 58

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radius
                    color: Theme.surface
                    border.color: Theme.border
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 12

                    Rectangle {
                        implicitWidth: 6
                        implicitHeight: 34
                        radius: 3
                        color: row.color.length > 0 ? row.color : "transparent"
                        border.color: row.color.length > 0 ? "transparent" : Theme.border
                    }
                    Rectangle {
                        implicitWidth: 40
                        implicitHeight: 34
                        radius: 6
                        color: Theme.tallyColor(row.tally)
                        Label {
                            anchors.centerIn: parent
                            text: row.number
                            font.pixelSize: 17
                            font.weight: Font.Bold
                            color: Theme.tallyTextColor(row.tally)
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            text: row.name + (row.customName.length === 0 ? qsTr("  (from switcher)") : "")
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: Theme.text
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            text: row.bindingText
                            color: Theme.textMuted
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    Switch {
                        text: qsTr("Tally")
                        checked: row.showOnTally
                        Accessible.name: qsTr("Show station %1 on remotes").arg(row.number)
                        onToggled: page.core.setStationFlags(row.number, checked, row.commsEnabled)
                    }
                    Switch {
                        text: qsTr("Comms")
                        checked: row.commsEnabled
                        Accessible.name: qsTr("Messages for station %1").arg(row.number)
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
