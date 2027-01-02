// SPDX-License-Identifier: MIT
//
// A notice at the top of the screen: an icon, two lines and one or two buttons.
// It sits above the quick panel's pull strip, so its buttons win over it.
// Whoever uses it decides when it is shown.
pragma ComponentBehavior: Bound
import QtQuick

Rectangle {
    id: pill

    property bool shown: false
    required property string icon
    property bool alarm: false // in the danger color
    required property string title
    property string subtitle: ""
    property string action: "Aceptar"
    property string secondAction: "" // empty: only one button

    signal accepted()
    signal secondAccepted()

    width: 620
    height: 76
    radius: height / 2
    color: Theme.noticeBackground
    border.color: Theme.glassLine
    border.width: 1
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

    // Takes every touch on the pill: none reaches the pull strip below.
    MouseArea { anchors.fill: parent }

    component Action: Rectangle {
        id: button
        property string text
        property bool filled: true
        signal clicked()
        anchors.verticalCenter: parent.verticalCenter
        width: label.implicitWidth + (filled ? 44 : 36)
        height: 52
        radius: 26
        color: filled ? Theme.accent : Theme.chip
        opacity: tap.pressed ? 0.8 : 1
        Text {
            id: label
            anchors.centerIn: parent
            text: button.text
            color: button.filled ? Theme.textOnAccent : Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textSm
            font.weight: Font.DemiBold
        }
        MouseArea {
            id: tap
            anchors.fill: parent
            enabled: pill.shown // not while it fades out
            onClicked: button.clicked()
        }
    }

    Rectangle {
        id: circle
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        width: 56
        height: 56
        radius: 28
        color: pill.alarm ? Theme.danger : Theme.accent
        Icon {
            anchors.centerIn: parent
            name: pill.icon
            size: 26
            color: pill.alarm ? Theme.textOnDanger : Theme.textOnAccent
        }
    }

    Column {
        anchors.left: circle.right
        anchors.leftMargin: 14
        anchors.right: buttons.left
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            elide: Text.ElideRight
            textFormat: Text.PlainText // people write some of them
            text: pill.title
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textMd
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: pill.subtitle
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        height: 52
        spacing: 10
        Action {
            objectName: "noticeSecond"
            visible: text !== ""
            text: pill.secondAction
            filled: false
            onClicked: pill.secondAccepted()
        }
        Action {
            objectName: "noticeDismiss" // found by tests/tst_app.cpp
            text: pill.action
            onClicked: pill.accepted()
        }
    }
}
