// SPDX-License-Identifier: MIT
//
// Design tokens, from the "espresso-clock UI" design canvas (v2, One UI 9
// style). Every component reads its colors, type and spacing from here, so one
// change restyles the whole app through bindings.
//
// Color system ("Sistema de color" on the canvas):
//   - The wallpaper suggests a color (Wallpaper.dominant); Palettes snaps it to
//     one of nine hand-tuned palettes. The raw photo color is never shown.
//   - Day: tinted glass over the photo; the accent marks what is active.
//   - Night: no photo, dim grey with a trace of the palette.
//
// Night mode is not a switch between two palettes: nightAmount animates from
// 0 to 1 (fadeMs) and every color is a mix of its day and night value, so the
// whole screen fades together. A new palette also fades in (paletteFade).
pragma Singleton

import QtQuick
import EspressoClock.System

QtObject {
    id: theme

    // Inputs, both saved: to change them, write to Preferences.
    // A palette id chosen in Settings; empty = "Automático" (the photo decides).
    readonly property string paletteChoice: Preferences.palette
    readonly property bool night: Preferences.night

    readonly property palette palette: paletteChoice !== "" ? Palettes.byId(paletteChoice)
        : Wallpaper.available || Wallpaper.hasDominant ? Palettes.pick(Wallpaper.dominant)
        : Palettes.byId("azul") // no photo at all: the default look of the design

    // The palette's colors, animated when the palette changes.
    property color paletteAccent: palette.accent
    property color paletteOnAccent: palette.onAccent
    property color paletteDeep: palette.deep
    property color paletteSlider: palette.slider
    onPaletteChanged: {
        paletteFade.stop()
        accentFade.to = palette.accent
        onAccentFade.to = palette.onAccent
        deepFade.to = palette.deep
        sliderFade.to = palette.slider
        paletteFade.start()
    }
    readonly property ParallelAnimation paletteFade: ParallelAnimation {
        ColorAnimation { id: accentFade; target: theme; property: "paletteAccent"; duration: theme.fadeMs * 2 }
        ColorAnimation { id: onAccentFade; target: theme; property: "paletteOnAccent"; duration: theme.fadeMs * 2 }
        ColorAnimation { id: deepFade; target: theme; property: "paletteDeep"; duration: theme.fadeMs * 2 }
        ColorAnimation { id: sliderFade; target: theme; property: "paletteSlider"; duration: theme.fadeMs * 2 }
    }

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

    // Starting at night is not a change: no fade from the day colors.
    Component.onCompleted: {
        nightFade.stop()
        nightAmount = night ? 1 : 0
    }

    function mix(day, night, t) {
        return Qt.rgba(day.r + (night.r - day.r) * t,
                       day.g + (night.g - day.g) * t,
                       day.b + (night.b - day.b) * t,
                       day.a + (night.a - day.a) * t)
    }
    function alpha(color, a) {
        return Qt.rgba(color.r, color.g, color.b, a)
    }

    // Colors. Day values come from the palette; night values are fixed greys.
    // mix() needs real colors: a string literal has no .r/.g/.b in JavaScript.
    readonly property color white: "#FFFFFF"
    readonly property color black: "#000000"
    readonly property color nightInk: "#8A8F98"
    readonly property color nightInkSoft: "#5C616A"
    readonly property color nightTextOnAccent: "#0B0D11"
    readonly property color nightIconBackground: "#15171B"
    readonly property color dayDanger: "#FFB4A8"
    readonly property color nightDanger: "#8C625C"
    readonly property color dayTextOnDanger: "#3A0E08"
    readonly property color nightNoticeBackground: "#111317"
    readonly property color nightAccent: mix(paletteAccent, nightInkSoft, 0.8)

    // Background where there is no photo (and the photo's tint).
    readonly property color base: mix(paletteDeep, black, nightAmount)
    // Text and icons.
    readonly property color ink: mix(white, nightInk, nightAmount)
    readonly property color inkSoft: mix(alpha(white, 0.78), nightInkSoft, nightAmount)
    // Glass cards and capsules, and their hairline.
    readonly property color glass: mix(alpha(paletteAccent, 0.14), alpha(white, 0.05), nightAmount)
    // Glass over the sharp photo (clock page widgets): darker, tinted with
    // the palette, so text stays legible on a busy photo.
    readonly property color glassStrong: mix(alpha(mix(paletteDeep, paletteAccent, 0.12), 0.55), alpha(white, 0.05), nightAmount)
    readonly property color glassLine: mix(alpha(paletteAccent, 0.24), alpha(white, 0.06), nightAmount)
    // Inactive round buttons, slider tracks.
    readonly property color chip: mix(alpha(paletteAccent, 0.20), alpha(white, 0.08), nightAmount)
    // Active and selected things, and what is drawn on them.
    readonly property color accent: mix(paletteAccent, nightAccent, nightAmount)
    // Slider fills: the palette's tertiary hue, dimmed at night as the accent.
    // The icon on them stays textOnAccent (tst_ui checks the contrast).
    readonly property color sliderFill: mix(paletteSlider, mix(paletteSlider, nightInkSoft, 0.8), nightAmount)
    // Not "onAccent": QML would read that name as the change handler of "accent".
    readonly property color textOnAccent: mix(paletteOnAccent, nightTextOnAccent, nightAmount)
    // The big clock (user, 2026-12-19; canvas "Propuesta · hora en color de
    // acento, con sombra"): the palette's accent by day, a dim version of it
    // at night. Its soft shadow is the palette's deep color, gone at night.
    readonly property color nightClockInk: mix(paletteAccent, nightInk, 0.55)
    readonly property color clockInk: mix(paletteAccent, nightClockInk, nightAmount)
    readonly property color clockShadow: alpha(mix(paletteDeep, black, 0.45), 0.7 * (1 - nightAmount))
    // Grab handles (quick panel).
    readonly property color handle: mix(alpha(white, 0.55), alpha(white, 0.15), nightAmount)
    // Darkening over the blurred photo so white text stays legible.
    readonly property color scrim: alpha(paletteDeep, 0.38)
    // Themed app icons.
    readonly property color iconBackground: mix(alpha(paletteDeep, 0.88), nightIconBackground, nightAmount)
    // Fixed meanings, the same with every palette: holidays and Sundays, and
    // dangerous actions waiting for confirmation (power off).
    readonly property color holiday: mix(dayDanger, nightDanger, nightAmount)
    readonly property color danger: mix(dayDanger, nightDanger, nightAmount)
    readonly property color textOnDanger: mix(dayTextOnDanger, nightTextOnAccent, nightAmount)
    // Notices over the clock (the discharge notice): nearly opaque, so they
    // read on any photo.
    // Behind a dialog (FrozenBlur): the blurred screen, darkened toward this.
    readonly property color dialogDim: mix(mix(paletteDeep, black, 0.35), black, nightAmount)
    readonly property real dialogDimAmount: 0.55 + 0.05 * nightAmount
    readonly property color noticeBackground: mix(alpha(mix(paletteDeep, black, 0.2), 0.92), nightNoticeBackground, nightAmount)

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
    readonly property int clockSize: 280
    // Outfit Black, the font's heaviest. Outfit is a variable font: set its
    // weight through font.variableAxes ("wght"), which Qt applies exactly;
    // font.weight alone may pick the font's default (thin) instance.
    readonly property int clockWeight: 900

    // Shape and spacing
    readonly property int radiusCard: 32
    readonly property int spacing: 14
    readonly property int margin: 30

    // Motion: one duration and one curve for every transition, as in One UI.
    readonly property int animMs: 350
    readonly property int fadeMs: 280
    readonly property int easing: Easing.OutCubic   // movement
    readonly property int fadeEasing: Easing.InOutQuad // fades: even, no jump at the start
}
