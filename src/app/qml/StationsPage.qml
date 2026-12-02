// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stations: the operating positions remotes show. A list on the left; the
// selected station's settings on the right (number, name, colour, flags and
// the switcher inputs it follows).
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core

    /** The station shown on the right; empty while adding or with none. */
    property string selectedId
    property bool adding
    /** After adding: select the station with this number once it appears. */
    property int pendingNumber: 0

    function indexOf(uid) {
        for (let i = 0; i < core.stations.count; ++i)
            if (core.stations.at(i).uid === uid)
                return i
        return -1
    }
    function select(uid) {
        adding = false
        selectedId = uid
        editor.openFor(uid.length > 0 ? core.stations.get(uid) : {})
    }
    function startAdding() {
        adding = true
        selectedId = ""
        editor.openFor({})
    }
    function save() {
        if (adding)
            pendingNumber = editor.number
        editor.save()
    }
    /** Keeps a valid selection as stations come and go. */
    function syncSelection() {
        if (pendingNumber > 0) {
            for (let i = 0; i < core.stations.count; ++i) {
                if (core.stations.at(i).number === pendingNumber) {
                    pendingNumber = 0
                    select(core.stations.at(i).uid)
                    return
                }
            }
        }
        if (!adding && indexOf(selectedId) < 0)
            select(core.stations.count > 0 ? core.stations.at(0).uid : "")
    }

    Connections {
        target: page.core.stations
        function onCountChanged() { page.syncSelection() }
    }
    Component.onCompleted: syncSelection()

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    RowLayout {
        anchors.fill: parent
        spacing: Theme.pad

        // ---- List ----
        Panel {
            Layout.preferredWidth: 300
            Layout.fillHeight: true
            title: qsTr("Stations")
            padding: 1

            actions: [
                Button {
                    text: qsTr("Add station")
                    enabled: page.core.stations.count < 99
                    onClicked: page.startAdding()
                },
                Button {
                    text: qsTr("Delete…")
                    enabled: page.selectedId.length > 0
                    onClicked: confirmDelete.open()
                }
            ]

            Label {
                anchors.centerIn: parent
                visible: page.core.stations.count === 0 && !page.adding
                width: parent.width - 40
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("No stations yet. They are created from the first switcher that connects.")
                color: Theme.textMuted
            }

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                model: page.core.stations
                currentIndex: page.core.stations.count >= 0 ? page.indexOf(page.selectedId) : -1
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: ListRow {
                    id: row
                    required property string uid
                    required property int number
                    required property string name
                    required property string color
                    required property string tally
                    required property bool showOnTally
                    required property string bindingText
                    selected: page.selectedId === uid
                    onClicked: page.select(uid)
                    Accessible.name: qsTr("Station %1, %2").arg(number).arg(name)

                    contentItem: RowLayout {
                        spacing: 10
                        // Number in its tally colour, with the station colour underneath.
                        Rectangle {
                            implicitWidth: 30
                            implicitHeight: 26
                            radius: Theme.radius
                            color: Theme.tallyColor(row.tally)
                            opacity: row.showOnTally ? 1 : 0.45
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
                                height: 3
                                color: row.color || "transparent"
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                text: row.name
                                font.weight: Font.Bold
                                color: Theme.text
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Label {
                                text: row.bindingText
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }

        // ---- Settings of the selected station ----
        Panel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            title: page.adding ? qsTr("New station")
                 : list.currentItem ? list.currentItem.number + " · " + list.currentItem.name : ""
            padding: 0

            Label {
                anchors.centerIn: parent
                visible: !page.adding && page.selectedId.length === 0
                text: qsTr("Add a station, or connect a switcher.")
                color: Theme.textMuted
            }

            ColumnLayout {
                anchors.fill: parent
                visible: page.adding || page.selectedId.length > 0
                spacing: 0

                ScrollView {
                    id: scroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true

                    StationEditor {
                        id: editor
                        objectName: "stationEditor"
                        core: page.core
                        x: 16
                        y: 16
                        width: Math.min(620, scroller.availableWidth - 32)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.border
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 10
                    spacing: 8
                    Item { Layout.fillWidth: true }
                    Button {
                        text: page.adding ? qsTr("Cancel") : qsTr("Revert")
                        enabled: page.adding || editor.dirty
                        onClicked: page.adding ? page.select(page.core.stations.count > 0
                                                             ? page.core.stations.at(0).uid : "")
                                               : editor.revert()
                    }
                    Button {
                        objectName: "saveButton"
                        text: page.adding ? qsTr("Add") : qsTr("Save")
                        highlighted: true
                        enabled: editor.canSave
                        onClicked: page.save()
                    }
                }
            }
        }
    }

    Dialog {
        id: confirmDelete
        anchors.centerIn: parent
        modal: true
        title: qsTr("Delete station %1?").arg(list.currentItem ? list.currentItem.number + " · " + list.currentItem.name : "")
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Remotes showing this station switch to all cameras.")
            color: Theme.text
        }
        onAccepted: page.core.removeStation(page.selectedId)
    }
}
