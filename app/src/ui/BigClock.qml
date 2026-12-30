// SPDX-License-Identifier: MIT
//
// The time in the palette's accent with a soft shadow, as on the clock page.
// Place it by its baseline: `y: wanted - baselineOffset`. Outfit's line box is
// much taller than its digits, so the box itself says little.
//
// MultiEffect draws the text with its shadow (the text stays hidden: it is the
// effect's source). It renders into a texture only when the text changes, once
// a minute; moving the item reuses it.
import QtQuick
import QtQuick.Effects
import EspressoClock.System

Item {
    id: clock

    property int size: Theme.clockSize
    property real letterSpacing: -6
    property color color: Theme.clockInk
    property color shadowColor: Theme.clockShadow
    property bool shadow: true

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight
    baselineOffset: label.baselineOffset

    Text {
        id: label
        visible: false
        text: Clock.time
        color: clock.color
        font.family: Theme.displayFamily
        font.pixelSize: clock.size
        font.weight: Theme.clockWeight
        font.variableAxes: ({ "wght": Theme.clockWeight })
        font.letterSpacing: clock.letterSpacing
        // The default (distance fields) facets the curves at 280 px; the
        // curve rasterizer draws the real outlines. Costs more per pixel, but
        // it only runs when the effect redraws its texture.
        renderType: Text.CurveRendering
    }
    MultiEffect {
        anchors.fill: label
        source: label
        // One soft shadow approximates the design's two (2 px + 36 px).
        shadowEnabled: clock.shadow
        shadowColor: clock.shadowColor
        blurMax: 48
        shadowBlur: 0.6
        shadowVerticalOffset: 4
    }
}
