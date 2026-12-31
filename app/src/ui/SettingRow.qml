// SPDX-License-Identifier: MIT
//
// One row of Ajustes: a title, what it means or its state under it, and on the
// right one of: a value, a switch, a button, a check or a > that leads on. The
// whole row takes the tap. It owns no value: the page that uses it does.
import QtQuick

Rectangle {
    id: row

    required property string title
    property string subtitle: ""
    property string value: ""
    property bool switchable: false
    property bool checked: false      // the switch
    property string action: ""        // the button's label
    property bool marked: false       // a check: the chosen one
    property bool chevron: false
    readonly property bool tappable: switchable || action !== "" || chevron

    signal clicked()

    width: parent?.width ?? 0
    height: Math.max(64, texts.height + 20)
    radius: 26
    color: Theme.glass
    opacity: !enabled ? 0.5 : tap.pressed ? 0.8 : 1

    Column {
        id: texts
        anchors.left: parent.left
        anchors.leftMargin: 20
        anchors.right: end.left
        anchors.rightMargin: end.width > 0 ? 16 : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3
        Text {
            width: parent.width
            elide: Text.ElideRight
            text: row.title
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            visible: text !== ""
            wrapMode: Text.WordWrap
            text: row.subtitle
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
    }

    Row {
        id: end
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.verticalCenter: parent.verticalCenter
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== ""
            text: row.value
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textSm
        }
        Toggle { visible: row.switchable; checked: row.checked }
        Icon { visible: row.marked; name: "check"; size: 24 }
        Icon { visible: row.chevron; name: "chevron-right"; size: 22 }
        Rectangle {
            visible: row.action !== ""
            width: label.implicitWidth + 40
            height: 44
            radius: 22
            color: Theme.accent
            Text {
                id: label
                anchors.centerIn: parent
                text: row.action
                color: Theme.textOnAccent
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textSm
                font.weight: Font.DemiBold
            }
        }
    }

    TapHandler {
        id: tap
        enabled: row.tappable
        onTapped: row.clicked()
    }
}
