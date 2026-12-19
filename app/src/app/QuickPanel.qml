// SPDX-License-Identifier: MIT
//
// The quick panel, as in the v2 design (One UI 9 style), pulled down from the
// top edge over everything else:
//   left:  Wi-Fi and battery pills, and a group of round toggles;
//   right: brightness and night mode, power, shortcuts.
// White-ish (the accent) means active, translucent means inactive. Toggles
// that a later stage provides are shown dimmed and do nothing yet.
//
// `progress` goes 0 (closed) .. 1 (open). Dragging the top strip down (or
// tapping it) opens the panel; dragging it up or tapping the bottom handle
// closes it. When released halfway, it settles open or closed.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: panel

    property real progress: 0
    readonly property bool isOpen: progress > 0

    // Asks Main to open an app (Wi-Fi, Sistema, ...).
    signal appRequested(string id, string title, string icon)

    function open() { settle.to = 1; settle.restart() }
    function close() { settle.to = 0; settle.restart(); armed = "" }

    NumberAnimation {
        id: settle
        target: panel
        property: "progress"
        duration: Theme.animMs
        easing.type: Theme.easing
    }

    // Power actions wait for a second tap within 3 s: "off" or "reboot".
    property string armed: ""
    Timer {
        running: panel.armed !== ""
        interval: 3000
        onTriggered: panel.armed = ""
    }
    function powerTap(action) {
        if (armed === action) {
            armed = ""
            if (action === "off")
                Power.powerOff()
            else
                Power.reboot()
        } else {
            armed = action
        }
    }

    readonly property real dragDistance: height * 0.6

    // The strip along the top edge that pulls the panel down (closed state):
    // the whole status bar. A MouseArea, not a DragHandler: it accepts the
    // press at once (and preventStealing keeps it), so the pager underneath
    // never sees this touch and cannot turn a slightly diagonal pull into a
    // page swipe. A press that barely moves counts as a tap and opens.
    MouseArea {
        width: parent.width
        height: 56
        enabled: !panel.isOpen
        preventStealing: true
        property real startY: 0
        property bool moved: false
        onPressed: mouse => {
            startY = mouse.y
            moved = false
            settle.stop()
        }
        onPositionChanged: mouse => {
            const dy = mouse.y - startY
            if (Math.abs(dy) > 8)
                moved = true
            if (moved)
                panel.progress = Math.max(0, Math.min(1, dy / panel.dragDistance))
        }
        onReleased: !moved || panel.progress > 0.25 ? panel.open() : panel.close()
        onCanceled: panel.close()
    }

    Item {
        id: sheet
        width: parent.width
        height: parent.height
        y: -40 * (1 - panel.progress)
        opacity: panel.progress
        visible: opacity > 0

        Backdrop { anchors.fill: parent; sharpness: 0 }

        // Eats every touch that the controls do not take, so nothing reaches
        // the page underneath; dragging up closes.
        MouseArea { anchors.fill: parent }
        DragHandler {
            target: null
            xAxis.enabled: false
            onTranslationChanged: {
                if (active)
                    panel.progress = Math.max(0, Math.min(1, 1 + translation.y / panel.dragDistance))
            }
            onActiveChanged: {
                if (!active)
                    panel.progress < 0.75 ? panel.close() : panel.open()
                else
                    settle.stop()
            }
        }

        StatusBar {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 10
            anchors.leftMargin: 28
            anchors.rightMargin: 28
            showTime: false
            showHandle: false
            place: ""
        }

        // Time and date, and the header buttons.
        Item {
            id: header
            x: 28
            y: 50
            width: parent.width - 56
            height: 64
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 14
                Text {
                    anchors.baseline: date.baseline
                    text: Clock.time
                    color: Theme.ink
                    font.family: Theme.displayFamily
                    font.pixelSize: 46
                    font.weight: Font.Medium
                    font.letterSpacing: -1
                }
                Text {
                    id: date
                    anchors.verticalCenter: parent.verticalCenter
                    text: Clock.date
                    color: Theme.inkSoft
                    font.family: Theme.fontFamily
                    font.pixelSize: 19
                    font.weight: Font.Medium
                }
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                // Edit the panel: Stage 4.7.
                IconButton { icon: "edit"; flat: true; enabled: false }
                IconButton { icon: "power"; flat: true; onClicked: panel.powerTap("off") }
                IconButton {
                    icon: "settings"
                    flat: true
                    onClicked: panel.appRequested("ajustes", "Ajustes", "settings")
                }
            }
        }

        Row {
            id: columns
            x: 28
            anchors.top: header.bottom
            anchors.bottom: closeHandle.top
            width: parent.width - 56
            spacing: 18
            readonly property real columnWidth: (width - spacing) / 2

            // Left: connectivity, battery and the toggles.
            Column {
                width: columns.columnWidth
                anchors.verticalCenter: parent.verticalCenter
                spacing: 14

                Row {
                    width: parent.width
                    spacing: 14
                    InfoPill {
                        width: (parent.width - parent.spacing) / 2
                        icon: Network.connected ? "wifi" : "wifi-off"
                        title: "Wi-Fi"
                        subtitle: !Network.available ? "No disponible"
                                  : Network.connected ? Network.ssid : "Sin conexión"
                        active: Network.connected
                        onClicked: panel.appRequested("wifi", "Wi-Fi", "wifi")
                    }
                    InfoPill {
                        width: (parent.width - parent.spacing) / 2
                        icon: "battery"
                        title: Battery.available ? Battery.level + " %" : "Batería"
                        subtitle: !Battery.available ? "No disponible"
                                  : Battery.state === Battery.Charging ? "Batería · cargando"
                                  : Battery.state === Battery.Discharging ? "Batería · descargando"
                                  : "Batería · conectada"
                        active: Battery.available
                        onClicked: panel.appRequested("bateria", "Batería", "battery")
                    }
                }

                Card {
                    width: parent.width
                    height: 186
                    radius: 40
                    Grid {
                        anchors.centerIn: parent
                        columns: 4
                        rowSpacing: 16
                        columnSpacing: (parent.width - 40 - 4 * 66) / 3

                        // Live: rotation lock and weather refresh.
                        IconButton {
                            icon: "rotate"
                            size: 66
                            enabled: Orientation.available
                            highlighted: Orientation.enabled
                            onClicked: Orientation.enabled = !Orientation.enabled
                        }
                        // Always-on and power saving: Stage 4.9.
                        IconButton { icon: "clock"; size: 66; enabled: false; highlighted: true }
                        IconButton { icon: "saver"; size: 66; enabled: false }
                        // Photo slideshow: Stage 4.6.
                        IconButton { icon: "image"; size: 66; enabled: false }
                        IconButton {
                            icon: "weather"
                            size: 66
                            onClicked: Weather.refresh()
                        }
                        // Touch lock: later.
                        IconButton { icon: "lock"; size: 66; enabled: false }
                        // Keyboard and terminal: Stage 4.8 (they open their placeholders).
                        IconButton {
                            icon: "keyboard"
                            size: 66
                            onClicked: panel.appRequested("teclado", "Teclado", "keyboard")
                        }
                        IconButton {
                            icon: "terminal"
                            size: 66
                            onClicked: panel.appRequested("terminal", "Terminal", "terminal")
                        }
                    }
                }
            }

            // Right: brightness, night, power, shortcuts.
            Column {
                width: columns.columnWidth
                anchors.verticalCenter: parent.verticalCenter
                spacing: 14

                Row {
                    width: parent.width
                    spacing: 14
                    PillSlider {
                        width: parent.width - 76 - parent.spacing
                        height: 76
                        enabled: Backlight.available
                        from: 1
                        to: Math.max(1, Backlight.maximum)
                        value: Backlight.level
                        onMoved: v => Backlight.level = v
                    }
                    IconButton {
                        icon: "moon"
                        size: 76
                        highlighted: Theme.night
                        onClicked: Theme.night = !Theme.night
                    }
                }

                Card {
                    width: parent.width
                    height: 92
                    radius: 46
                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: 26
                        anchors.right: powerButtons.left
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: panel.armed === "off" ? "Tocá de nuevo para apagar"
                                  : panel.armed === "reboot" ? "Tocá de nuevo para reiniciar"
                                  : "Energía"
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.textMd
                            font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: panel.armed !== "" ? "O esperá para cancelar"
                                  : Power.available ? "Apagar o reiniciar la tablet" : "logind no disponible"
                            color: Theme.inkSoft
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.textXs
                        }
                    }
                    Row {
                        id: powerButtons
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 14
                        enabled: Power.available
                        IconButton {
                            icon: "restart"
                            size: 60
                            highlighted: panel.armed === "reboot"
                            activeColor: Theme.danger
                            activeInk: Theme.textOnDanger
                            onClicked: panel.powerTap("reboot")
                        }
                        IconButton {
                            icon: "power"
                            size: 60
                            highlighted: panel.armed === "off"
                            activeColor: Theme.danger
                            activeInk: Theme.textOnDanger
                            onClicked: panel.powerTap("off")
                        }
                        IconButton {
                            icon: "more"
                            size: 60
                            onClicked: panel.appRequested("sistema", "Sistema", "info")
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 14
                    InfoPill {
                        width: (parent.width - parent.spacing) / 2
                        icon: "image"
                        title: "Fondos y fotos"
                        subtitle: "Etapa 4.6"
                        deepCircle: true
                        onClicked: panel.appRequested("fotos", "Fondos y fotos", "image")
                    }
                    InfoPill {
                        width: (parent.width - parent.spacing) / 2
                        icon: "info"
                        title: "Sistema"
                        subtitle: (SystemInfo.cpuTemperature >= 0 ? "CPU " + SystemInfo.cpuTemperature + " °C · " : "")
                                  + SystemInfo.memoryUsedMb + " MB"
                        deepCircle: true
                        onClicked: panel.appRequested("sistema", "Sistema", "info")
                    }
                }
            }
        }

        // Bottom handle: tap (or drag up anywhere) to close.
        Item {
            id: closeHandle
            anchors.bottom: parent.bottom
            width: parent.width
            height: 30
            Rectangle {
                anchors.centerIn: parent
                width: 120
                height: 5
                radius: 2.5
                color: Theme.handle
            }
            TapHandler { onTapped: panel.close() }
        }
    }
}
