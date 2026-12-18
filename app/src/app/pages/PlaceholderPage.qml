// SPDX-License-Identifier: MIT
// Stand-in for the pages built in Stage 4.7.
import QtQuick
import EspressoClock.Ui

Item {
    id: page
    required property string title

    Card {
        anchors.centerIn: parent
        width: 420
        height: 160
        Column {
            anchors.centerIn: parent
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.title
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Próximamente"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: 18
            }
        }
    }
}
