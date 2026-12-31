// SPDX-License-Identifier: MIT
//
// The quick panel, as in the v2 design (One UI 9 style), pulled down from the
// top edge over everything else:
//   left:  Wi-Fi and battery pills, and a group of round buttons, each with
//          its name and its state;
//   right: brightness and night mode, power, shortcuts.
// The power buttons open PowerDialog, which asks before doing anything.
// White-ish (the accent) means active, translucent means inactive. Only what
// works is here (user, 2026-12-31): a control arrives with its feature.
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
    function close() { settle.to = 0; settle.restart(); powerDialog.cancel() }
    // Opens a power dialog: apagar, reiniciar or avanzado (see PowerDialog).
    function askPower(mode) { powerDialog.show(mode) }

    // When the photo changes by itself, or why it cannot be changed. Rounded
    // down: `now` is the start of the minute, up to 59 s behind.
    function nextPhotoIn(now) {
        if (Photos.status !== Photos.Ready)
            return Photos.status === Photos.Offline ? "No disponible" : ""
        if (Photos.rotating < 2)
            return Photos.count === 0 ? "Sin fotos" : "No hay otra"
        if (isNaN(Photos.next.getTime()))
            return "Cambiar"
        const minutes = Math.max(1, Math.floor((Photos.next - now) / 60000))
        return "En " + (minutes < 60 ? minutes + " min" : Math.round(minutes / 60) + " h")
    }

    // What the last tap on Clima did; forgotten when the panel closes.
    property string weatherNote: ""
    onIsOpenChanged: if (!isOpen) weatherNote = ""
    Connections {
        target: Weather
        function onRefreshed(ok) {
            if (panel.weatherNote !== "")
                panel.weatherNote = ok ? "Actualizado" : "No se pudo"
        }
    }

    NumberAnimation {
        id: settle
        target: panel
        property: "progress"
        duration: Theme.animMs
        easing.type: Theme.easing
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
            // translation is in scene coordinates, which the upside-down UI
            // inverts; measure the drag in the panel's own coordinates.
            onCentroidChanged: {
                if (!active)
                    return
                const now = panel.mapFromItem(null, centroid.scenePosition)
                const start = panel.mapFromItem(null, centroid.scenePressPosition)
                panel.progress = Math.max(0, Math.min(1, 1 + (now.y - start.y) / panel.dragDistance))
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

        // Time and date, and the settings button.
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
            IconButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "settings"
                flat: true
                onClicked: panel.appRequested("ajustes", "Ajustes", "settings")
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

            // Left: connectivity, battery and the round buttons.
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
                        icon: Battery.available ? Battery.tileIcon : "battery"
                        title: Battery.available ? Battery.level + " %" : "Batería"
                        subtitle: Battery.available ? Battery.summary : "No disponible"
                        active: Battery.available
                        alarm: Battery.available && Battery.alarm
                        onClicked: panel.appRequested("bateria", "Batería", "battery")
                    }
                }

                Card {
                    width: parent.width
                    height: 182 // ends level with the right column
                    radius: 40
                    Row {
                        id: buttons
                        anchors.centerIn: parent
                        width: parent.width - 32

                        LabeledButton {
                            objectName: "rotateToggle"
                            width: buttons.width / 4
                            icon: "rotate"
                            title: "Rotación"
                            subtitle: !Orientation.available ? "No disponible"
                                      : Preferences.autoRotate ? "Automática" : "Bloqueada"
                            enabled: Orientation.available
                            highlighted: Preferences.autoRotate
                            onClicked: {
                                // A lock keeps the screen as it is now, also after a restart.
                                Preferences.lockedUpsideDown = Orientation.upsideDown
                                Preferences.autoRotate = !Preferences.autoRotate
                            }
                        }
                        LabeledButton {
                            objectName: "nextPhoto"
                            width: buttons.width / 4
                            icon: "next-photo"
                            title: "Sig. foto"
                            subtitle: panel.nextPhotoIn(Clock.now)
                            enabled: Photos.status === Photos.Ready && Photos.rotating > 1
                            onClicked: Photos.showNext()
                        }
                        LabeledButton {
                            objectName: "refreshWeather"
                            width: buttons.width / 4
                            icon: "weather"
                            title: "Clima"
                            subtitle: panel.weatherNote || "Actualizar"
                            onClicked: {
                                panel.weatherNote = "Actualizando…"
                                Weather.refresh()
                            }
                        }
                        LabeledButton {
                            objectName: "screenOff"
                            width: buttons.width / 4
                            icon: "screen-off"
                            title: "Pantalla"
                            subtitle: Backlight.available ? "Apagar" : "No disponible"
                            enabled: Backlight.available
                            onClicked: {
                                panel.close() // the touch that wakes it finds the clock
                                Backlight.on = false
                            }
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
                        objectName: "nightToggle"
                        onClicked: Preferences.night = !Preferences.night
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
                            text: "Energía"
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.textMd
                            font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: Power.available ? "Apagar o reiniciar" : "No disponible"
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
                            objectName: "powerReboot"
                            icon: "restart"
                            size: 60
                            onClicked: panel.askPower("reiniciar")
                        }
                        IconButton {
                            objectName: "powerOff"
                            icon: "power"
                            size: 60
                            onClicked: panel.askPower("apagar")
                        }
                        IconButton {
                            objectName: "powerAdvanced"
                            icon: "more"
                            size: 60
                            onClicked: panel.askPower("avanzado")
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 14
                    InfoPill {
                        width: (parent.width - parent.spacing) / 2
                        objectName: "photosPill"
                        icon: "image"
                        title: "Fondos y fotos"
                        subtitle: Photos.status !== Photos.Ready ? ""
                                  : Photos.count === 1 ? "1 foto" : Photos.count + " fotos"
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

    // Over the sheet, not inside it: its blur takes a picture of the sheet.
    PowerDialog {
        id: powerDialog
        objectName: "powerDialog"
        anchors.fill: parent
        backdropSource: sheet
        onConfirmed: mode => {
            if (mode === "apagar")
                Power.powerOff()
            else if (mode === "reiniciar")
                Power.reboot()
            else if (mode === "app")
                Power.restartApp()
            else
                Power.rebootInto(mode) // recovery or download
        }
    }
}
