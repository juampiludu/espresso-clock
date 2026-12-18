// SPDX-License-Identifier: MIT
//
// The weather card at the bottom of the clock page: current conditions on the
// left, the next days on the right. Translucent when it sits over the photo.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.System

Rectangle {
    id: strip

    // 0 = on the plain background, 1 = over the photo. A real number so the
    // card can fade along with the photo instead of switching at once.
    property real overPhoto: 0
    readonly property int padding: 28

    width: 900
    height: 104
    radius: Theme.radiusCard
    color: Theme.mix(Theme.surface, Qt.rgba(0.04, 0.05, 0.07, 0.55), overPhoto)
    border.color: Theme.mix(Theme.line, Qt.rgba(1, 1, 1, 0.10), overPhoto)

    Row {
        id: current
        x: strip.padding
        anchors.verticalCenter: parent.verticalCenter
        spacing: 16

        Icon {
            anchors.verticalCenter: parent.verticalCenter
            name: Weather.icon
            size: 52
            color: Theme.accent
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Weather.temperature + "°"
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: 56
            font.weight: Font.Light
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            Text {
                text: Weather.condition
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textMd
                font.weight: Font.DemiBold
            }
            Text {
                text: "Máx " + Weather.high + "° · Mín " + Weather.low + "°"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
    }

    Rectangle {
        id: divider
        x: current.x + current.width + 24
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: 64
        color: Qt.rgba(1, 1, 1, 0.16)
    }

    Row {
        id: days
        readonly property real columnWidth:
            (strip.width - strip.padding - divider.x - 1 - 16) / Math.max(Weather.forecast.length, 1)
        x: divider.x + 1 + 16
        anchors.verticalCenter: parent.verticalCenter

        Repeater {
            model: Weather.forecast
            Column {
                id: day
                required property var modelData
                width: days.columnWidth
                spacing: 6
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: day.modelData.label
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.textXs
                    font.weight: Font.DemiBold
                }
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: day.modelData.icon
                    size: 26
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    Text {
                        text: day.modelData.high + "°"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: day.modelData.low + "°"
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
            }
        }
    }
}
