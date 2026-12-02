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

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("Switchers")
            subtitle: qsTr("Where tally comes from. Stations follow inputs on one or more switchers.")
            Button {
                text: qsTr("Reconnect all")
                enabled: page.core.sources.count > 0
                onClicked: page.core.restartSources()
            }
            Button {
                text: qsTr("Add switcher…")
                highlighted: true
                onClicked: dialog.openFor({})
            }
        }

        Label {
            visible: page.core.sources.count === 0
            text: qsTr("No switchers. Add one to get tally.")
            color: Theme.textMuted
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 10
            model: page.core.sources
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: card
                required property string sourceId
                required property string type
                required property string typeName
                required property string name
                required property bool isEnabled
                required property string host
                required property int meIndex
                required property int simInputs
                required property string status
                required property string detail
                required property int inputCount

                width: ListView.view.width - 14
                implicitHeight: content.implicitHeight + 28
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.border

                RowLayout {
                    id: content
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 14

                    StatusDot {
                        dotColor: Theme.statusColor(card.status)
                        implicitWidth: 14
                        implicitHeight: 14
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        RowLayout {
                            spacing: 8
                            Label {
                                text: card.name
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                                color: Theme.text
                            }
                            Label {
                                text: card.typeName
                                color: Theme.textMuted
                            }
                        }
                        Label {
                            text: {
                                let where = card.type === "atem"
                                    ? (card.host.length > 0 ? qsTr("%1 · M/E %2").arg(card.host).arg(card.meIndex + 1)
                                                            : qsTr("No address set"))
                                    : qsTr("%n simulated input(s)", "", card.simInputs)
                                return where
                            }
                            color: Theme.textMuted
                        }
                        Label {
                            text: Theme.statusLabel(card.status)
                                  + (card.detail.length > 0 ? " · " + card.detail : "")
                                  + (card.status === "connected" ? qsTr(" · %n input(s)", "", card.inputCount) : "")
                            color: card.status === "failed" ? Theme.bad : Theme.text
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                    Switch {
                        checked: card.isEnabled
                        text: card.isEnabled ? qsTr("On") : qsTr("Off")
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
