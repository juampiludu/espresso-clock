// SPDX-License-Identifier: MIT
//
// What a section of Ajustes is about, on top of its rows: an icon in a circle
// (the accent when active, the danger color on alarm), the main fact and a
// line under it. `figure` is for numbers (the time, the battery), in Outfit.
import QtQuick

Item {
    id: header

    required property string icon
    required property string title
    property string subtitle: ""
    property bool figure: false
    property bool active: true
    property bool alarm: false

    width: parent?.width ?? 0
    height: 84

    Rectangle {
        id: circle
        x: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 64
        height: 64
        radius: 32
        color: header.alarm ? Theme.danger : header.active ? Theme.accent : Theme.chip
        Icon {
            anchors.centerIn: parent
            name: header.icon
            size: 30
            color: header.alarm ? Theme.textOnDanger : header.active ? Theme.textOnAccent : Theme.ink
        }
    }
    Column {
        anchors.left: circle.right
        anchors.leftMargin: 18
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            // CSS line-height 1.15: Outfit's own line is taller.
            height: header.figure ? 46 : implicitHeight
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: header.title
            color: Theme.ink
            font.family: header.figure ? Theme.displayFamily : Theme.fontFamily
            font.pixelSize: header.figure ? 40 : 24
            font.weight: Font.DemiBold
            font.variableAxes: header.figure ? ({ "wght": 600 }) : ({})
        }
        Text {
            width: parent.width
            visible: text !== ""
            elide: Text.ElideRight
            text: header.subtitle
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textSm
        }
    }
}
