// SPDX-License-Identifier: GPL-3.0-or-later
//
// The admin window: a top bar with the screens, a status bar, and desktop
// behaviour (tray, remembered window state, keyboard shortcuts).
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root

    required property string appVersion
    required property CoreHost core
    required property Desktop desktop
    required property string initialPage
    required property string themeOverride
    required property bool smokeTest

    readonly property var pages: [
        { key: "live", title: qsTr("Live") },
        { key: "sources", title: qsTr("Switchers") },
        { key: "stations", title: qsTr("Stations") },
        { key: "devices", title: qsTr("Devices") },
        { key: "settings", title: qsTr("Settings") }
    ]
    property int currentPage: 0

    function showPage(key) {
        if (key === "comms")
            key = "live" // Comms is part of Live now
        for (let i = 0; i < pages.length; ++i)
            if (pages[i].key === key)
                currentPage = i
    }
    function bringToFront() {
        if (visibility === Window.Minimized || !visible)
            showNormal()
        raise()
        requestActivate()
    }
    function saveWindowState() {
        windowState.maximized = visibility === Window.Maximized
        if (visibility === Window.Windowed) {
            windowState.x = x
            windowState.y = y
            windowState.width = width
            windowState.height = height
        }
        windowState.page = pages[currentPage].key
    }

    width: 1180
    height: 760
    minimumWidth: 860
    minimumHeight: 560
    title: qsTr("AdvenTally")
    color: Theme.window

    // Fusion draws every control from the palette, so this is the whole theme.
    palette {
        window: Theme.window
        windowText: Theme.text
        base: Theme.surface
        alternateBase: Theme.surfaceAlt
        text: Theme.text
        button: Theme.dark ? "#272727" : Theme.surfaceAlt   // btnNeutralTop #252525
        buttonText: Theme.text
        brightText: "#ffffff"
        highlight: Theme.accent
        highlightedText: Theme.accentText
        placeholderText: Theme.textMuted
        toolTipBase: Theme.dark ? "#1e1e1e" : Theme.surface  // menuBg
        toolTipText: Theme.text
        light: Theme.dark ? "#303030" : "#ffffff"
        midlight: Theme.dark ? "#2a2a2a" : "#f4f4f4"
        mid: Theme.controlEdge
        dark: Theme.dark ? "#0c0c0c" : "#a6a6a6"
        shadow: "#000000"
        link: Theme.focus
        // Disabled controls fade, so it is clear what cannot be clicked.
        disabled {
            buttonText: Theme.idle
            windowText: Theme.idle
            text: Theme.idle
            highlight: Theme.controlEdge
        }
    }

    Settings {
        id: windowState
        category: "window"
        property int x: -1
        property int y: -1
        property int width: 1180
        property int height: 760
        property bool maximized: false
        property string page: "live"
    }
    Settings {
        id: prefs
        category: "preferences"
        property string theme: "system"
        property bool closeToTray: true
        property bool trayHintShown: false
    }

    Binding {
        target: Theme
        property: "mode"
        value: root.themeOverride.length > 0 ? root.themeOverride : prefs.theme
    }
    Binding {
        target: root.desktop
        property: "trayToolTip"
        value: qsTr("AdvenTally: %1 of %2 switchers connected, %3 remotes")
               .arg(root.core.connectedSources).arg(root.core.sources.count).arg(root.core.clients.count)
    }

    Component.onCompleted: {
        // Restore the last size and position, if it is still on a screen.
        width = Math.max(minimumWidth, windowState.width)
        height = Math.max(minimumHeight, windowState.height)
        if (windowState.x >= 0 && windowState.y >= 0) {
            for (let i = 0; i < Qt.application.screens.length; ++i) {
                const s = Qt.application.screens[i]
                if (windowState.x >= s.virtualX && windowState.x < s.virtualX + s.width - 100
                        && windowState.y >= s.virtualY && windowState.y < s.virtualY + s.height - 100) {
                    x = windowState.x
                    y = windowState.y
                    break
                }
            }
        }
        showPage(initialPage.length > 0 ? initialPage : windowState.page)
        if (windowState.maximized && !smokeTest)
            showMaximized()
        else
            show()
    }

    onClosing: function (close) {
        if (smokeTest)
            return // tests and --smoke-test: just close
        saveWindowState()
        if (desktop.trayAvailable && prefs.closeToTray) {
            // Keep serving tally; the tray icon brings the window back.
            close.accepted = false
            hide()
            if (!prefs.trayHintShown) {
                desktop.notify(qsTr("AdvenTally is still running"),
                               qsTr("Tally keeps working. Use the tray icon to open the window or quit."))
                prefs.trayHintShown = true
            }
            return
        }
        Qt.quit()
    }

    Connections {
        target: root.desktop
        function onActivateRequested() { root.bringToFront() }
        function onQuitRequested() { root.saveWindowState() }
    }
    // macOS: clicking the Dock icon while the window is closed brings it back.
    Connections {
        target: Qt.application
        enabled: Qt.platform.os === "osx"
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive && !root.visible && !root.smokeTest)
                root.bringToFront()
        }
    }

    // ---- Keyboard ----
    Repeater {
        model: root.pages.length
        Item {
            required property int index
            Shortcut {
                sequence: "Ctrl+" + (index + 1)
                context: Qt.ApplicationShortcut
                onActivated: root.currentPage = index
            }
        }
    }
    Shortcut {
        sequence: StandardKey.Preferences
        context: Qt.ApplicationShortcut
        onActivated: root.showPage("settings")
    }
    Shortcut {
        sequence: StandardKey.Quit
        context: Qt.ApplicationShortcut
        onActivated: { root.saveWindowState(); Qt.quit() }
    }

    // ---- Notices ----
    Connections {
        target: root.core
        function onNotice(message) { toast.show(message) }
    }

    header: Rectangle {
        implicitHeight: 44
        color: Theme.header

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.border
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 4

            Label {
                text: "AdvenTally"
                font.pixelSize: 20
                font.weight: Font.Black
                color: Theme.text
                Layout.rightMargin: 20
            }

            Repeater {
                model: root.pages
                delegate: AbstractButton {
                    id: tab
                    required property var modelData
                    required property int index
                    readonly property bool current: root.currentPage === index
                    readonly property int badge: modelData.key === "live" && !current ? root.core.unackedTotal : 0
                    Layout.fillHeight: true
                    leftPadding: 12
                    rightPadding: 12
                    focusPolicy: Qt.TabFocus
                    hoverEnabled: true
                    onClicked: root.currentPage = index
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData.title
                    ToolTip.visible: hovered
                    ToolTip.delay: 800
                    ToolTip.text: "Ctrl+" + (index + 1)

                    background: Item {
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 3
                            color: tab.current ? Theme.focus : tab.hovered ? Theme.controlEdge : "transparent"
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            color: "transparent"
                            border.width: tab.visualFocus ? 2 : 0
                            border.color: Theme.focus
                            radius: 3
                        }
                    }
                    contentItem: RowLayout {
                        spacing: 6
                        Label {
                            text: tab.modelData.title
                            color: tab.current ? Theme.text : Theme.textMuted
                            font.weight: tab.current ? Font.DemiBold : Font.Normal
                        }
                        Rectangle {
                            visible: tab.badge > 0
                            radius: height / 2
                            color: Theme.badFill
                            implicitHeight: 16
                            implicitWidth: Math.max(16, badgeText.implicitWidth + 8)
                            Label {
                                id: badgeText
                                anchors.centerIn: parent
                                text: tab.badge
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                color: "#ffffff"
                            }
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // Where phones open the tally page; click to copy.
            Label {
                id: urlLabel
                readonly property string url: root.core.webPort > 0 && root.core.remoteUrls.length > 0
                                              ? root.core.remoteUrls[0] : ""
                text: url.length > 0 ? url
                    : root.core.webPort > 0 ? qsTr("No network") : qsTr("Web port closed")
                color: url.length > 0 ? Theme.text : Theme.bad
                elide: Text.ElideRight
                Layout.maximumWidth: 280
                HoverHandler {
                    id: urlHover
                    cursorShape: urlLabel.url.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
                TapHandler {
                    enabled: urlLabel.url.length > 0
                    onTapped: {
                        root.desktop.copyToClipboard(urlLabel.url)
                        toast.show(qsTr("Copied %1").arg(urlLabel.url))
                    }
                }
                ToolTip.visible: urlHover.hovered && urlLabel.url.length > 0
                ToolTip.delay: 600
                ToolTip.text: qsTr("Open this on phones and tablets. Click to copy.")
            }
        }
    }

    footer: Rectangle {
        implicitHeight: 26
        color: Theme.window

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 16

            Label {
                text: root.core.clients.count === 0 ? qsTr("No remotes connected")
                                                    : qsTr("%n remote(s) connected", "", root.core.clients.count)
                color: Theme.textMuted
                font.pixelSize: Theme.fontSmall
                Layout.fillWidth: true
            }
            RowLayout {
                visible: root.core.sources.count > 0
                spacing: 6
                StatusDot {
                    implicitWidth: 8
                    implicitHeight: 8
                    dotColor: root.core.connectedSources === root.core.sources.count ? Theme.ok
                            : root.core.connectedSources > 0 ? Theme.warn : Theme.bad
                }
                Label {
                    text: qsTr("%1 of %2 switchers connected").arg(root.core.connectedSources).arg(root.core.sources.count)
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Repeater {
            model: [
                { text: root.core.startError, error: true },
                { text: root.core.warning, error: false }
            ]
            delegate: Rectangle {
                required property var modelData
                visible: modelData.text.length > 0
                Layout.fillWidth: true
                implicitHeight: bannerText.implicitHeight + 14
                color: modelData.error ? Theme.badFill : Theme.warn
                Label {
                    id: bannerText
                    anchors.fill: parent
                    anchors.margins: 7
                    anchors.leftMargin: Theme.pad + 4
                    text: parent.modelData.text
                    color: "#ffffff"
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.currentPage

            LivePage {
                core: root.core
                active: root.currentPage === 0
                onOpenPage: (key) => root.showPage(key)
            }
            SourcesPage { core: root.core }
            StationsPage { core: root.core }
            DevicesPage { core: root.core; desktop: root.desktop }
            SettingsPage {
                core: root.core
                desktop: root.desktop
                appVersion: root.appVersion
                themeMode: prefs.theme
                closeToTray: prefs.closeToTray
                onThemeModeChanged: prefs.theme = themeMode
                onCloseToTrayChanged: prefs.closeToTray = closeToTray
            }
        }
    }

    // ---- Toast ----
    Popup {
        id: toast
        property string message
        function show(text) {
            message = text
            open()
            toastTimer.restart()
        }
        x: (root.width - width) / 2
        y: root.height - height - 60
        padding: 12
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: Theme.radius
            color: Theme.dark ? "#1e1e1e" : "#2b2b2b"   // menuBg
            border.color: Theme.dark ? "#3a3a3a" : "transparent"
        }
        contentItem: Label {
            text: toast.message
            color: Theme.dark ? "#dddddd" : "#ffffff"
            wrapMode: Text.WordWrap
            width: Math.min(implicitWidth, root.width * 0.6)
        }
        Timer {
            id: toastTimer
            interval: 5000
            onTriggered: toast.close()
        }
    }
}
