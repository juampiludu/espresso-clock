// SPDX-License-Identifier: MIT
//
// Main page: the big clock and the date. The wallpaper and the weather strip
// come in Stage 4.3. Long-press toggles night mode until the quick panel
// (Stage 4.7) has a proper switch.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -20
        spacing: 4

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.time
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: 190
            font.weight: Font.Light
            font.letterSpacing: -6
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.date
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textXl
            font.weight: Font.Medium
        }
    }

    TapHandler {
        onLongPressed: Theme.night = !Theme.night
    }
}
