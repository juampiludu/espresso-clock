// SPDX-License-Identifier: MIT
//
// One UI's big pill slider: a glass pill that fills with the accent from the
// left, with an icon inside the fill. Discrete (from..to in whole steps), for
// things like the 7 backlight levels. It does not own the value: it shows
// `value` and emits moved(v) while dragging; the owner decides (one-way data
// flow).
//
// MouseArea with preventStealing: the horizontal pager (a Flickable) would
// otherwise take over the horizontal drag and change the page.
import QtQuick

Rectangle {
    id: slider

    property int from: 1
    property int to: 7
    property int value: 1
    property string icon: "sun"
    readonly property bool pressed: area.pressed
    readonly property real fraction: (value - from) / Math.max(1, to - from)

    signal moved(int value)

    implicitHeight: 76
    radius: height / 2
    color: Theme.glass
    border.color: Theme.glassLine
    border.width: 1
    clip: true

    function valueAt(px) {
        const usable = Math.max(1, width - height)
        const f = Math.max(0, Math.min(1, (px - height / 2) / usable))
        return Math.round(from + f * (to - from))
    }
    function update(px) {
        const v = valueAt(px)
        if (v !== value)
            moved(v)
    }

    // The fill: never narrower than a circle, so the icon always sits on it.
    Rectangle {
        height: parent.height
        width: parent.height + slider.fraction * (parent.width - parent.height)
        radius: height / 2
        color: Theme.sliderFill
        Behavior on width { enabled: !area.pressed; NumberAnimation { duration: 120 } }
    }

    Icon {
        x: (slider.height - size) / 2
        anchors.verticalCenter: parent.verticalCenter
        name: slider.icon
        size: 26
        color: Theme.textOnAccent
    }

    MouseArea {
        id: area
        anchors.fill: parent
        preventStealing: true
        onPressed: mouse => slider.update(mouse.x)
        onPositionChanged: mouse => slider.update(mouse.x)
    }
}
