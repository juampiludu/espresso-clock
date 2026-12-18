// SPDX-License-Identifier: MIT
//
// Top status row: the time on the left (hidden on the clock page, which shows
// it big) and WiFi plus battery on the right.
import QtQuick
import EspressoClock.System

Item {
    id: status

    property bool showTime: true

    height: 24

    Text {
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        visible: status.showTime
        text: Clock.time
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textSm
        font.weight: Font.Medium
    }

    Row {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 14

        // From NetworkManager; dimmed when the signal is weak (1 bar).
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: Network.available
            name: Network.connected ? "wifi" : "wifi-off"
            size: 20
            opacity: Network.connected && Network.bars <= 1 ? 0.55 : 1
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            visible: Battery.available

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: Battery.state === Battery.Charging
                name: "bolt"
                size: 16
                color: Theme.accent
            }

            // Battery outline with a fill proportional to the level.
            Item {
                width: 28
                height: 14
                anchors.verticalCenter: parent.verticalCenter
                Rectangle {
                    width: 25
                    height: 14
                    radius: 4
                    color: "transparent"
                    border.color: Theme.text
                    border.width: 1.5
                    Rectangle {
                        x: 2.5
                        y: 2.5
                        height: parent.height - 5
                        width: (parent.width - 5) * Math.max(Battery.level, 0) / 100
                        radius: 2
                        color: Battery.level <= 20 ? Theme.danger : Theme.text
                    }
                }
                Rectangle { x: 26; y: 4; width: 2; height: 6; radius: 1; color: Theme.text }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Battery.level + " %"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textSm
                font.weight: Font.Medium
            }
        }
    }
}
