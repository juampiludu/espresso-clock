// SPDX-License-Identifier: MIT
//
// "Sistema": brightness, orientation, network, health numbers and power.
// It lives in the Apps tab for now; in Stage 4.7 it becomes one of the apps.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    // Set by Main.qml while this page is on screen: SystemInfo only polls then.
    property bool active: false

    Binding {
        target: SystemInfo
        property: "active"
        value: page.active
    }

    component Label: Text {
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textXs
        font.weight: Font.DemiBold
    }
    component Value: Text {
        color: Theme.text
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
        color: armed ? Theme.danger : tap.pressed ? Theme.surfaceRaised : Theme.background
        Behavior on color { ColorAnimation { duration: 150 } }

        Row {
            anchors.centerIn: parent
            spacing: 10
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: button.icon
                size: 22
                color: button.armed ? Theme.textOnAccent : Theme.text
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: button.armed ? "Tocá de nuevo" : button.label
                color: button.armed ? Theme.textOnAccent : Theme.text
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

    Text {
        id: title
        x: Theme.margin
        y: 50
        text: "Sistema"
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 30
        font.weight: Font.DemiBold
    }

    Grid {
        x: Theme.margin
        anchors.top: title.bottom
        anchors.topMargin: 14
        columns: 2
        spacing: 14
        readonly property int cardWidth: (page.width - 2 * Theme.margin - spacing) / 2

        // Screen: brightness and orientation
        Card {
            width: parent.cardWidth
            height: 178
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
                    LevelSlider {
                        width: parent.width - levelText.width - 14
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
                Label {
                    text: "ORIENTACIÓN: " + (!Orientation.available ? "SIN SENSOR"
                          : Orientation.upsideDown ? "INVERTIDA" : "NORMAL")
                }
                Label {
                    visible: Orientation.available
                    text: Orientation.vector + " m/s²"
                    font.weight: Font.Normal
                }
            }
        }

        // Network
        Card {
            width: parent.cardWidth
            height: 178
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
            height: 178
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
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "ALMACENAMIENTO"; value: SystemInfo.storageUsedGb.toFixed(1) + " / " + SystemInfo.storageTotalGb.toFixed(1) + " GB" }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "ENCENDIDA HACE"; value: SystemInfo.uptime }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "BATERÍA"; value: Battery.available ? Battery.level + " % · " + Battery.currentMa + " mA" : "—" }
                Stat { maxWidth: health.cellWidth; valueSize: Theme.textMd; label: "KERNEL"; value: SystemInfo.kernel }
            }
        }

        // Power
        Card {
            width: parent.cardWidth
            height: 178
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
