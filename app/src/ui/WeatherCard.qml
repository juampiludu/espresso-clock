// SPDX-License-Identifier: MIT
//
// The glass weather widget of the clock page: today in an accent circle, the
// temperature and condition, then the next days. Tapping it opens Clima.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.System

Card {
    id: card

    signal activated()

    width: 800
    height: 100
    radius: 36
    color: Theme.glassStrong

    Row {
        id: current
        x: 14
        anchors.verticalCenter: parent.verticalCenter
        spacing: 20

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 72
            height: 72
            radius: 36
            color: Theme.accent
            Icon {
                anchors.centerIn: parent
                name: Weather.icon
                size: 38
                color: Theme.textOnAccent
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Weather.temperature + "°"
            color: Theme.ink
            font.family: Theme.displayFamily
            font.pixelSize: 50
            font.weight: Font.Medium
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Text {
                text: Weather.condition
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textMd
                font.weight: Font.DemiBold
            }
            Text {
                text: "Máx " + Weather.high + "° · Mín " + Weather.low + "°"
                color: Theme.inkSoft
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
    }

    Rectangle {
        id: divider
        x: current.x + current.width + 20
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: 54
        color: Theme.glassLine
    }

    Row {
        id: days
        readonly property real columnWidth:
            (card.width - 28 - divider.x - 1 - 20) / Math.max(Weather.forecast.length, 1)
        x: divider.x + 1 + 20
        anchors.verticalCenter: parent.verticalCenter

        Repeater {
            model: Weather.forecast
            Column {
                id: day
                required property var modelData
                required property int index
                width: days.columnWidth
                spacing: 5
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: day.index === 0 ? "Hoy" : day.modelData.label
                    color: Theme.inkSoft
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.textXs
                    font.weight: Font.DemiBold
                }
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: day.modelData.icon
                    size: 24
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 5
                    Text {
                        text: day.modelData.high + "°"
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: day.modelData.low + "°"
                        color: Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
            }
        }
    }

    TapHandler { onTapped: card.activated() }
}
