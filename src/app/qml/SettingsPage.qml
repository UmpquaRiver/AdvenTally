// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings: web port, appearance, window behaviour, about.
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
                    Label {
                        text: page.core.webPort > 0 ? qsTr("Serving on port %1").arg(page.core.webPort)
                                                    : qsTr("Not serving")
                        color: page.core.webPort > 0 ? Theme.textMuted : Theme.bad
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
                    textFormat: Text.RichText
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
                    color: Theme.textMuted
                    linkColor: Theme.focus
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}
