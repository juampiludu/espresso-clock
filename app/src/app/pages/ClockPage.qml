// SPDX-License-Identifier: MIT
//
// Reloj, as in the v2 design: the big clock and the date over the sharp photo
// (drawn by Main's Backdrop), today's events, and the glass weather widget at
// the bottom.
// Long-press toggles night mode (the quick panel has the proper switch).
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    signal weatherRequested()
    signal calendarRequested()

    // Placed like the design (CSS line-height 0.82): the digits' baseline and
    // the date's top sit at fixed heights, worked out from the font's metrics.
    // Without weather the pair moves down to stay centered, and up with events.
    readonly property real shift: (Weather.available ? 0 : 57) - (chips.visible ? 29 : 0)

    BigClock {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 309 + page.shift - baselineOffset
        shadow: Theme.nightAmount < 1
    }
    // The date, and next to it today's holiday (user, 2027-01-02).
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 335 + page.shift
        opacity: 0.92
        Text {
            id: date
            text: Clock.date
            color: Theme.mix(Theme.ink, Theme.inkSoft, Theme.nightAmount)
            font.family: Theme.fontFamily
            font.pixelSize: 26
            font.weight: Font.Medium
        }
        Text {
            objectName: "todayHoliday"
            visible: Agenda.holiday !== ""
            width: Math.min(implicitWidth, page.width - 2 * Theme.margin - date.width)
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: " · " + Agenda.holiday
            color: Theme.holiday
            font: date.font
        }
    }

    TodayChips {
        id: chips
        objectName: "todayChips"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 380 + page.shift
        onActivated: page.calendarRequested()
    }

    WeatherCard {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 88
        visible: Weather.available
        onActivated: page.weatherRequested()
    }

    TapHandler {
        onLongPressed: Preferences.night = !Preferences.night
    }
}
