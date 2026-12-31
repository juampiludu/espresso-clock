// SPDX-License-Identifier: MIT
//
// Ajustes > Colores: the palette the photo suggests ("Automático"), or a fixed
// one. The choice is Preferences.palette; Theme follows it.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    id: section
    spacing: 10

    signal photosRequested()

    SettingLabel { text: "Color de la interfaz" }
    Rectangle {
        width: parent.width
        height: grid.height + 36
        radius: 26
        color: Theme.glass
        Grid {
            id: grid
            x: 16
            y: 18
            width: parent.width - 32
            columns: 5
            rowSpacing: 14
            Repeater {
                id: swatches
                readonly property var palettes: Palettes.list()
                model: [{ id: "", name: "Automático" }].concat(palettes)
                Item {
                    id: swatch
                    required property var modelData
                    readonly property bool chosen: Preferences.palette === modelData.id
                    objectName: "palette_" + modelData.id
                    width: grid.width / 5
                    height: 56 + 6 + name.height
                    opacity: (tap.pressed ? 0.75 : 1)

                    // The ring around the chosen one, with a gap.
                    Rectangle {
                        anchors.centerIn: circle
                        visible: swatch.chosen
                        width: 68
                        height: 68
                        radius: 34
                        color: "transparent"
                        border.width: 3
                        border.color: Theme.ink
                    }
                    Item {
                        id: circle
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 56
                        height: 56
                        // As the photos: a lit color would glare at night.
                        opacity: 1 - 0.4 * Theme.nightAmount
                        Rectangle {
                            anchors.fill: parent
                            visible: swatch.modelData.id !== ""
                            radius: 28
                            color: swatch.modelData.accent ?? "transparent"
                        }
                        // Automático: every accent, around the circle. Painted once.
                        Loader {
                            anchors.fill: parent
                            active: swatch.modelData.id === ""
                            sourceComponent: Canvas {
                                onPaint: {
                                    const context = getContext("2d")
                                    const wheel = context.createConicalGradient(28, 28, Math.PI / 2)
                                    const all = swatches.palettes.slice(0, -1) // not Grafito
                                    all.forEach((p, i) => wheel.addColorStop(i / all.length, p.accent))
                                    wheel.addColorStop(1, all[0].accent)
                                    context.fillStyle = wheel
                                    context.beginPath()
                                    context.arc(28, 28, 28, 0, 2 * Math.PI)
                                    context.fill()
                                }
                            }
                        }
                        Icon {
                            anchors.centerIn: parent
                            visible: swatch.chosen
                            name: "check"
                            size: 26
                            color: swatch.modelData.onAccent ?? swatches.palettes[0].onAccent
                        }
                    }
                    Text {
                        id: name
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        text: swatch.modelData.name
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    TapHandler {
                        id: tap
                        onTapped: Preferences.palette = swatch.modelData.id
                    }
                }
            }
        }
    }
    SettingRow {
        objectName: "settingPhotos"
        title: "Fondos y fotos"
        subtitle: Photos.summary
        chevron: true
        onClicked: section.photosRequested()
    }
}
