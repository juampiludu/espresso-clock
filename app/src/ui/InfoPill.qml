// SPDX-License-Identifier: MIT
//
// A glass pill with an icon circle, a title and a subtitle (Wi-Fi, battery,
// shortcuts in the quick panel). The circle shows the accent when `active`,
// the danger color when `alarm`.
import QtQuick

Rectangle {
    id: pill

    required property string icon
    required property string title
    property string subtitle: ""
    property bool active: false
    property bool alarm: false
    property bool deepCircle: false

    signal clicked()

    implicitHeight: 76
    radius: height / 2
    color: Theme.glass
    border.color: Theme.glassLine
    border.width: 1
    opacity: tap.pressed ? 0.8 : 1

    Rectangle {
        id: circle
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        width: pill.height - 20
        height: width
        radius: width / 2
        color: pill.alarm ? Theme.danger : pill.active ? Theme.accent
             : pill.deepCircle ? Theme.iconBackground : Theme.chip
        Icon {
            anchors.centerIn: parent
            name: pill.icon
            size: 26
            color: pill.alarm ? Theme.textOnDanger : pill.active ? Theme.textOnAccent : Theme.ink
        }
    }

    Column {
        anchors.left: circle.right
        anchors.leftMargin: 12
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: pill.title
            elide: Text.ElideRight
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textMd
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: pill.subtitle
            elide: Text.ElideRight
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textXs
        }
    }

    TapHandler {
        id: tap
        onTapped: pill.clicked()
    }
}
