// SPDX-License-Identifier: MIT
//
// A round button that says what it is: the circle, its name and, under it, its
// state or what a tap does (the quick panel's group of controls). The accent
// means on (`highlighted`). The labels take the tap too.
import QtQuick

Item {
    id: button

    required property string icon
    required property string title
    property string subtitle: ""
    property bool highlighted: false

    signal clicked()

    implicitWidth: 110
    implicitHeight: column.height
    opacity: enabled ? (tap.pressed ? 0.75 : 1) : 0.4

    Column {
        id: column
        width: parent.width

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 68
            height: 68
            radius: 34
            color: button.highlighted ? Theme.accent : Theme.chip
            Icon {
                anchors.centerIn: parent
                name: button.icon
                size: 28
                color: button.highlighted ? Theme.textOnAccent : Theme.ink
            }
        }
        Item { width: 1; height: 8 }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: button.title
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textSm
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: button.subtitle
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textXs
        }
    }

    TapHandler {
        id: tap
        onTapped: button.clicked()
    }
}
