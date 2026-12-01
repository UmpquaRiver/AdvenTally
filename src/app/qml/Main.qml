// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root

    required property string appVersion

    width: 960
    height: 600
    minimumWidth: 640
    minimumHeight: 400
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
            Item { Layout.fillWidth: true }
            Label {
                text: qsTr("v%1 · development build").arg(root.appVersion)
                opacity: 0.7
            }
        }
    }

    // Phase 0 placeholder: proves QML, layouts and styling work on every OS.
    // The real Live / Comms / Sources / Stations / Devices screens arrive in Phase 2.
    ColumnLayout {
        anchors.centerIn: parent
        spacing: 16

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Native admin — coming in Phase 2")
            font.pixelSize: 22
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 12
            Repeater {
                model: [
                    { name: qsTr("Camera 1"), state: "program" },
                    { name: qsTr("Camera 2"), state: "preview" },
                    { name: qsTr("Camera 3"), state: "off" },
                    { name: qsTr("Camera 4"), state: "unknown" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    width: 140
                    height: 90
                    radius: 8
                    color: ({ program: "#d40000", preview: "#119a11", off: "#2b2b2b", unknown: "#5a5a5a" })[modelData.state]
                    Column {
                        anchors.centerIn: parent
                        Label { text: modelData.name; color: "white"; font.bold: true; anchors.horizontalCenter: parent.horizontalCenter }
                        Label { text: modelData.state.toUpperCase(); color: "white"; anchors.horizontalCenter: parent.horizontalCenter }
                    }
                }
            }
        }

        // Phase 0 spike (c): do OS permissions survive an app update?
        GroupBox {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 24
            title: qsTr("Permission check")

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
    }
}
