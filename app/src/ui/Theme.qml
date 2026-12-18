// SPDX-License-Identifier: MIT
//
// Design tokens, from the "espresso-clock UI" design canvas. Every component
// reads its colors, type and spacing from here, so one change restyles the
// whole app through bindings:
//   - seedColor: later derived from the wallpaper photo (Stage 4.6);
//   - night: dim, low-contrast palette for the dark hours (Stage 4.9).
pragma Singleton

import QtQuick

QtObject {
    id: theme

    // Inputs
    property color seedColor: "#9CC3FF"
    property bool night: false

    // Colors (derived)
    readonly property color background: night ? "#000000" : "#0E1117"
    readonly property color surface: night ? "#0A0C10" : "#181C24"
    readonly property color surfaceRaised: night ? "#111318" : "#222833"
    readonly property color line: night ? "#14171C" : "#262C37"
    readonly property color text: night ? "#7E838C" : "#F4F6FA"
    readonly property color textDim: night ? "#555A62" : "#A9B0BC"
    readonly property color accent: night ? Qt.darker(seedColor, 2.2) : seedColor
    // Not "onAccent": QML would read that name as the change handler of "accent".
    readonly property color textOnAccent: night ? "#B8BEC8" : "#0D1420"
    readonly property color danger: night ? "#7A3A33" : "#FF9C8F"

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
    readonly property int easing: Easing.OutCubic
}
