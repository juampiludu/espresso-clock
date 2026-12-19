// SPDX-License-Identifier: MIT
//
// The photo behind the whole app, as in the v2 design: sharp on the clock
// page, blurred behind the other tabs and the quick panel. `sharpness` (0..1)
// crossfades the two, so swiping away from the clock dissolves the photo into
// its blurred copy. In night mode the photo fades out and only `Theme.base`
// (black) is left.
//
// The blur is an interim trick until the photo pipeline (Stage 4.6) stores a
// proper pre-blurred copy: the photo is decoded at 48x28 pixels and the GPU
// stretches that tiny texture over the screen with bilinear filtering. It
// costs one small texture and one extra quad, and nothing is blurred live.
// Each layer turns invisible once its opacity reaches 0, so a hidden layer
// costs no GPU work.
import QtQuick
import EspressoClock.System

Rectangle {
    id: backdrop

    property real sharpness: 0
    readonly property real photoAmount: Wallpaper.available ? 1 - Theme.nightAmount : 0

    color: Theme.base

    // No photo: a faint glow of the accent fading into the background.
    Rectangle {
        anchors.fill: parent
        opacity: Wallpaper.available ? 0 : 1 - Theme.nightAmount
        visible: opacity > 0
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.alpha(Theme.accent, 0.16) }
            GradientStop { position: 0.7; color: "transparent" }
        }
    }

    Item {
        anchors.fill: parent
        opacity: backdrop.photoAmount
        visible: opacity > 0

        Image {
            id: blurred
            anchors.fill: parent
            source: Wallpaper.available ? Wallpaper.source : ""
            sourceSize: Qt.size(48, 28)
            fillMode: Image.PreserveAspectCrop
            smooth: true
            asynchronous: true
            visible: backdrop.sharpness < 1
        }
        // Flat scrim over the blurred photo, tinted with the palette.
        Rectangle {
            anchors.fill: parent
            visible: blurred.visible
            color: Theme.scrim
        }

        Item {
            anchors.fill: parent
            opacity: backdrop.sharpness
            visible: opacity > 0

            // Decoded once, off the GUI thread, at the screen size.
            Image {
                anchors.fill: parent
                source: Wallpaper.available ? Wallpaper.source : ""
                sourceSize: Qt.size(1024, 600)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
            // Darker at the top (status bar) and the bottom (weather, tabs) so
            // white text stays legible on any photo. Stage 4.6 tunes it per photo.
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.00; color: Theme.alpha(Theme.paletteDeep, 0.50) }
                    GradientStop { position: 0.32; color: Theme.alpha(Theme.paletteDeep, 0.08) }
                    GradientStop { position: 0.58; color: Theme.alpha(Theme.paletteDeep, 0.20) }
                    GradientStop { position: 1.00; color: Theme.alpha(Theme.paletteDeep, 0.70) }
                }
            }
        }
    }
}
