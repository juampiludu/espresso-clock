// SPDX-License-Identifier: MIT
//
// Design tokens, from the "espresso-clock UI" design canvas. Every component
// reads its colors, type and spacing from here, so one change restyles the
// whole app through bindings:
//   - seedColor: later derived from the wallpaper photo (Stage 4.6);
//   - night: dim, low-contrast palette for the dark hours (Stage 4.9).
//
// Night mode is not a switch between two palettes: nightAmount animates from
// 0 to 1 (fadeMs) and every color is a mix of its day and night value, so the
// whole screen fades together.
pragma Singleton

import QtQuick

QtObject {
    id: theme

    // Inputs
    property color seedColor: "#9CC3FF"
    property bool night: false

    // 0 = day, 1 = night, animated whenever `night` changes.
    property real nightAmount: 0
    onNightChanged: {
        nightFade.to = night ? 1 : 0
        nightFade.restart()
    }
    readonly property NumberAnimation nightFade: NumberAnimation {
        target: theme
        property: "nightAmount"
        duration: theme.fadeMs
        easing.type: theme.fadeEasing
    }

    function mix(day, night, t) {
        return Qt.rgba(day.r + (night.r - day.r) * t,
                       day.g + (night.g - day.g) * t,
                       day.b + (night.b - day.b) * t,
                       day.a + (night.a - day.a) * t)
    }

    // Colors: day and night values, and the mixed value components use.
    readonly property color dayBackground: "#0E1117"
    readonly property color nightBackground: "#000000"
    readonly property color daySurface: "#181C24"
    readonly property color nightSurface: "#0A0C10"
    readonly property color daySurfaceRaised: "#222833"
    readonly property color nightSurfaceRaised: "#111318"
    readonly property color dayLine: "#262C37"
    readonly property color nightLine: "#14171C"
    readonly property color dayText: "#F4F6FA"
    readonly property color nightText: "#7E838C"
    readonly property color dayTextDim: "#A9B0BC"
    readonly property color nightTextDim: "#555A62"
    readonly property color dayTextOnAccent: "#0D1420"
    readonly property color nightTextOnAccent: "#B8BEC8"
    readonly property color dayDanger: "#FF9C8F"
    readonly property color nightDanger: "#7A3A33"

    readonly property color background: mix(dayBackground, nightBackground, nightAmount)
    readonly property color surface: mix(daySurface, nightSurface, nightAmount)
    readonly property color surfaceRaised: mix(daySurfaceRaised, nightSurfaceRaised, nightAmount)
    readonly property color line: mix(dayLine, nightLine, nightAmount)
    readonly property color text: mix(dayText, nightText, nightAmount)
    readonly property color textDim: mix(dayTextDim, nightTextDim, nightAmount)
    readonly property color accent: mix(seedColor, Qt.darker(seedColor, 2.2), nightAmount)
    // Not "onAccent": QML would read that name as the change handler of "accent".
    readonly property color textOnAccent: mix(dayTextOnAccent, nightTextOnAccent, nightAmount)
    readonly property color danger: mix(dayDanger, nightDanger, nightAmount)

    // Type. Outfit (bundled, OFL) for the big numbers, as in the design;
    // Inter (font-inter) for everything else.
    readonly property FontLoader outfit: FontLoader {
        source: Qt.resolvedUrl("fonts/Outfit-Variable.ttf")
    }
    readonly property string displayFamily: outfit.status === FontLoader.Ready ? outfit.name : "Inter"
    readonly property string fontFamily: "Inter"
    readonly property int textXs: 13
    readonly property int textSm: 15
    readonly property int textMd: 17
    readonly property int textLg: 20
    readonly property int textXl: 28
    // The big clock: thick and large, readable across the room.
    readonly property int clockSize: 210
    readonly property int clockWeight: Font.Medium

    // Shape and spacing
    readonly property int radiusCard: 24
    readonly property int spacing: 16
    readonly property int margin: 32

    // Motion: one duration and one curve for every transition, as in One UI.
    readonly property int animMs: 350
    readonly property int fadeMs: 280
    readonly property int easing: Easing.OutCubic   // movement
    readonly property int fadeEasing: Easing.InOutQuad // fades: even, no jump at the start
}
