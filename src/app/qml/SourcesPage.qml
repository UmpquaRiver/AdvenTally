// SPDX-License-Identifier: GPL-3.0-or-later
//
// Switchers: add, edit, enable and remove the sources tally comes from.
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
        title: qsTr("Switchers")
        padding: 0

        actions: [
            Button {
                text: qsTr("Reconnect all")
                visible: page.core.sources.count > 0
                onClicked: page.core.restartSources()
            },
            Button {
                text: qsTr("Add switcher…")
                onClicked: dialog.openFor({})
            }
        ]

        Label {
            anchors.centerIn: parent
            visible: page.core.sources.count === 0
            text: qsTr("No switchers. Add one to get tally.")
            color: Theme.textMuted
        }

        ListView {
            id: list
            anchors.fill: parent
            clip: true
            model: page.core.sources
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: card
                required property int index
                required property string sourceId
                required property string type
                required property string typeName
                required property string name
                required property bool isEnabled
                required property string summary
                required property string status
                required property string detail
                required property int inputCount

                width: ListView.view.width
                implicitHeight: content.implicitHeight + 20

                Rectangle {
                    visible: card.index > 0
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    height: 1
                    color: Theme.border
                }

                RowLayout {
                    id: content
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 12

                    StatusDot {
                        dotColor: card.isEnabled ? Theme.statusColor(card.status) : Theme.idle
                    }
                    Label {
                        text: card.name
                        font.weight: Font.Bold
                        color: Theme.text
                        elide: Text.ElideRight
                        Layout.maximumWidth: 220
                    }
                    Label {
                        text: [card.typeName, card.summary].filter(t => t.length > 0).join(" · ")
                        color: Theme.textMuted
                        elide: Text.ElideRight
                        Layout.maximumWidth: 260
                    }
                    Label {
                        text: !card.isEnabled ? Theme.statusLabel("off")
                            : card.status === "connected" ? qsTr("%n input(s)", "", card.inputCount)
                            : card.detail.length > 0 ? card.detail : Theme.statusLabel(card.status)
                        color: card.isEnabled && card.status === "failed" ? Theme.bad : Theme.textMuted
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Check {
                        text: qsTr("Enabled")
                        checked: card.isEnabled
                        Accessible.name: qsTr("Enable %1").arg(card.name)
                        onToggled: {
                            const r = page.core.sources.get(card.sourceId)
                            r.isEnabled = checked
                            page.core.saveSource(r)
                        }
                    }
                    Button {
                        text: qsTr("Edit…")
                        onClicked: dialog.openFor(page.core.sources.get(card.sourceId))
                    }
                    Button {
                        text: qsTr("Remove…")
                        onClicked: {
                            confirmRemove.sourceId = card.sourceId
                            confirmRemove.sourceName = card.name
                            confirmRemove.open()
                        }
                    }
                }
            }
        }
    }

    SourceDialog {
        id: dialog
        objectName: "sourceDialog"
        core: page.core
        anchors.centerIn: parent
    }

    Dialog {
        id: confirmRemove
        property string sourceId
        property string sourceName
        anchors.centerIn: parent
        modal: true
        title: qsTr("Remove %1?").arg(sourceName)
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Stations lose their bindings to this switcher.")
            color: Theme.text
        }
        onAccepted: page.core.removeSource(sourceId)
    }
}
