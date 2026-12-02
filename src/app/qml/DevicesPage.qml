// SPDX-License-Identifier: GPL-3.0-or-later
//
// Devices: every connected remote (assign a station, disconnect), and QR
// codes that open the tally page on a phone.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core
    required property Desktop desktop

    /** "All cameras" plus every station shown on the remotes. */
    readonly property var assignable: {
        const out = [{ number: 0, label: qsTr("All cameras") }]
        for (let i = 0; i < core.stations.count; ++i) {
            const s = core.stations.at(i)
            if (s.showOnTally)
                out.push({ number: s.number, label: s.number + " · " + s.name })
        }
        return out
    }
    function assignableIndex(n) {
        for (let i = 0; i < assignable.length; ++i)
            if (assignable[i].number === n)
                return i
        return -1
    }
    function since(d) {
        const s = Math.max(0, Math.floor((Date.now() - d.getTime()) / 1000))
        if (s < 60) return qsTr("just now")
        if (s < 3600) return qsTr("%n min", "", Math.floor(s / 60))
        return qsTr("%n h", "", Math.floor(s / 3600))
    }

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    // Refresh "connected for" now and then.
    property int tick: 0
    Timer {
        interval: 30000
        running: page.visible
        repeat: true
        onTriggered: page.tick++
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.pad

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.gap

            PageHeader {
                Layout.fillWidth: true
                title: qsTr("Devices")
                subtitle: qsTr("Phones and tablets showing the tally page. Assign a station to point a remote at it.")
            }

            Label {
                visible: page.core.clients.count === 0
                text: qsTr("No remotes connected. Scan a QR code with a phone on the same network.")
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: page.core.clients
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    id: device
                    required property int connectionId
                    required property string address
                    required property bool v2
                    required property int station
                    required property bool audioReady
                    required property int rttMs
                    required property var connectedAt

                    width: ListView.view.width - 14
                    implicitHeight: 60

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radius
                        color: Theme.surface
                        border.color: Theme.border
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 12
                        spacing: 12

                        StatusDot {
                            dotColor: device.rttMs < 0 ? Theme.idle : device.rttMs < 150 ? Theme.ok
                                    : device.rttMs < 500 ? Theme.warn : Theme.bad
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                text: device.address
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                color: Theme.text
                            }
                            Label {
                                text: {
                                    page.tick // re-evaluate periodically
                                    const parts = [qsTr("connected %1").arg(page.since(device.connectedAt))]
                                    if (device.rttMs >= 0)
                                        parts.push(qsTr("%1 ms").arg(device.rttMs))
                                    if (!device.v2)
                                        parts.push(qsTr("old page: reload it to manage"))
                                    else if (device.audioReady)
                                        parts.push(qsTr("audio ready"))
                                    return parts.join("  ·  ")
                                }
                                color: Theme.textMuted
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                        ComboBox {
                            Layout.preferredWidth: 220
                            enabled: device.v2
                            model: page.assignable
                            textRole: "label"
                            currentIndex: page.assignableIndex(device.station)
                            displayText: currentIndex < 0 ? qsTr("Station %1").arg(device.station) : currentText
                            onActivated: page.core.assignStation(device.connectionId, page.assignable[currentIndex].number)
                            Accessible.name: qsTr("Station shown on %1").arg(device.address)
                        }
                        Button {
                            text: qsTr("Disconnect")
                            onClicked: page.core.disconnectClient(device.connectionId)
                        }
                    }
                }
            }
        }

        // ---- Connect a phone ----
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 300
            radius: Theme.radius
            color: Theme.surface
            border.color: Theme.border

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Label {
                    text: qsTr("Connect a phone")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    color: Theme.text
                }
                Label {
                    text: page.core.webPort > 0
                          ? qsTr("Join the same network, then scan or open:")
                          : qsTr("The web port is closed. Choose another port in Settings.")
                    color: page.core.webPort > 0 ? Theme.textMuted : Theme.bad
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Label {
                    visible: page.core.webPort > 0 && page.core.remoteUrls.length === 0
                    text: qsTr("No network address found. Is this computer on the network?")
                    color: Theme.warn
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: parent.width
                        spacing: 16
                        Repeater {
                            model: page.core.webPort > 0 ? page.core.remoteUrls : []
                            delegate: ColumnLayout {
                                id: qrItem
                                required property string modelData
                                Layout.fillWidth: true
                                spacing: 6
                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    implicitWidth: 196
                                    implicitHeight: 196
                                    color: "#ffffff"
                                    radius: 6
                                    // Shown at its own size: whole pixels per module stay sharp.
                                    Image {
                                        anchors.centerIn: parent
                                        smooth: false
                                        sourceSize: Qt.size(184, 184)
                                        source: "image://qr/" + encodeURIComponent(qrItem.modelData)
                                        Accessible.name: qsTr("QR code for %1").arg(qrItem.modelData)
                                    }
                                }
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Label {
                                        text: qrItem.modelData
                                        color: Theme.text
                                        font.family: "monospace"
                                    }
                                    ToolButton {
                                        text: qsTr("Copy")
                                        onClicked: {
                                            page.desktop.copyToClipboard(qrItem.modelData)
                                            page.core.notice(qsTr("Copied %1").arg(qrItem.modelData))
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
