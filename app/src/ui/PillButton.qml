// SPDX-License-Identifier: MIT
//
// A pill with a label and an optional icon before it. As wide as its content,
// unless a width is given.
import QtQuick

Rectangle {
    id: button

    property string label
    property string icon: ""
    property color ink: Theme.ink
    property int fontSize: 16
    property int padding: 24

    signal clicked()

    implicitWidth: content.implicitWidth + 2 * padding
    implicitHeight: 56
    radius: height / 2
    color: Theme.chip
    opacity: tap.pressed ? 0.75 : 1

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 10
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: button.icon !== ""
            name: button.icon !== "" ? button.icon : "check"
            size: 22
            color: button.ink
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: button.label
            color: button.ink
            font.family: Theme.fontFamily
            font.pixelSize: button.fontSize
            font.weight: Font.DemiBold
        }
    }

    TapHandler {
        id: tap
        onTapped: button.clicked()
    }
}
