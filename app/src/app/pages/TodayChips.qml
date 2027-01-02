// SPDX-License-Identifier: MIT
//
// What is left of today, under the date on the clock page (canvas: "Reloj con
// los eventos de hoy"): the next one in the accent, one more, and "+2" for the
// rest. A tap opens the calendar.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Row {
    id: chips

    signal activated()

    readonly property int more: Math.max(0, Agenda.today.length - 2)

    height: 44
    spacing: 10
    visible: Agenda.today.length > 0
    opacity: tap.pressed ? 0.8 : 1

    Repeater {
        model: Agenda.today.slice(0, 2)
        Rectangle {
            id: chip
            required property var modelData
            required property int index
            readonly property bool next: index === 0
            readonly property color inkColor: next ? Theme.textOnAccent : Theme.ink
            width: content.width + 32
            height: chips.height
            radius: height / 2
            color: next ? Theme.accent : Theme.glassStrong
            border.color: Theme.glassLine
            border.width: next ? 0 : 1
            Row {
                id: content
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 9
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: chip.modelData.icon
                    size: 20
                    color: chip.inkColor
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, 260)
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: chip.modelData.title
                    color: chip.inkColor
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: chip.modelData.time
                    color: chip.inkColor
                    opacity: 0.8
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.Medium
                }
            }
        }
    }
    Rectangle {
        visible: chips.more > 0
        width: count.implicitWidth + 32
        height: chips.height
        radius: height / 2
        color: Theme.glassStrong
        border.color: Theme.glassLine
        border.width: 1
        Text {
            id: count
            anchors.centerIn: parent
            text: "+" + chips.more
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
    }

    TapHandler { id: tap; onTapped: chips.activated() }
}
