// SPDX-License-Identifier: MIT
// Stand-in for the pages built in Stage 4.7.
import QtQuick
import EspressoClock.Ui

Item {
    id: page
    required property string title
    required property string icon

    Card {
        anchors.centerIn: parent
        width: 420
        height: 190
        Column {
            anchors.centerIn: parent
            spacing: 10
            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: page.icon
                size: 40
                color: Theme.accent
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.title
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 30
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Próximamente"
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textMd
            }
        }
    }
}
