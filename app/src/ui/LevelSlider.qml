// SPDX-License-Identifier: MIT
//
// A discrete slider (from..to in whole steps), for things like the 7 backlight
// levels. It does not own the value: it shows `value` and emits moved(v)
// while dragging; the owner decides (one-way data flow).
//
// MouseArea with preventStealing: the horizontal pager (a Flickable) would
// otherwise take over the horizontal drag and change the page.
import QtQuick

Item {
    id: slider

    property int from: 1
    property int to: 7
    property int value: 1
    readonly property bool pressed: area.pressed
    readonly property real fraction: (value - from) / Math.max(1, to - from)

    signal moved(int value)

    implicitHeight: 44

    function valueAt(px) {
        const usable = Math.max(1, width - handle.width)
        const f = Math.max(0, Math.min(1, (px - handle.width / 2) / usable))
        return Math.round(from + f * (to - from))
    }
    function update(px) {
        const v = valueAt(px)
        if (v !== value)
            moved(v)
    }

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 8
        radius: 4
        color: Theme.surfaceRaised
        Rectangle {
            width: handle.x + handle.width / 2
            height: parent.height
            radius: 4
            color: Theme.accent
        }
    }

    Rectangle {
        id: handle
        anchors.verticalCenter: parent.verticalCenter
        x: slider.fraction * (slider.width - width)
        width: 28
        height: 28
        radius: 14
        color: Theme.text
        Behavior on x { enabled: !area.pressed; NumberAnimation { duration: 120 } }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        preventStealing: true
        onPressed: mouse => slider.update(mouse.x)
        onPositionChanged: mouse => slider.update(mouse.x)
    }
}
