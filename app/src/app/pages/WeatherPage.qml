// SPDX-License-Identifier: MIT
//
// Clima, as in the v2 design: glass cards over the blurred photo.
//   Left: the current conditions and the next days with temperature ranges.
//   Right: the next 12 hours and six details (humidity, wind, UV, sun, rain,
//   pressure). All from Open-Meteo through the Weather singleton.
// When the data is over an hour old, the header turns into a "Sin conexión ·
// hace N h" pill (canvas: Clima v2 with the "offline" tweak).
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
    // Numbers in Outfit Medium (variable font: weight through its axis).
    component Figure: Text {
        color: Theme.ink
        font.family: Theme.displayFamily
        font.variableAxes: ({ "wght": 500 })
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

            // As tall as its content, as on the canvas (padding 18 / 22): a
            // fixed height let a taller font push the last line onto the edge.
            Card {
                id: now
                width: parent.width
                height: nowColumn.implicitHeight + 36
                radius: 36
                Column {
                    id: nowColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 22
                    anchors.rightMargin: 22
                    anchors.topMargin: 18
                    spacing: 0

                    // Fresh: where and when. Stale: how old, in a pill.
                    Item {
                        width: parent.width
                        height: 26
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: !Weather.stale
                            spacing: 6
                            Icon { name: "pin"; size: 15; color: Theme.inkSoft; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                text: Weather.place
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Text {
                                text: "· Actualizado " + Clock.label(Weather.updated, Clock.hour24)
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.Medium
                            }
                        }
                        Rectangle {
                            visible: Weather.stale
                            width: staleRow.implicitWidth + 21
                            height: 26
                            radius: 13
                            color: Theme.chip
                            Row {
                                id: staleRow
                                x: 9
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                Icon { name: "cloud-off"; size: 15; anchors.verticalCenter: parent.verticalCenter }
                                Text {
                                    text: Weather.staleLabel
                                    color: Theme.ink
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                    }
                    Item { width: 1; height: 10 } // padding would shift the centred children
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
                        // CSS line-height 1: a 78 px box, not Outfit's natural
                        // 99 px line (FixedHeight did not shrink it).
                        Figure {
                            anchors.verticalCenter: parent.verticalCenter
                            height: 78
                            verticalAlignment: Text.AlignVCenter
                            text: Weather.temperature + "°"
                            font.pixelSize: 78
                        }
                    }
                    Text {
                        topPadding: 10
                        text: Weather.condition
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 19
                        font.weight: Font.DemiBold
                    }
                    Text {
                        topPadding: 2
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
                            width: parent.width
                            height: (parent.height - 22) / Math.max(Weather.forecast.length, 1)
                            readonly property real span: Math.max(1, page.rangeHigh - page.rangeLow)

                            Text {
                                id: dayName
                                width: 40
                                anchors.verticalCenter: parent.verticalCenter
                                text: day.modelData.label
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
                                id: dayRain
                                anchors.left: dayIcon.right
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 34
                                text: day.modelData.rainChance + " %"
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                            Text {
                                id: low
                                anchors.left: dayRain.right
                                anchors.verticalCenter: parent.verticalCenter
                                width: 28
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

            Card {
                id: hourly
                width: parent.width
                height: 150
                radius: 36
                Caption { x: 22; y: 14; text: "Próximas 12 horas" }
                Row {
                    id: hours
                    x: 22
                    y: 42
                    readonly property real columnWidth: (hourly.width - 44) / 12
                    Repeater {
                        model: Weather.hourly
                        Column {
                            id: hour
                            required property var modelData
                            width: hours.columnWidth
                            spacing: 6
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: hour.modelData.label
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                            Icon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                name: hour.modelData.icon
                                size: 22
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: hour.modelData.temperature + "°"
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: hour.modelData.rainChance + " %"
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                            }
                        }
                    }
                }
            }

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
                        { label: "Humedad", icon: "drop", value: Weather.humidity + " %",
                          note: "Punto de rocío " + Weather.dewPoint + "°" },
                        { label: "Viento", icon: "wind", value: Weather.windSpeed + " km/h",
                          note: Weather.windFrom },
                        { label: "Índice UV", icon: "sun", value: String(Weather.uvIndex),
                          note: Weather.uvLabel + " al mediodía" },
                        { label: "Amanecer", icon: "sunrise", value: Weather.sunrise,
                          note: "Atardecer " + Weather.sunset },
                        { label: "Lluvia", icon: "umbrella", value: Weather.rain,
                          note: "Próximas 24 h" },
                        { label: "Presión", icon: "gauge", value: Weather.pressure + " hPa",
                          note: Weather.pressureTrend },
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
                        Figure {
                            x: 18
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 34
                            text: tile.modelData.value
                            font.pixelSize: 30
                        }
                        Text {
                            x: 18
                            width: parent.width - 36
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 14
                            text: tile.modelData.note
                            elide: Text.ElideRight
                            color: Theme.inkSoft
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.textXs
                        }
                    }
                }
            }
        }
    }

    // No weather at all (never fetched, or a week offline): say so instead
    // of showing empty cards.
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
