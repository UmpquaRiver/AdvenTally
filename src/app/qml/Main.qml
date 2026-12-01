// SPDX-License-Identifier: GPL-3.0-or-later
//
// Phase 1 debug console: a plain window over the core so it can be driven
// by hand. Phase 2 replaces it with the real admin (Live / Comms / Sources /
// Stations / Devices).
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root

    required property string appVersion
    required property CoreHost core

    readonly property var stateColor: ({ program: "#d40000", preview: "#119a11", off: "#2b2b2b", unknown: "#5a5a5a" })
    readonly property var stateLabel: ({ program: qsTr("LIVE"), preview: qsTr("STANDBY"), off: qsTr("OFF"), unknown: qsTr("NO TALLY") })

    width: 1100
    height: 720
    minimumWidth: 720
    minimumHeight: 480
    visible: true
    title: qsTr("AdvenTally")

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            Label {
                text: qsTr("AdvenTally")
                font.bold: true
                font.pixelSize: 18
            }
            Label {
                text: qsTr("debug console")
                opacity: 0.6
            }
            Item { Layout.fillWidth: true }
            Label {
                text: root.core.remoteUrls.length
                      ? qsTr("Remotes: %1").arg(root.core.remoteUrls.join("  ·  "))
                      : qsTr("No network address found")
                textFormat: Text.PlainText
            }
            ToolButton {
                text: qsTr("Permissions…")
                onClicked: permissions.open()
            }
            Label {
                text: qsTr("v%1").arg(root.appVersion)
                opacity: 0.6
            }
        }
    }

    // Phase 0 spike (c): do OS permissions survive an app update?
    Dialog {
        id: permissions
        title: qsTr("Permission check")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Close

        PermissionProbe { id: probe }

        GridLayout {
            columns: 2
            columnSpacing: 16
            Label { text: qsTr("Microphone") }
            Label { text: probe.microphone; font.bold: true }
            Label { text: qsTr("Local network") }
            Label { text: probe.localNetwork; font.bold: true }
            Button {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                text: qsTr("Check permissions")
                onClicked: probe.run()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 12

        Label {
            Layout.fillWidth: true
            visible: root.core.startError.length > 0 || root.core.warning.length > 0
            text: [root.core.startError, root.core.warning].filter(s => s.length > 0).join("\n")
            color: "#ffb4a8"
            wrapMode: Text.Wrap
            background: Rectangle { color: "#5a1d14"; radius: 4 }
            padding: 8
        }

        // ---- Sources ----
        GroupBox {
            Layout.fillWidth: true
            title: qsTr("Switchers")
            ColumnLayout {
                anchors.fill: parent
                Repeater {
                    model: root.core.sources
                    delegate: RowLayout {
                        id: sourceRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            width: 12; height: 12; radius: 6
                            color: ({ connected: "#2ecc40", connecting: "#ffb300", failed: "#ff4136", disabled: "#777" })[sourceRow.modelData.status]
                        }
                        Label { text: sourceRow.modelData.name; font.bold: true }
                        TextField {
                            id: hostField
                            Layout.preferredWidth: 200
                            placeholderText: qsTr("Switcher IP address")
                            text: sourceRow.modelData.host
                            selectByMouse: true
                            onAccepted: root.core.setSourceHost(sourceRow.modelData.id, text)
                        }
                        Button {
                            text: qsTr("Connect")
                            onClicked: root.core.setSourceHost(sourceRow.modelData.id, hostField.text)
                        }
                        Label {
                            Layout.fillWidth: true
                            text: sourceRow.modelData.status
                                  + (sourceRow.modelData.detail ? " · " + sourceRow.modelData.detail : "")
                                  + (sourceRow.modelData.status === "connected" ? qsTr(" · %1 inputs").arg(sourceRow.modelData.inputCount) : "")
                            elide: Text.ElideRight
                            opacity: 0.8
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            // ---- Stations ----
            GroupBox {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 3
                title: root.core.transition ? qsTr("Stations · TRANSITION") : qsTr("Stations")
                ScrollView {
                    id: stationsScroll
                    anchors.fill: parent
                    clip: true
                    Flow {
                        width: stationsScroll.availableWidth
                        spacing: 8
                        Repeater {
                            model: root.core.stations
                            delegate: Rectangle {
                                id: tile
                                required property var modelData
                                width: 170
                                height: 112
                                radius: 6
                                color: root.stateColor[tile.modelData.state] ?? "#2b2b2b"
                                opacity: tile.modelData.showOnTally ? 1 : 0.55
                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    spacing: 0
                                    Label {
                                        text: tile.modelData.number + " · " + tile.modelData.name
                                        color: "white"; font.bold: true
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Label { text: root.stateLabel[tile.modelData.state] ?? ""; color: "white" }
                                    Item { Layout.fillHeight: true }
                                    CheckBox {
                                        text: qsTr("Tally")
                                        checked: tile.modelData.showOnTally
                                        padding: 0
                                        onToggled: root.core.setStationFlags(tile.modelData.number, checked, tile.modelData.commsEnabled)
                                    }
                                    CheckBox {
                                        text: qsTr("Comms")
                                        checked: tile.modelData.commsEnabled
                                        padding: 0
                                        onToggled: root.core.setStationFlags(tile.modelData.number, tile.modelData.showOnTally, checked)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ---- Chat ----
            GroupBox {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 2
                title: qsTr("Chat")
                ColumnLayout {
                    anchors.fill: parent
                    ListView {
                        id: chatList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: root.core.chat
                        onCountChanged: positionViewAtEnd()
                        delegate: Label {
                            required property var modelData
                            width: ListView.view.width
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            text: (modelData.fromOperator
                                   ? qsTr("Station %1 → admin: ").arg(modelData.station)
                                   : (modelData.station ? qsTr("→ station %1: ").arg(modelData.station) : qsTr("→ all: ")))
                                  + modelData.text
                                  + (modelData.ackedBy.length ? qsTr("  ✓ %1").arg(modelData.ackedBy.join(", ")) : "")
                            color: modelData.fromOperator ? "#ffe680" : palette.text
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        ComboBox {
                            id: target
                            Layout.preferredWidth: 130
                            textRole: "label"
                            model: [{ label: qsTr("Everyone"), number: 0 }].concat(
                                       root.core.stations.filter(s => s.commsEnabled)
                                           .map(s => ({ label: s.number + " · " + s.name, number: s.number })))
                        }
                        TextField {
                            id: message
                            Layout.fillWidth: true
                            placeholderText: qsTr("Message")
                            maximumLength: 200
                            onAccepted: send.clicked()
                        }
                        Button {
                            id: send
                            text: qsTr("Send")
                            enabled: message.text.trim().length > 0
                            onClicked: {
                                const n = target.model[target.currentIndex]?.number ?? 0
                                root.core.sendChat(n ? [n] : [], message.text)
                                message.clear()
                            }
                        }
                        Button {
                            text: qsTr("Clear")
                            onClicked: root.core.clearChat()
                        }
                    }
                }
            }
        }

        // ---- Devices ----
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            opacity: 0.8
            text: root.core.clients.length === 0
                  ? qsTr("No tally remotes connected")
                  : qsTr("%n remote(s): ", "", root.core.clients.length)
                    + root.core.clients.map(c => c.address + (c.station ? " (station " + c.station + ")" : "")
                                                 + (c.v2 ? "" : " [v1]")).join(", ")
        }
    }
}
