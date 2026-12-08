// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings: web port, talk (microphone and key), appearance, window behaviour, about.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Page {
    id: page

    required property CoreHost core
    required property Desktop desktop
    required property string appVersion
    property string themeMode: "system"
    property bool closeToTray: true
    /** Microphone name; empty: the system default. */
    property string talkInput: ""

    background: Rectangle { color: Theme.window }
    padding: Theme.pad

    component Section: Panel {
        default property alias body: column.data
        Layout.fillWidth: true
        padding: 12
        contentHeight: column.implicitHeight
        ColumnLayout {
            id: column
            width: parent.width
            spacing: 8
        }
    }

    ScrollView {
        id: scroller
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroller.availableWidth
            spacing: Theme.gap

            // Phones scan this to open the tally page (one code per network address).
            Section {
                title: qsTr("Scan to connect")
                visible: page.core.webPort > 0 && page.core.remoteUrls.length > 0
                Flow {
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: page.core.webPort > 0 ? page.core.remoteUrls : []
                        delegate: Rectangle {
                            id: qr
                            required property string modelData
                            objectName: "qrCode"
                            // A white quiet zone around the code, so it scans on dark too.
                            width: code.width + 24
                            height: code.height + 24
                            color: "#ffffff"
                            radius: Theme.radius
                            // Shown at its own size: whole pixels per module stay sharp.
                            Image {
                                id: code
                                anchors.centerIn: parent
                                smooth: false
                                sourceSize: Qt.size(184, 184)
                                source: "image://qr/" + encodeURIComponent(qr.modelData)
                                Accessible.name: qsTr("QR code for %1").arg(qr.modelData)
                            }
                        }
                    }
                }
            }

            Section {
                title: qsTr("Web remote")
                RowLayout {
                    spacing: 10
                    Label { text: qsTr("Port"); color: Theme.text }
                    SpinBox {
                        id: portBox
                        from: 1
                        to: 65535
                        editable: true
                        value: page.core.configuredPort
                        textFromValue: (v) => String(v)
                        valueFromText: (t) => parseInt(t)
                        Accessible.name: qsTr("Web remote port")
                    }
                    Button {
                        text: qsTr("Apply")
                        enabled: portBox.value !== page.core.webPort
                        onClicked: page.core.setWebPort(portBox.value)
                    }
                }
            }

            Section {
                title: qsTr("Talk")
                GridLayout {
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 8

                    Label { text: qsTr("Microphone"); color: Theme.text }
                    ComboBox {
                        id: micBox
                        objectName: "micBox"
                        Layout.preferredWidth: 300
                        // Read again each time it opens: microphones come and go.
                        function refresh() {
                            model = [qsTr("System default")].concat(page.core.inputDevices())
                            currentIndex = Math.max(0, model.indexOf(page.talkInput))
                        }
                        Component.onCompleted: refresh()
                        popup.onAboutToShow: refresh()
                        onActivated: (index) => page.talkInput = index === 0 ? "" : model[index]
                        Accessible.name: qsTr("Microphone")
                    }

                    Label { text: qsTr("Talk key"); color: Theme.text }
                    RowLayout {
                        spacing: 10
                        Button {
                            id: keyButton
                            objectName: "keyButton"
                            property bool capturing: false
                            property bool refused: false
                            readonly property var ptt: page.desktop.pttKey
                            text: capturing ? qsTr("Press a key…") : (ptt.keyName.length > 0 ? ptt.keyName : qsTr("None"))
                            Layout.preferredWidth: 140
                            function stop() {
                                capturing = false
                                refused = false
                                ptt.suspended = false
                            }
                            onClicked: {
                                capturing = true
                                ptt.suspended = true
                                forceActiveFocus()
                            }
                            onActiveFocusChanged: if (!activeFocus && capturing) stop()
                            Keys.onPressed: (event) => {
                                if (!capturing)
                                    return
                                event.accepted = true
                                if (event.key === Qt.Key_Escape) {
                                    stop()
                                } else if ([Qt.Key_Shift, Qt.Key_Control, Qt.Key_Alt, Qt.Key_Meta].indexOf(event.key) < 0) {
                                    if (ptt.setKey(event.key, event.modifiers))
                                        stop()
                                    else
                                        refused = true
                                }
                            }
                            Accessible.name: qsTr("Talk key: %1").arg(text)
                        }
                        Label {
                            id: keyNote
                            text: keyButton.refused ? qsTr("That key cannot be used. Try a function key.")
                                : keyButton.ptt.global ? "" : qsTr("Works only while AdvenTally is in front.")
                            visible: text.length > 0
                            color: Theme.textMuted
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            Section {
                title: qsTr("Appearance")
                RowLayout {
                    spacing: 16
                    Repeater {
                        model: [{ key: "system", label: qsTr("Match system") },
                                { key: "light", label: qsTr("Light") },
                                { key: "dark", label: qsTr("Dark") }]
                        Radio {
                            required property var modelData
                            text: modelData.label
                            checked: page.themeMode === modelData.key
                            onClicked: page.themeMode = modelData.key
                        }
                    }
                }
            }

            Section {
                title: qsTr("Window")
                Check {
                    text: qsTr("Keep running in the tray when the window is closed")
                    enabled: page.desktop.trayAvailable
                    checked: page.closeToTray && page.desktop.trayAvailable
                    onClicked: page.closeToTray = checked
                }
                Label {
                    visible: !page.desktop.trayAvailable
                    text: Qt.platform.os === "linux"
                          ? qsTr("No system tray found. On GNOME, install the AppIndicator extension. Without a tray, closing the window quits AdvenTally.")
                          : qsTr("No system tray found. Closing the window quits AdvenTally.")
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Section {
                title: qsTr("About")
                Label {
                    text: qsTr("AdvenTally %1 · Qt %2").arg(page.appVersion).arg(page.desktop.qtVersion)
                    color: Theme.text
                }
                Label {
                    text: qsTr("Free software under the GNU General Public License, version 3 or later.")
                    color: Theme.textMuted
                }
                Label {
                    text: "<a href=\"https://github.com/UmpquaRiver/AdvenTally\">github.com/UmpquaRiver/AdvenTally</a>"
                    textFormat: Text.StyledText
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
                    color: Theme.textMuted
                    linkColor: Theme.focus
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}
