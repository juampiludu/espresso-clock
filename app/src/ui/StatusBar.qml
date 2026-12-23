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
    // Where the weather is from (ESPRESSO_WEATHER_PLACE, default Mendiolaza).
    property string place: Weather.place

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

        // The charge state (canvas "Batería en la app"): bolt, plug, alert,
        // thermometer, or nothing on battery.
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: Battery.available && Battery.barIcon !== ""
            name: Battery.barIcon !== "" ? Battery.barIcon : "bolt"
            size: 16
            color: Battery.powerState === Battery.DrainingOnCable ? Theme.danger : Theme.ink
        }

        // Battery pill: the level on the accent; red when low or draining.
        Rectangle {
            id: pill
            readonly property bool low: Battery.alarm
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
