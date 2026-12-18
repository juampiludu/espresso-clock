// SPDX-License-Identifier: MIT
//
// Design tokens, from the "espresso-clock UI" design canvas. Every component
// reads its colors, type and spacing from here, so changing the accent
// (later derived from the wallpaper photo) restyles the whole app through
// bindings.
pragma Singleton

import QtQuick

QtObject {
    // Colors
    readonly property color background: "#0E1117"
    readonly property color surface: "#181C24"
    readonly property color text: "#F4F6FA"
    readonly property color textDim: "#A9B0BC"
    readonly property color textOnAccent: "#0D1420"  // not "onAccent": QML would read it as the handler of "accent"
    readonly property color danger: "#FF9C8F"
    property color accent: "#9CC3FF"

    // Type. The design uses Outfit for numbers; Inter is what the tablet has
    // installed for now (font-inter).
    readonly property string fontFamily: "Inter"
    readonly property string displayFamily: "Inter"

    // Shape and spacing
    readonly property int radiusCard: 24
    readonly property int spacing: 16
    readonly property int margin: 32

    // Motion: one duration for every transition, as in One UI.
    readonly property int animMs: 350
}
