// SPDX-License-Identifier: MIT
//
// Main page, as in the design: the photo full screen behind a scrim, the big
// clock and the date, and the weather strip at the bottom. In night mode the
// photo goes away and everything dims. Long-press toggles night mode until
// the quick panel (Stage 4.7) has a proper switch.
//
// The photo, the scrim and the fallback glow fade in and out (Theme.fadeMs)
// instead of popping. Each layer is made invisible once its opacity reaches 0,
// so a hidden photo costs no GPU work at all.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    readonly property bool showPhoto: Wallpaper.available && !Theme.night

    // The photo. Decoded once, off the GUI thread, at the screen size. It
    // stays loaded in night mode, so fading it back in is instant.
    Image {
        id: photo
        anchors.fill: parent
        opacity: page.showPhoto ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
        source: Wallpaper.available ? Wallpaper.source : ""
        sourceSize: Qt.size(1024, 600)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }

    // No photo yet: a faint glow of the accent color, fading into the background.
    Rectangle {
        anchors.fill: parent
        opacity: !Wallpaper.available && !Theme.night ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.tint(Theme.background, Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.10)) }
            GradientStop { position: 1.0; color: Theme.background }
        }
    }

    // Scrim: darker at the top (status bar) and the bottom (weather, tabs) so
    // white text stays legible on any photo. Stage 4.6 tunes it per photo.
    Rectangle {
        anchors.fill: parent
        opacity: page.showPhoto ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
        gradient: Gradient {
            GradientStop { position: 0.00; color: Qt.rgba(0.02, 0.03, 0.05, 0.45) }
            GradientStop { position: 0.35; color: Qt.rgba(0.02, 0.03, 0.05, 0.10) }
            GradientStop { position: 0.60; color: Qt.rgba(0.02, 0.03, 0.05, 0.25) }
            GradientStop { position: 1.00; color: Qt.rgba(0.02, 0.03, 0.05, 0.78) }
        }
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: Weather.available ? -68 : -20
        spacing: 2

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.time
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: Theme.clockSize
            font.weight: Theme.clockWeight
            font.letterSpacing: -4
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Clock.date
            color: Theme.mix(Theme.text, Theme.textDim, Theme.nightAmount)
            opacity: 0.92
            font.family: Theme.fontFamily
            font.pixelSize: 26
            font.weight: Font.Medium
        }
    }

    WeatherStrip {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 90
        visible: Weather.available
        overPhoto: photo.opacity
    }

    TapHandler {
        onLongPressed: Theme.night = !Theme.night
    }
}
