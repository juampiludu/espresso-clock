// SPDX-License-Identifier: MIT
//
// Reloj, as in the v2 design: the big clock and the date over the sharp photo
// (drawn by Main's Backdrop), and the glass weather widget at the bottom.
// Long-press toggles night mode (the quick panel has the proper switch).
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    signal weatherRequested()

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: Weather.available ? -62 : -16
        spacing: 2

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.time
            color: Theme.ink
            font.family: Theme.displayFamily
            font.pixelSize: Theme.clockSize
            font.weight: Theme.clockWeight
            font.letterSpacing: -4
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.date
            color: Theme.mix(Theme.ink, Theme.inkSoft, Theme.nightAmount)
            opacity: 0.92
            font.family: Theme.fontFamily
            font.pixelSize: 26
            font.weight: Font.Medium
        }
    }

    WeatherCard {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 88
        visible: Weather.available
        onActivated: page.weatherRequested()
    }

    TapHandler {
        onLongPressed: Theme.night = !Theme.night
    }
}
