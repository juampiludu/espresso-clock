// SPDX-License-Identifier: MIT
//
// The picture of a switch. It does not take taps nor own its value: the row
// that holds it does both, so the whole row is the target.
import QtQuick

Rectangle {
    id: toggle

    property bool checked: false
    property color onColor: Theme.accent
    property color onKnob: Theme.textOnAccent
    property color offColor: Theme.chip
    property color offKnob: Theme.ink

    width: 52
    height: 30
    radius: 15
    color: checked ? onColor : offColor

    Rectangle {
        x: toggle.checked ? 26 : 4
        anchors.verticalCenter: parent.verticalCenter
        width: 22
        height: 22
        radius: 11
        color: toggle.checked ? toggle.onKnob : toggle.offKnob
        Behavior on x { NumberAnimation { duration: 150; easing.type: Theme.easing } }
    }
}
