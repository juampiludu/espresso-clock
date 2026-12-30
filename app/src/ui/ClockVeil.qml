// SPDX-License-Identifier: MIT
//
// What darkens a photo behind the clock: a gradient, stronger at the top
// (status bar) and the bottom (weather, tabs), plus the photo's own `scrim`
// (PhotoRender::scrimFor). Both have the same tint, so they add up to one
// gradient: one layer to draw instead of two.
import QtQuick

Rectangle {
    id: veil

    property color tint: Theme.paletteDeep
    property real scrim: 0

    function shade(amount) {
        return Theme.alpha(tint, 1 - (1 - amount) * (1 - scrim))
    }

    gradient: Gradient {
        GradientStop { position: 0.00; color: veil.shade(0.50) }
        GradientStop { position: 0.32; color: veil.shade(0.08) }
        GradientStop { position: 0.58; color: veil.shade(0.20) }
        GradientStop { position: 1.00; color: veil.shade(0.70) }
    }
}
