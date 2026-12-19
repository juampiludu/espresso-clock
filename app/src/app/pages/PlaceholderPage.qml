// SPDX-License-Identifier: MIT
// Stand-in for an app that a later stage of the roadmap builds.
import QtQuick
import EspressoClock.Ui

Item {
    id: page
    required property string title
    required property string icon
    // Which stage brings it, e.g. "4.7".
    property string stage: ""

    Card {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -20
        width: 440
        height: 200
        radius: 40
        Column {
            anchors.centerIn: parent
            spacing: 10
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 64
                height: 64
                radius: 22
                color: Theme.iconBackground
                Icon {
                    anchors.centerIn: parent
                    name: page.icon
                    size: 32
                    color: Theme.accent
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.title
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 26
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.stage !== "" ? "Próximamente · etapa " + page.stage : "Próximamente"
                color: Theme.inkSoft
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textMd
            }
        }
    }
}
