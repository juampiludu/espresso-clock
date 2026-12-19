// SPDX-License-Identifier: MIT
//
// Calendario, as in the v2 design: the month on the left with ‹ Hoy ›, a
// "today" card and the month's holidays; the month grid in a glass card on
// the right. Today is an accent circle; Sundays and holidays use the fixed
// holiday color, Saturdays the accent. The math lives in calendar.mjs.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System
import "calendar.mjs" as Cal

Item {
    id: page

    // Months away from the current one (‹ and › change it, Hoy resets it).
    property int offset: 0
    readonly property date today: Clock.now
    readonly property date shown: new Date(today.getFullYear(), today.getMonth() + offset, 1)
    readonly property var cells: Cal.monthCells(shown.getFullYear(), shown.getMonth(), today)
    readonly property var holidays: Cal.holidaysOf(shown.getMonth())

    component Caption: Text {
        color: Theme.inkSoft
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textXs
        font.weight: Font.DemiBold
    }

    Item {
        anchors.fill: parent
        anchors.topMargin: 62
        anchors.bottomMargin: 92
        anchors.leftMargin: Theme.margin
        anchors.rightMargin: Theme.margin

        Column {
            id: leftColumn
            width: 300
            height: parent.height
            spacing: Theme.spacing

            Column {
                leftPadding: 6
                Text {
                    text: Cal.monthNames[page.shown.getMonth()]
                    color: Theme.ink
                    font.family: Theme.displayFamily
                    font.pixelSize: 54
                    font.weight: Font.Medium
                }
                Text {
                    text: page.shown.getFullYear()
                    color: Theme.inkSoft
                    font.family: Theme.displayFamily
                    font.pixelSize: 22
                }
            }

            Row {
                spacing: 10
                IconButton { icon: "chevron-left"; size: 52; onClicked: page.offset-- }
                Rectangle {
                    width: leftColumn.width - 2 * 52 - 20
                    height: 52
                    radius: 26
                    color: Theme.accent
                    opacity: todayTap.pressed ? 0.8 : 1
                    Text {
                        anchors.centerIn: parent
                        text: "Hoy"
                        color: Theme.textOnAccent
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    TapHandler { id: todayTap; onTapped: page.offset = 0 }
                }
                IconButton { icon: "chevron-right"; size: 52; onClicked: page.offset++ }
            }

            Card {
                id: todayCard
                width: parent.width
                height: 96
                radius: 30
                Column {
                    anchors.fill: parent
                    anchors.margins: 18
                    anchors.topMargin: 14
                    spacing: 4
                    Caption { text: "Hoy" }
                    Text {
                        text: Cal.dayNames[page.today.getDay()] + " " + page.today.getDate() + " de "
                              + Cal.monthNames[page.today.getMonth()].toLowerCase()
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 19
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: "Semana " + Cal.isoWeek(page.today) + " del año"
                        color: Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
            }

            Card {
                width: parent.width
                height: parent.height - y
                radius: 30
                Column {
                    anchors.fill: parent
                    anchors.margins: 18
                    anchors.topMargin: 14
                    spacing: 10
                    Caption { text: "Feriados de " + Cal.monthNames[page.shown.getMonth()].toLowerCase() }
                    Repeater {
                        model: page.holidays
                        Row {
                            id: holiday
                            required property var modelData
                            spacing: 12
                            Rectangle {
                                width: 34
                                height: 34
                                radius: 17
                                color: Theme.chip
                                Text {
                                    anchors.centerIn: parent
                                    text: holiday.modelData.day
                                    color: Theme.ink
                                    font.family: Theme.displayFamily
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                }
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: holiday.modelData.name
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                            }
                        }
                    }
                    Text {
                        visible: page.holidays.length === 0
                        text: "Sin feriados de fecha fija"
                        color: Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
            }
        }

        Card {
            anchors.left: leftColumn.right
            anchors.leftMargin: Theme.spacing
            anchors.right: parent.right
            height: parent.height
            radius: 36

            Row {
                id: header
                x: 18
                y: 12
                width: parent.width - 36
                height: 28
                Repeater {
                    model: ["Lu", "Ma", "Mi", "Ju", "Vi", "Sá", "Do"]
                    Text {
                        required property string modelData
                        required property int index
                        width: header.width / 7
                        horizontalAlignment: Text.AlignHCenter
                        text: modelData
                        color: index === 6 ? Theme.holiday : index === 5 ? Theme.accent : Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.textXs
                        font.weight: Font.DemiBold
                    }
                }
            }

            Grid {
                id: grid
                x: 18
                anchors.top: header.bottom
                width: parent.width - 36
                height: parent.height - header.height - 26
                columns: 7
                Repeater {
                    model: page.cells
                    Item {
                        id: cell
                        required property var modelData
                        width: grid.width / 7
                        height: grid.height / 6
                        Rectangle {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -3
                            width: 48
                            height: 48
                            radius: 24
                            color: cell.modelData.isToday ? Theme.accent : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: cell.modelData.day
                                color: cell.modelData.isToday ? Theme.textOnAccent
                                     : !cell.modelData.inMonth ? Theme.alpha(Theme.ink, 0.3)
                                     : cell.modelData.weekday === 0 || cell.modelData.holiday !== "" ? Theme.holiday
                                     : cell.modelData.weekday === 6 ? Theme.accent
                                     : Theme.ink
                                font.family: Theme.displayFamily
                                font.pixelSize: 20
                                font.weight: cell.modelData.isToday ? Font.DemiBold : Font.Medium
                            }
                        }
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 1
                            visible: cell.modelData.holiday !== ""
                            width: 5
                            height: 5
                            radius: 2.5
                            color: Theme.holiday
                        }
                    }
                }
            }
        }
    }
}
