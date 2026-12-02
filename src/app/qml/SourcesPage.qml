// SPDX-License-Identifier: GPL-3.0-or-later
//
// Switchers: the sources tally comes from. A list on the left; the selected
// switcher's settings on the right.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core

    /** The switcher shown on the right; empty while adding or with none. */
    property string selectedId
    property bool adding
    property bool selectNewest

    function indexOf(id) {
        for (let i = 0; i < core.sources.count; ++i)
            if (core.sources.at(i).sourceId === id)
                return i
        return -1
    }
    function select(id) {
        adding = false
        selectedId = id
        editor.openFor(id.length > 0 ? core.sources.get(id) : {})
    }
    function startAdding() {
        adding = true
        selectedId = ""
        editor.openFor({})
    }
    function save() {
        if (adding)
            selectNewest = true
        editor.save()
    }
    /** Keeps a valid selection as switchers come and go. */
    function syncSelection() {
        if (selectNewest && core.sources.count > 0) {
            selectNewest = false
            select(core.sources.at(core.sources.count - 1).sourceId)
        } else if (!adding && indexOf(selectedId) < 0) {
            select(core.sources.count > 0 ? core.sources.at(0).sourceId : "")
        }
    }

    Connections {
        target: page.core.sources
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
            title: qsTr("Switchers")
            padding: 1

            actions: [
                Button {
                    text: qsTr("Add switcher")
                    onClicked: page.startAdding()
                },
                Button {
                    text: qsTr("Remove…")
                    enabled: page.selectedId.length > 0
                    onClicked: confirmRemove.open()
                }
            ]

            Label {
                anchors.centerIn: parent
                visible: page.core.sources.count === 0 && !page.adding
                text: qsTr("No switchers yet.")
                color: Theme.textMuted
            }

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                model: page.core.sources
                currentIndex: page.core.sources.count >= 0 ? page.indexOf(page.selectedId) : -1
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: ListRow {
                    id: row
                    required property string sourceId
                    required property string typeName
                    required property string name
                    required property bool isEnabled
                    required property string summary
                    required property string status
                    required property string detail
                    required property int inputCount
                    selected: page.selectedId === sourceId
                    onClicked: page.select(sourceId)
                    Accessible.name: name

                    contentItem: RowLayout {
                        spacing: 10
                        StatusDot {
                            dotColor: row.isEnabled ? Theme.statusColor(row.status) : Theme.idle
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
                                text: row.typeName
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

        // ---- Settings of the selected switcher ----
        Panel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            title: page.adding ? qsTr("New switcher")
                 : list.currentItem ? list.currentItem.name : ""
            padding: 0

            actions: [
                Button {
                    text: qsTr("Reconnect all")
                    visible: page.core.sources.count > 0
                    onClicked: page.core.restartSources()
                }
            ]

            Label {
                anchors.centerIn: parent
                visible: !page.adding && page.selectedId.length === 0
                text: qsTr("Add a switcher to get tally.")
                color: Theme.textMuted
            }

            ColumnLayout {
                anchors.fill: parent
                visible: page.adding || page.selectedId.length > 0
                spacing: 0

                // Connection state.
                RowLayout {
                    visible: !page.adding && list.currentItem !== null
                    Layout.fillWidth: true
                    Layout.margins: 16
                    Layout.bottomMargin: 0
                    spacing: 8
                    StatusDot {
                        dotColor: list.currentItem && list.currentItem.isEnabled
                                  ? Theme.statusColor(list.currentItem.status) : Theme.idle
                    }
                    Label {
                        readonly property var r: list.currentItem
                        text: !r ? ""
                            : !r.isEnabled ? qsTr("Not connecting (turned off)")
                            : r.status === "connected" ? qsTr("Connected · %n input(s)", "", r.inputCount)
                            : r.detail.length > 0 ? Theme.statusLabel(r.status) + " · " + r.detail
                            : Theme.statusLabel(r.status)
                        color: r && r.isEnabled && r.status === "failed" ? Theme.bad : Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                ScrollView {
                    id: scroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true

                    SourceEditor {
                        id: editor
                        objectName: "sourceEditor"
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
                        onClicked: page.adding ? page.select(page.core.sources.count > 0
                                                             ? page.core.sources.at(0).sourceId : "")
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
        id: confirmRemove
        anchors.centerIn: parent
        modal: true
        title: qsTr("Remove %1?").arg(list.currentItem ? list.currentItem.name : "")
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Stations lose their bindings to this switcher.")
            color: Theme.text
        }
        onAccepted: page.core.removeSource(page.selectedId)
    }
}
