// SPDX-License-Identifier: MIT
//
// Round button with an icon, as in One UI: the accent when active
// (`highlighted`), a translucent chip otherwise. `flat` drops the background
// (icon-only buttons in a header). 48 px minimum, easy to hit with a finger.
import QtQuick

Rectangle {
    id: button

    required property string icon
    property int size: 48
    property bool highlighted: false
    property bool flat: false
    property color activeColor: Theme.accent
    property color activeInk: Theme.textOnAccent

    signal clicked()

    width: size
    height: size
    radius: size / 2
    color: highlighted ? activeColor : flat ? "transparent" : Theme.chip
    opacity: enabled ? (tap.pressed ? 0.75 : 1) : 0.4

    Icon {
        anchors.centerIn: parent
        name: button.icon
        size: Math.round(button.size * 0.44)
        color: button.highlighted ? button.activeInk : Theme.ink
    }

    TapHandler {
        id: tap
        onTapped: button.clicked()
    }
}
