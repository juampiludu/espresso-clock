// SPDX-License-Identifier: MIT
//
// Pill-shaped tab bar. The highlighted pill slides to the selected tab.
// It does not change the page itself: it emits selected(index) and the owner
// decides (one-way data flow: state lives in one place).
pragma ComponentBehavior: Bound

import QtQuick

Rectangle {
    id: bar

    required property list<string> labels
    property int currentIndex: 0
    readonly property int tabWidth: 150
    readonly property int inset: 6

    signal selected(int index)

    width: labels.length * tabWidth + 2 * inset
    height: 56
    radius: height / 2
    color: Theme.surface

    Rectangle {
        y: bar.inset
        x: bar.inset + bar.currentIndex * bar.tabWidth
        width: bar.tabWidth
        height: bar.height - 2 * bar.inset
        radius: height / 2
        color: Theme.accent
        Behavior on x { NumberAnimation { duration: Theme.animMs; easing.type: Easing.OutCubic } }
    }

    Row {
        x: bar.inset
        y: bar.inset
        Repeater {
            model: bar.labels
            Item {
                id: tab
                required property string modelData
                required property int index
                width: bar.tabWidth
                height: bar.height - 2 * bar.inset
                Text {
                    anchors.centerIn: parent
                    text: tab.modelData
                    color: bar.currentIndex === tab.index ? Theme.textOnAccent : Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                TapHandler { onTapped: bar.selected(tab.index) }
            }
        }
    }
}
