// SPDX-License-Identifier: MIT
// Main page: the big clock and the date. The wallpaper and the weather strip
// come in Stage 4.3.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -20
        spacing: 6

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.time
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: 200
            font.weight: Font.Light
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.date
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: 28
        }
    }
}
