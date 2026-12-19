// SPDX-License-Identifier: MIT
//
// Apps, as in the v2 design: the apps as themed icons (the palette's deep
// tone with an accent glyph, like One UI's themed icons) and three glass
// widgets with the system's health. Tapping an app asks Main to open it.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    // Set by Main.qml while this page is on screen: SystemInfo only polls then.
    property bool active: false

    signal appRequested(string id, string title, string icon)

    Binding {
        target: SystemInfo
        property: "active"
        value: page.active
    }

    component Caption: Text {
        color: Theme.inkSoft
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textXs
        font.weight: Font.DemiBold
    }
    component Big: Text {
        color: Theme.ink
        font.family: Theme.displayFamily
        font.pixelSize: 22
        font.weight: Font.Medium
    }
    component Bar: Rectangle {
        id: bar
        property real value: 0
        height: 10
        radius: 5
        color: Theme.chip
        Rectangle {
            width: Math.max(bar.height, bar.width * Math.max(0, Math.min(1, bar.value)))
            height: parent.height
            radius: parent.radius
            color: Theme.accent
        }
    }

    Item {
        anchors.fill: parent
        anchors.topMargin: 66
        anchors.bottomMargin: 92
        anchors.leftMargin: Theme.margin
        anchors.rightMargin: Theme.margin

        Grid {
            id: apps
            width: parent.width
            columns: 5
            rowSpacing: 18
            readonly property real cellWidth: width / 5

            Repeater {
                model: [
                    { id: "ajustes", title: "Ajustes", icon: "settings" },
                    { id: "fotos", title: "Fondos y fotos", icon: "image" },
                    { id: "pantalla", title: "Pantalla", icon: "sun" },
                    { id: "wifi", title: "Wi-Fi", icon: "wifi" },
                    { id: "bateria", title: "Batería", icon: "battery" },
                    { id: "hora", title: "Hora y fecha", icon: "clock" },
                    { id: "teclado", title: "Teclado", icon: "keyboard" },
                    { id: "terminal", title: "Terminal", icon: "terminal" },
                    { id: "sistema", title: "Sistema", icon: "info" },
                    { id: "energia", title: "Energía", icon: "power" },
                ]
                Column {
                    id: app
                    required property var modelData
                    width: apps.cellWidth
                    spacing: 8
                    opacity: tap.pressed ? 0.7 : 1
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 76
                        height: 76
                        radius: 26
                        color: Theme.iconBackground
                        Icon {
                            anchors.centerIn: parent
                            name: app.modelData.icon
                            size: 36
                            color: Theme.accent
                        }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: app.modelData.title
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.textSm
                        font.weight: Font.DemiBold
                    }
                    TapHandler {
                        id: tap
                        onTapped: page.appRequested(app.modelData.id, app.modelData.title, app.modelData.icon)
                    }
                }
            }
        }

        Row {
            id: widgets
            anchors.top: apps.bottom
            anchors.topMargin: 18
            anchors.bottom: parent.bottom
            width: parent.width
            spacing: Theme.spacing
            readonly property real unit: (width - 2 * spacing) / 3.8

            // CPU temperature: a ring that fills towards 90 °C.
            Card {
                width: widgets.unit
                height: parent.height
                radius: 34
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 20
                    spacing: 14
                    Ring {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 72
                        value: SystemInfo.cpuTemperature / 90
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Caption { text: "CPU" }
                        Big {
                            text: SystemInfo.cpuTemperature >= 0 ? SystemInfo.cpuTemperature + " °C" : "—"
                            font.pixelSize: 30
                        }
                        Caption {
                            text: SystemInfo.cpuTemperature >= 75 ? "Caliente" : SystemInfo.cpuTemperature >= 0 ? "Normal" : ""
                            font.weight: Font.Normal
                        }
                    }
                }
            }

            // Memory and storage.
            Card {
                width: widgets.unit * 1.5
                height: parent.height
                radius: 34
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 22
                    width: parent.width - 44
                    spacing: 16
                    Column {
                        width: parent.width
                        spacing: 7
                        Item {
                            width: parent.width
                            height: memLabel.height
                            Text { id: memLabel; text: "Memoria"; color: Theme.ink; font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold }
                            Text {
                                anchors.right: parent.right
                                text: SystemInfo.memoryUsedMb + " de " + SystemInfo.memoryTotalMb + " MB"
                                color: Theme.inkSoft; font.family: Theme.fontFamily; font.pixelSize: 14
                            }
                        }
                        Bar { width: parent.width; value: SystemInfo.memoryUsedMb / Math.max(1, SystemInfo.memoryTotalMb) }
                    }
                    Column {
                        width: parent.width
                        spacing: 7
                        Item {
                            width: parent.width
                            height: diskLabel.height
                            Text { id: diskLabel; text: "Almacenamiento"; color: Theme.ink; font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold }
                            Text {
                                anchors.right: parent.right
                                text: SystemInfo.storageUsedGb.toFixed(1).replace(".", ",") + " de "
                                      + SystemInfo.storageTotalGb.toFixed(1).replace(".", ",") + " GB"
                                color: Theme.inkSoft; font.family: Theme.fontFamily; font.pixelSize: 14
                            }
                        }
                        Bar { width: parent.width; value: SystemInfo.storageUsedGb / Math.max(0.1, SystemInfo.storageTotalGb) }
                    }
                }
            }

            // Network and uptime.
            Card {
                width: widgets.unit * 1.3
                height: parent.height
                radius: 34
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 20
                    spacing: 12
                    Row {
                        spacing: 12
                        Rectangle {
                            width: 40; height: 40; radius: 20
                            color: Network.connected ? Theme.accent : Theme.chip
                            Icon {
                                anchors.centerIn: parent
                                name: Network.connected ? "wifi" : "wifi-off"
                                size: 20
                                color: Network.connected ? Theme.textOnAccent : Theme.ink
                            }
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            Caption { text: "Dirección IP"; font.weight: Font.Normal }
                            Big { text: Network.connected && Network.address !== "" ? Network.address : "Sin conexión" }
                        }
                    }
                    Row {
                        spacing: 12
                        Rectangle {
                            width: 40; height: 40; radius: 20
                            color: Theme.chip
                            Icon { anchors.centerIn: parent; name: "power"; size: 20 }
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            Caption { text: "Encendida hace"; font.weight: Font.Normal }
                            Big { text: SystemInfo.uptime }
                        }
                    }
                }
            }
        }
    }
}
