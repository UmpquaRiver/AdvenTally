// SPDX-License-Identifier: GPL-3.0-or-later
//
// A check box drawn from the theme, so it reads clearly in light and dark.
import QtQuick
import QtQuick.Controls

CheckBox {
    id: control
    spacing: 6

    indicator: Rectangle {
        implicitWidth: 16
        implicitHeight: 16
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: 3
        color: control.checked ? Theme.accent : Theme.surface
        border.color: control.checked ? Theme.accent : control.visualFocus ? Theme.accent : Theme.textMuted
        border.width: control.visualFocus ? 2 : 1
        opacity: control.enabled ? 1 : 0.4

        // Check mark.
        Canvas {
            anchors.fill: parent
            visible: control.checked
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.strokeStyle = "#ffffff"
                ctx.lineWidth = 2
                ctx.lineCap = "round"
                ctx.lineJoin = "round"
                ctx.beginPath()
                ctx.moveTo(width * 0.24, height * 0.52)
                ctx.lineTo(width * 0.43, height * 0.70)
                ctx.lineTo(width * 0.76, height * 0.31)
                ctx.stroke()
            }
        }
    }
    contentItem: Label {
        leftPadding: control.indicator.width + control.spacing
        verticalAlignment: Text.AlignVCenter
        text: control.text
        color: Theme.text
        opacity: control.enabled ? 1 : 0.5
    }
}
