// SPDX-License-Identifier: MIT
//
// Reloj, as in the v2 design: the big clock and the date over the sharp photo
// (drawn by Main's Backdrop), and the glass weather widget at the bottom.
// Long-press toggles night mode (the quick panel has the proper switch).
import QtQuick
import QtQuick.Effects
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    signal weatherRequested()

    // Placed like the design (CSS line-height 0.82): Outfit's line box is
    // 1.26 em tall but its digits only 0.74 em, so the box would push the
    // date into the weather widget. Instead the digits' baseline and the
    // date's top sit at fixed heights, worked out from the font's metrics.
    // Without weather the pair moves down to stay centered.
    readonly property real shift: Weather.available ? 0 : 57

    // The time in the palette's accent. MultiEffect draws it with a soft
    // shadow (the text itself stays hidden: it is the effect's source). The
    // effect renders the text into a texture and blurs it only when the text
    // changes, once a minute; moving the page during a swipe reuses it.
    Text {
        id: time
        anchors.horizontalCenter: parent.horizontalCenter
        y: 309 + page.shift - baselineOffset
        visible: false
        text: Clock.time
        color: Theme.clockInk
        font.family: Theme.displayFamily
        font.pixelSize: Theme.clockSize
        font.weight: Theme.clockWeight
        font.variableAxes: ({ "wght": Theme.clockWeight })
        font.letterSpacing: -6
        // The default (distance fields) facets the curves at 280 px; the
        // curve rasterizer draws the real outlines. Costs more per pixel, but
        // it only runs when the effect redraws its texture.
        renderType: Text.CurveRendering
    }
    MultiEffect {
        anchors.fill: time
        source: time
        // One soft shadow approximates the design's two (2 px + 36 px).
        shadowEnabled: Theme.nightAmount < 1
        shadowColor: Theme.clockShadow
        blurMax: 48
        shadowBlur: 0.6
        shadowVerticalOffset: 4
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 335 + page.shift
        text: Clock.date
        color: Theme.mix(Theme.ink, Theme.inkSoft, Theme.nightAmount)
        opacity: 0.92
        font.family: Theme.fontFamily
        font.pixelSize: 26
        font.weight: Font.Medium
    }

    WeatherCard {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 88
        visible: Weather.available
        onActivated: page.weatherRequested()
    }

    TapHandler {
        onLongPressed: Theme.night = !Theme.night
    }
}
