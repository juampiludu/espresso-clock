// SPDX-License-Identifier: MIT
// A glass surface: translucent, tinted with the palette, with a hairline edge.
// Children are laid out by the user of the card.
import QtQuick

Rectangle {
    color: Theme.glass
    border.color: Theme.glassLine
    border.width: 1
    radius: Theme.radiusCard
}
