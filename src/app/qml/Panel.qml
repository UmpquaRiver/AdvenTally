// SPDX-License-Identifier: GPL-3.0-or-later
//
// A titled group: a small heading with optional actions on its right, and a
// bordered box below holding the content.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: panel

    property string title
    /** Content of the box. */
    default property alias content: box.data
    /** Items placed on the heading row, right-aligned (buttons, a pill...). */
    property alias actions: actionRow.data
    /** Inner padding of the box. */
    property int padding: 8
    /** Natural height of the content, for panels that do not fill the page. */
    property real contentHeight: 0

    spacing: 4
    // Stretch only where the page says so (the box inside would otherwise
    // make every panel fill its layout).
    Layout.fillWidth: false
    Layout.fillHeight: false

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 2
        Layout.minimumHeight: 26
        spacing: 6
        Label {
            text: panel.title
            color: Theme.text
            Accessible.role: Accessible.Heading
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        RowLayout {
            id: actionRow
            spacing: 6
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Theme.panel
        border.color: Theme.border
        radius: 2
        implicitHeight: panel.contentHeight + 2 * panel.padding

        Item {
            id: box
            anchors.fill: parent
            anchors.margins: panel.padding
        }
    }
}
