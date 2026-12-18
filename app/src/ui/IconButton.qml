// SPDX-License-Identifier: MIT
// Round button with an icon. 48 px minimum, so it is easy to hit with a finger.
import QtQuick

Rectangle {
    id: button

    required property string icon
    property int size: 48
    property bool highlighted: false

    signal clicked()

    width: size
    height: size
    radius: size / 2
    color: highlighted ? Theme.accent : tap.pressed ? Theme.surfaceRaised : Theme.surface
    Behavior on color { ColorAnimation { duration: 150 } }

    Icon {
        anchors.centerIn: parent
        name: button.icon
        size: Math.round(button.size * 0.46)
        color: button.highlighted ? Theme.textOnAccent : Theme.text
    }

    TapHandler {
        id: tap
        onTapped: button.clicked()
    }
}
