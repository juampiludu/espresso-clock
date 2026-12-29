// SPDX-License-Identifier: MIT
//
// The photo behind the whole app, as in the v2 design: sharp on the clock
// page, blurred behind the other tabs and the quick panel. `sharpness` (0..1)
// crossfades the two, so swiping away from the clock dissolves the photo into
// its blurred copy. In night mode the photo fades out and only `Theme.base`
// (black) is left.
//
// The blurred copy comes from FrostProvider (C++): a strong Gaussian blur,
// stored with the photo and only enlarged here, on Qt's image loading thread,
// so the GPU draws a ready-made texture and nothing is blurred live.
// When the photo changes, both copies dissolve into the new ones (FadingImage).
// Each layer turns invisible once its opacity reaches 0, so a hidden layer
// costs no GPU work.
import QtQuick
import EspressoClock.System

Rectangle {
    id: backdrop

    property real sharpness: 0
    readonly property real photoAmount: Wallpaper.available ? 1 - Theme.nightAmount : 0

    // The photo's own darkening behind the clock, on top of the fixed gradient.
    // Both have the same tint, so they add up to one gradient: one layer to
    // draw instead of two.
    property real scrim: Wallpaper.scrim
    Behavior on scrim { NumberAnimation { duration: Theme.fadeMs * 2; easing.type: Theme.fadeEasing } }
    function veil(amount) {
        return Theme.alpha(Theme.paletteDeep, 1 - (1 - amount) * (1 - scrim))
    }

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

        FadingImage {
            id: blurred
            anchors.fill: parent
            source: !Wallpaper.available ? ""
                : Wallpaper.blurredPath !== "" ? "image://frost/ready/" + encodeURIComponent(Wallpaper.blurredPath)
                : "image://frost/photo/" + encodeURIComponent(Wallpaper.path)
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

            FadingImage {
                objectName: "photo" // found by tests/tst_app.cpp
                anchors.fill: parent
                source: Wallpaper.source
            }
            // Darker at the top (status bar) and the bottom (weather, tabs) so
            // white text stays legible on any photo.
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.00; color: backdrop.veil(0.50) }
                    GradientStop { position: 0.32; color: backdrop.veil(0.08) }
                    GradientStop { position: 0.58; color: backdrop.veil(0.20) }
                    GradientStop { position: 1.00; color: backdrop.veil(0.70) }
                }
            }
        }
    }
}
