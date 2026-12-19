// SPDX-License-Identifier: MIT
//
// Glass capsule with the tabs, as in the design: the active tab widens into
// an accent pill with icon and label; the others show only their icon.
// It does not change the page itself: it emits selected(index) and the owner
// decides (one-way data flow: the state lives in one place).
pragma ComponentBehavior: Bound

import QtQuick

Rectangle {
    id: bar

    required property list<string> labels
    required property list<string> icons
    property int currentIndex: 0

    readonly property int inset: 6
    readonly property int idleWidth: 56
    readonly property int iconSize: 21

    signal selected(int index)

    width: row.width + 2 * inset
    height: 58
    radius: height / 2
    color: Theme.glass
    border.color: Theme.glassLine
    border.width: 1

    Row {
        id: row
        x: bar.inset
        y: bar.inset
        spacing: 4

        Repeater {
            model: bar.labels.length

            Rectangle {
                id: tab
                required property int index
                readonly property bool active: bar.currentIndex === index

                // Active: as wide as icon + label, with the idle padding on both sides.
                width: active ? bar.idleWidth + 8 + label.implicitWidth + 4 : bar.idleWidth
                height: bar.height - 2 * bar.inset
                radius: height / 2
                clip: true
                color: "transparent"
                Behavior on width { NumberAnimation { duration: Theme.animMs; easing.type: Theme.easing } }

                // The pill always uses the live accent (which fades with night
                // mode); only its opacity animates when the tab is selected.
                // A ColorAnimation here would restart on every frame of the
                // night fade and lag behind the rest of the screen.
                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    color: Theme.accent
                    opacity: tab.active ? 1 : 0
                    Behavior on opacity { NumberAnimation { duration: Theme.animMs } }
                }

                // Icon left-aligned at the position that centers it in an idle
                // tab; the label is revealed as the tab widens (clip).
                Row {
                    x: (bar.idleWidth - bar.iconSize) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: bar.icons[tab.index]
                        size: bar.iconSize
                        color: tab.active ? Theme.textOnAccent : Theme.ink
                    }
                    Text {
                        id: label
                        anchors.verticalCenter: parent.verticalCenter
                        text: bar.labels[tab.index]
                        color: Theme.textOnAccent
                        opacity: tab.active ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.animMs } }
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.textSm
                        font.weight: Font.DemiBold
                    }
                }

                TapHandler { onTapped: bar.selected(tab.index) }
            }
        }
    }
}
