// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import AdvenTally

Item {
    width: 400
    height: 300

    Component {
        id: mainComponent
        Main {}
    }

    TestCase {
        name: "Main"
        when: windowShown

        function test_opensOnTheRequestedPageAndTheme() {
            const win = createTemporaryObject(mainComponent, null, {
                appVersion: "test", core: testCore, desktop: testDesktop,
                initialPage: "stations", themeOverride: "dark", smokeTest: true
            })
            verify(win)
            tryVerify(() => win.visible)
            compare(win.pages[win.currentPage].key, "stations")
            verify(Theme.dark)
            win.showPage("settings")
            compare(win.pages[win.currentPage].key, "settings")
            win.showPage("comms") // old name for the chat, now on Live
            compare(win.pages[win.currentPage].key, "live")
            win.close()
        }
    }
}
