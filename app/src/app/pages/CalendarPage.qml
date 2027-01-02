// SPDX-License-Identifier: MIT
//
// Calendario, as in the v2 design: the month with ‹ Hoy › and the chosen day's
// holidays and events on the left; the month grid in a glass card on the right.
// A tap on a day chooses it, one on a reminder marks it as done or not, and + on
// that card shows how to add something that day from a phone. Today is an accent circle and the chosen day a
// ring; Sundays and holidays use the fixed holiday color, Saturdays the accent.
// Under the number, a dot for a holiday and one in the accent for events. What
// there is each day comes from Agenda; the math lives in calendar.mjs.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System
import "calendar.mjs" as Cal

Item {
    id: page

    signal addRequested(day: string)

    // Months away from the current one (‹ and › change it, Hoy resets it).
    property int offset: 0
    // Without the time, so nothing is redrawn every minute.
    readonly property date today: new Date(Clock.now.getFullYear(), Clock.now.getMonth(), Clock.now.getDate())
    // The chosen day; null: today, also after midnight.
    property var picked: null
    readonly property date chosen: picked ?? today
    readonly property var chosenRows: Agenda.day(chosen, Agenda.revision, Agenda.hour24)
    readonly property date shown: new Date(today.getFullYear(), today.getMonth() + offset, 1)
    readonly property var marks: Agenda.marks(Cal.firstCell(shown.getFullYear(), shown.getMonth()), 42, Agenda.revision)
    readonly property var cells: Cal.monthCells(shown.getFullYear(), shown.getMonth(), today, marks)

    function pick(day) {
        picked = Cal.dayKey(day) === Cal.dayKey(today) ? null : day
        // A day of the month before or after: go there.
        offset = (day.getFullYear() - today.getFullYear()) * 12 + day.getMonth() - today.getMonth()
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
                    objectName: "calendarToday"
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
                    TapHandler { id: todayTap; onTapped: page.pick(page.today) }
                }
                IconButton { icon: "chevron-right"; size: 52; onClicked: page.offset++ }
            }

            Card {
                width: parent.width
                height: parent.height - y
                radius: 30
                Column {
                    id: dayTitle
                    x: 20
                    y: 18
                    width: parent.width - 40 - addButton.width - 12
                    spacing: 3
                    Text {
                        objectName: "chosenDay"
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: Cal.dayNames[page.chosen.getDay()] + " " + page.chosen.getDate() + " de "
                              + Cal.monthNames[page.chosen.getMonth()].toLowerCase()
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 19
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: (page.picked ? "" : "Hoy · ") + "Semana " + Cal.isoWeek(page.chosen)
                        color: Theme.inkSoft
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                    }
                }
                IconButton {
                    id: addButton
                    objectName: "calendarAdd"
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    y: 18
                    icon: "plus"
                    size: 44
                    highlighted: true
                    onClicked: page.addRequested(Cal.isoDay(page.chosen))
                }
                ScrollMark {
                    objectName: "dayScroll"
                    view: dayList
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                }
                ListView {
                    id: dayList
                    objectName: "dayList"
                    anchors.fill: parent
                    anchors.margins: 20
                    anchors.topMargin: dayTitle.y + dayTitle.height + 12
                    anchors.bottomMargin: 8
                    bottomMargin: 12
                    clip: true
                    spacing: 12
                    interactive: contentHeight + bottomMargin > height
                    boundsBehavior: Flickable.StopAtBounds
                    model: page.chosenRows
                    delegate: Item {
                        id: row
                        required property var modelData
                        readonly property bool holiday: modelData.kind === "holiday"
                        readonly property bool reminder: modelData.kind === "reminder"
                        readonly property bool done: modelData.done === true
                        objectName: "row_" + (modelData.id ?? "")
                        opacity: toggle.pressed ? 0.8 : 1
                        width: dayList.width
                        height: Math.max(38, texts.height)
                        TapHandler {
                            id: toggle
                            enabled: row.reminder
                            margin: dayList.spacing / 2 // no gap between two rows
                            onTapped: Agenda.toggleDone(row.modelData.id, page.chosen)
                        }
                        Rectangle {
                            id: circle
                            opacity: row.done ? 0.6 : 1
                            anchors.verticalCenter: parent.verticalCenter
                            width: 38
                            height: 38
                            radius: 19
                            color: row.holiday ? Theme.holiday : Theme.chip
                            Icon {
                                anchors.centerIn: parent
                                name: row.modelData.icon
                                size: 20
                                color: row.holiday ? Theme.textOnDanger : Theme.ink
                            }
                        }
                        Column {
                            id: texts
                            opacity: row.done ? 0.6 : 1
                            anchors.left: circle.right
                            anchors.leftMargin: 12
                            anchors.right: parent.right
                            anchors.rightMargin: row.reminder ? 38 : 0
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 1
                            Text {
                                width: parent.width
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: row.modelData.title
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                wrapMode: Text.Wrap
                                text: row.modelData.when
                                color: Theme.inkSoft
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.textXs
                            }
                        }
                        Rectangle {
                            visible: row.reminder
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28
                            height: 28
                            radius: 14
                            color: row.done ? Theme.accent : "transparent"
                            border.color: Theme.inkSoft
                            border.width: row.done ? 0 : 2
                            Icon {
                                anchors.centerIn: parent
                                visible: row.done
                                name: "check"
                                size: 16
                                color: Theme.textOnAccent
                            }
                        }
                    }
                }
                Text {
                    x: 20
                    y: dayList.y
                    visible: page.chosenRows.length === 0
                    text: "No hay eventos"
                    color: Theme.inkSoft
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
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
                        readonly property bool isChosen: Cal.dayKey(modelData.date) === Cal.dayKey(page.chosen)
                        objectName: "day_" + Cal.dayKey(modelData.date)
                        width: grid.width / 7
                        height: grid.height / 6
                        opacity: dayTap.pressed ? 0.7 : 1
                        TapHandler { id: dayTap; onTapped: page.pick(cell.modelData.date) }
                        Rectangle {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -3
                            width: 48
                            height: 48
                            radius: 24
                            color: cell.modelData.isToday ? Theme.accent : "transparent"
                            border.color: Theme.accent
                            border.width: cell.isChosen && !cell.modelData.isToday ? 2 : 0
                            Text {
                                anchors.centerIn: parent
                                text: cell.modelData.day
                                color: cell.modelData.isToday ? Theme.textOnAccent
                                     : !cell.modelData.inMonth ? Theme.alpha(Theme.ink, 0.3)
                                     : cell.modelData.weekday === 0 || cell.modelData.holiday ? Theme.holiday
                                     : cell.modelData.weekday === 6 ? Theme.accent
                                     : Theme.ink
                                font.family: Theme.displayFamily
                                font.pixelSize: 20
                                font.weight: cell.modelData.isToday ? Font.DemiBold : Font.Medium
                            }
                        }
                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 1
                            spacing: 4
                            Rectangle {
                                visible: cell.modelData.holiday
                                width: 5
                                height: 5
                                radius: 2.5
                                color: cell.modelData.isToday ? Theme.ink : Theme.holiday
                            }
                            Rectangle {
                                visible: cell.modelData.event
                                width: 5
                                height: 5
                                radius: 2.5
                                color: Theme.accent
                            }
                        }
                    }
                }
            }
        }
    }
}
