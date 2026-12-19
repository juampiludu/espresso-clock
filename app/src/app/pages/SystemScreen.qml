// SPDX-License-Identifier: MIT
//
// The "Sistema" app (opened from Apps): brightness, network, health numbers
// and power. Main's app screen draws the title and the back button.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    component Label: Text {
        color: Theme.inkSoft
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textXs
        font.weight: Font.DemiBold
    }
    component Value: Text {
        color: Theme.ink
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textLg
        font.weight: Font.Medium
    }
    // A label over a value. maxWidth > 0 caps the width and elides long text;
    // otherwise the stat takes its natural width. (Binding the texts' width to
    // the Column's own width would be circular: a Column sizes from its
    // children.)
    component Stat: Column {
        id: stat
        required property string label
        required property string value
        property real maxWidth: -1
        property int valueSize: Theme.textLg
        spacing: 2
        Label {
            text: stat.label
            width: stat.maxWidth > 0 ? Math.min(implicitWidth, stat.maxWidth) : implicitWidth
            elide: Text.ElideRight
        }
        Value {
            text: stat.value
            font.pixelSize: stat.valueSize
            width: stat.maxWidth > 0 ? Math.min(implicitWidth, stat.maxWidth) : implicitWidth
            elide: Text.ElideRight
        }
    }

    // A power button that asks for a second tap within 3 s.
    component PowerButton: Rectangle {
        id: button
        required property string icon
        required property string label
        property bool armed: false
        signal confirmed()

        width: 180
        height: 56
        radius: height / 2
        color: armed ? Theme.danger : Theme.chip
        opacity: tap.pressed ? 0.8 : 1

        Row {
            anchors.centerIn: parent
            spacing: 10
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: button.icon
                size: 22
                color: button.armed ? Theme.textOnDanger : Theme.ink
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: button.armed ? "Tocá de nuevo" : button.label
                color: button.armed ? Theme.textOnDanger : Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textMd
                font.weight: Font.DemiBold
            }
        }
        Timer {
            running: button.armed
            interval: 3000
            onTriggered: button.armed = false
        }
        TapHandler {
            id: tap
            onTapped: {
                if (button.armed) {
                    button.armed = false
                    button.confirmed()
                } else {
                    button.armed = true
                }
            }
        }
    }

    Grid {
        x: Theme.margin
        y: 0
        columns: 2
        spacing: 14
        readonly property int cardWidth: (page.width - 2 * Theme.margin - spacing) / 2

        // Screen: brightness and orientation
        Card {
            width: parent.cardWidth
            height: 186
            Column {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 10
                Row {
                    spacing: 10
                    Icon { name: "sun"; size: 20; color: Theme.accent }
                    Label { text: "BRILLO"; anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    width: parent.width
                    spacing: 14
                    PillSlider {
                        width: parent.width - levelText.width - 14
                        height: 60
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: Backlight.available
                        from: 1
                        to: Math.max(1, Backlight.maximum)
                        value: Backlight.level
                        onMoved: v => Backlight.level = v
                    }
                    Value {
                        id: levelText
                        anchors.verticalCenter: parent.verticalCenter
                        text: Backlight.available ? Backlight.level + "/" + Backlight.maximum : "—"
                    }
                }
            }
        }

        // Network
        Card {
            width: parent.cardWidth
            height: 186
            Column {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 10
                Row {
                    spacing: 10
                    Icon { name: Network.connected ? "wifi" : "wifi-off"; size: 20; color: Theme.accent }
                    Label { text: "RED"; anchors.verticalCenter: parent.verticalCenter }
                }
                Value {
                    text: !Network.available ? "NetworkManager no disponible"
                          : Network.connected ? Network.ssid : "Sin conexión"
                    font.pixelSize: 24
                }
                Row {
                    spacing: 28
                    visible: Network.connected
                    Stat { label: "IP"; value: Network.address || "—" }
                    Stat { label: "SEÑAL"; value: Network.strength > 0 ? Network.strength + " %" : "—" }
                }
            }
        }

        // Health
        Card {
            width: parent.cardWidth
            height: 186
            Grid {
                id: health
                anchors.fill: parent
                anchors.margins: 20
                columns: 3
                rowSpacing: 18
                columnSpacing: 18
                readonly property real cellWidth: (width - 2 * columnSpacing) / 3
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "CPU"; value: SystemInfo.cpuTemperature >= 0 ? SystemInfo.cpuTemperature + " °C" : "—" }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "MEMORIA"; value: SystemInfo.memoryUsedMb + " / " + SystemInfo.memoryTotalMb + " MB" }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "ALMACENAMIENTO"; value: SystemInfo.storageUsedGb.toFixed(1).replace(".", ",") + " / " + SystemInfo.storageTotalGb.toFixed(1).replace(".", ",") + " GB" }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "ENCENDIDA HACE"; value: SystemInfo.uptime }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "BATERÍA"; value: Battery.available ? Battery.level + " %" : "—" }
            }
        }

        // Power
        Card {
            width: parent.cardWidth
            height: 186
            Column {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 18
                Row {
                    spacing: 10
                    Icon { name: "power"; size: 20; color: Theme.accent }
                    Label { text: "ENERGÍA"; anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    spacing: 14
                    enabled: Power.available
                    opacity: Power.available ? 1 : 0.4
                    PowerButton { icon: "power"; label: "Apagar"; onConfirmed: Power.powerOff() }
                    PowerButton { icon: "restart"; label: "Reiniciar"; onConfirmed: Power.reboot() }
                }
            }
        }
    }
}
