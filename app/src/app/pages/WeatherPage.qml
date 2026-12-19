// SPDX-License-Identifier: MIT
//
// Clima, as in the v2 design: glass cards over the blurred photo.
//   Left: the current conditions and the next days with temperature ranges.
//   Right: hourly forecast and details (humidity, wind, UV, sun, rain,
//   pressure). The weather backend does not fetch those yet: they are
//   placeholders until Stage 4.5 asks Open-Meteo for them.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    component Caption: Text {
        color: Theme.inkSoft
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textXs
        font.weight: Font.DemiBold
    }

    // Lowest and highest temperature of the forecast, the scale of the bars.
    readonly property real rangeLow: Math.min(...Weather.forecast.map(d => d.low), 99)
    readonly property real rangeHigh: Math.max(...Weather.forecast.map(d => d.high), -99)

    Item {
        id: content
        anchors.fill: parent
        anchors.topMargin: 62
        anchors.bottomMargin: 92
        anchors.leftMargin: Theme.margin
        anchors.rightMargin: Theme.margin

        Column {
            id: leftColumn
            width: 330
            height: parent.height
            spacing: Theme.spacing

            Card {
                id: now
                width: parent.width
                height: 210
                radius: 36
                Column {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 8
                    Row {
                        spacing: 6
                        Icon { name: "pin"; size: 15; color: Theme.inkSoft; anchors.verticalCenter: parent.verticalCenter }
                        Caption {
                            text: "Córdoba · actualizado " + Qt.formatTime(Weather.updated, "HH:mm")
                        }
                    }
                    Row {
                        spacing: 16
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
                            font.pixelSize: 76
                            font.weight: Font.Medium
                        }
                    }
                    Text {
                        text: Weather.condition
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 19
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: "Sensación " + Weather.feelsLike + "° · Máx " + Weather.high + "° · Mín " + Weather.low + "°"
                        color: Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
            }

            Card {
                width: parent.width
                height: parent.height - now.height - parent.spacing
                Column {
                    anchors.fill: parent
                    anchors.margins: 18
                    anchors.topMargin: 14
                    spacing: 0
                    Caption { text: "Próximos días"; bottomPadding: 4 }
                    Repeater {
                        model: Weather.forecast
                        Item {
                            id: day
                            required property var modelData
                            required property int index
                            width: parent.width
                            height: (parent.height - 22) / Math.max(Weather.forecast.length, 1)
                            readonly property real span: Math.max(1, page.rangeHigh - page.rangeLow)

                            Text {
                                id: dayName
                                width: 44
                                anchors.verticalCenter: parent.verticalCenter
                                text: day.index === 0 ? "Hoy" : day.modelData.label
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Icon {
                                id: dayIcon
                                anchors.left: dayName.right
                                anchors.verticalCenter: parent.verticalCenter
                                name: day.modelData.icon
                                size: 20
                            }
                            Text {
                                id: low
                                anchors.left: dayIcon.right
                                anchors.verticalCenter: parent.verticalCenter
                                width: 38
                                horizontalAlignment: Text.AlignRight
                                text: day.modelData.low + "°"
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                            }
                            Rectangle {
                                id: track
                                anchors.left: low.right
                                anchors.leftMargin: 10
                                anchors.right: high.left
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                height: 8
                                radius: 4
                                color: Theme.chip
                                Rectangle {
                                    x: track.width * (day.modelData.low - page.rangeLow) / day.span
                                    width: Math.max(height, track.width * (day.modelData.high - day.modelData.low) / day.span)
                                    height: parent.height
                                    radius: 4
                                    color: Theme.accent
                                }
                            }
                            Text {
                                id: high
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                width: 30
                                text: day.modelData.high + "°"
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
        }

        Column {
            anchors.left: leftColumn.right
            anchors.leftMargin: Theme.spacing
            anchors.right: parent.right
            height: parent.height
            spacing: Theme.spacing

            // Placeholder until Stage 4.5 fetches the hourly forecast.
            Card {
                id: hourly
                width: parent.width
                height: 150
                radius: 36
                Caption { x: 22; y: 16; text: "Próximas 12 horas" }
                Column {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: 10
                    spacing: 4
                    Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "clock"; size: 26; color: Theme.inkSoft }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "El pronóstico por hora llega con el servicio de clima"
                        color: Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
            }

            // Placeholders until Stage 4.5: the tiles exist so the layout is final.
            Grid {
                id: details
                width: parent.width
                height: parent.height - hourly.height - parent.spacing
                columns: 3
                spacing: Theme.spacing
                readonly property real tileWidth: (width - 2 * spacing) / 3
                readonly property real tileHeight: (height - spacing) / 2

                Repeater {
                    model: [
                        { label: "Humedad", icon: "drop" },
                        { label: "Viento", icon: "wind" },
                        { label: "Índice UV", icon: "sun" },
                        { label: "Sol", icon: "sunrise" },
                        { label: "Lluvia", icon: "umbrella" },
                        { label: "Presión", icon: "gauge" },
                    ]
                    Card {
                        id: tile
                        required property var modelData
                        width: details.tileWidth
                        height: details.tileHeight
                        radius: 30
                        Row {
                            x: 18
                            y: 14
                            spacing: 8
                            Rectangle {
                                width: 30
                                height: 30
                                radius: 15
                                color: Theme.chip
                                Icon { anchors.centerIn: parent; name: tile.modelData.icon; size: 16 }
                            }
                            Caption { anchors.verticalCenter: parent.verticalCenter; text: tile.modelData.label }
                        }
                        Text {
                            x: 18
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 30
                            text: "—"
                            color: Theme.ink
                            font.family: Theme.displayFamily
                            font.pixelSize: 30
                            font.weight: Font.Medium
                        }
                        Text {
                            x: 18
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 12
                            text: "Próximamente"
                            color: Theme.inkSoft
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.textXs
                        }
                    }
                }
            }
        }
    }

    // No weather file yet: say so instead of showing empty cards.
    Card {
        anchors.centerIn: parent
        visible: !Weather.available
        width: 420
        height: 150
        Column {
            anchors.centerIn: parent
            spacing: 8
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "weather"; size: 36; color: Theme.accent }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Sin datos del clima"
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textLg
                font.weight: Font.DemiBold
            }
        }
    }
    Binding { target: content; property: "visible"; value: Weather.available }
}
