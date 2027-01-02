// SPDX-License-Identifier: MIT
//
// A thin, faint bar that says where a list is and that there is more of it. It
// only shows; nothing to hold. Next to the list, not inside: the children of a
// Flickable move with it. Whoever uses it sets its x.
import QtQuick

Rectangle {
    id: mark

    required property Flickable view
    readonly property real ratio: view.visibleArea.heightRatio

    visible: view.visible && ratio < 0.999
    width: 4
    height: Math.max(28, view.height * ratio)
    y: view.y + (view.height - height) * Math.max(0, Math.min(1, view.visibleArea.yPosition / Math.max(0.001, 1 - ratio)))
    radius: 2
    color: Theme.ink
    opacity: 0.3
}
