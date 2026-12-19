// SPDX-License-Identifier: MIT
//
// Top status row, as in the design: the quick panel's grab handle centered on
// top, the place (on the clock page, which shows the time big) or the time on
// the left, and WiFi plus the battery pill on the right. Opening the panel is
// handled by QuickPanel's pull zone, which sits over this bar.
import QtQuick
import EspressoClock.System

Item {
    id: status

    property bool showTime: true
    // The quick panel's grab handle; hidden while the panel is open.
    property bool showHandle: true
    // Where the weather is from. Fixed until Stage 4.5 reads it from the
    // weather settings.
    property string place: "Córdoba"

    height: 36

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: status.showHandle
        y: 0
        width: 46
        height: 5
        radius: 2.5
        color: Theme.handle
    }

    Row {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        height: 24
        spacing: 6

        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: !status.showTime && status.place !== ""
            name: "pin"
            size: 17
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: status.showTime ? Clock.time : status.place
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textSm
            font.weight: Font.DemiBold
        }
    }

    Row {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 24
        spacing: 12

        // From NetworkManager; dimmed when the signal is weak (1 bar).
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: Network.available
            name: Network.connected ? "wifi" : "wifi-off"
            size: 18
            opacity: Network.connected && Network.bars <= 1 ? 0.55 : 1
        }

        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: Battery.available && Battery.state === Battery.Charging
            name: "bolt"
            size: 16
        }

        // Battery pill: the level on the accent; red-ish when low.
        Rectangle {
            id: pill
            readonly property bool low: Battery.level <= 15 && Battery.state !== Battery.Charging
            anchors.verticalCenter: parent.verticalCenter
            visible: Battery.available
            width: level.implicitWidth + 16
            height: 20
            radius: 10
            color: low ? Theme.danger : Theme.accent
            Text {
                id: level
                anchors.centerIn: parent
                text: Battery.level
                color: pill.low ? Theme.textOnDanger : Theme.textOnAccent
                font.family: Theme.fontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
        }
    }
}
