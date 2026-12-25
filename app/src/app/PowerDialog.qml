// SPDX-License-Identifier: MIT
//
// The power dialogs, as in the canvas page "Energía" (4.5b, step 5). Each
// mode asks in its own dialog: no card around it, the content floats over a
// still, blurred and dimmed picture of the quick panel (FrozenBlur).
//   apagar, reiniciar          one confirmation each;
//   avanzado                   a list: app, recovery, download, each leading
//                              to its own confirmation.
// Tapping outside the content, or Cancelar, closes it. `confirmed(mode)`
// tells the panel what to do; the dialog only asks.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui

Item {
    id: dialog

    // What the blur shows (the quick panel's sheet). Not a parent of this.
    required property Item backdropSource
    // "" (closed), apagar, reiniciar, avanzado, app, recovery or download.
    property string mode: ""
    readonly property bool shown: mode !== ""

    signal confirmed(string mode)

    function show(m) { mode = m }
    function cancel() { mode = "" }

    // What is drawn: the last mode, kept while the dialog fades out.
    property string drawn: ""
    onModeChanged: if (mode !== "") drawn = mode

    property real fade: shown ? 1 : 0
    Behavior on fade { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
    // Shown at once, not on the fade's first frame: an early tap must not
    // fall through to the panel.
    visible: shown || fade > 0

    readonly property var confirmations: ({
        apagar: { icon: "power", title: "¿Apagar la tablet?", danger: true, verb: "Apagar",
                  body: "Si está enchufada, se queda cargando con la pantalla apagada." },
        reiniciar: { icon: "restart", title: "¿Reiniciar la tablet?", verb: "Reiniciar",
                     body: "Tarda alrededor de un minuto. El reloj vuelve solo." },
        app: { icon: "clock", title: "¿Reiniciar el reloj?", verb: "Reiniciar",
               body: "Solo se reinicia la app: la tablet sigue encendida. Tarda unos segundos." },
        recovery: { icon: "wrench", title: "¿Reiniciar en modo recovery?", verb: "Reiniciar",
                    body: "Arranca TWRP, para mantenimiento. Para volver, elegí Reboot y después System." },
        download: { icon: "download", title: "¿Reiniciar en modo download?", verb: "Reiniciar",
                    body: "Para flashear desde la PC con Heimdall. Para salir, mantené Encendido y Vol− unos segundos." }
    })
    readonly property var current: confirmations[drawn] ?? null

    // The still picture: made when the dialog appears, dropped when it is gone.
    Loader {
        anchors.fill: parent
        active: dialog.visible
        sourceComponent: FrozenBlur {
            source: dialog.backdropSource
            opacity: dialog.fade
            covering: dialog.fade === 1
        }
    }

    // A tap outside the content cancels; nothing reaches the panel below.
    MouseArea {
        anchors.fill: parent
        enabled: dialog.shown
        onClicked: dialog.cancel()
    }

    component DialogButton: Rectangle {
        id: button
        required property string label
        property color ink: Theme.ink
        signal clicked()
        height: 56
        radius: 28
        color: Theme.chip
        opacity: tap.pressed ? 0.75 : 1
        Text {
            anchors.centerIn: parent
            text: button.label
            color: button.ink
            font.family: Theme.fontFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
        TapHandler {
            id: tap
            onTapped: button.clicked()
        }
    }

    Item {
        anchors.centerIn: parent
        width: dialog.current ? 484 : 464
        height: dialog.current ? confirmation.height : list.height
        opacity: dialog.fade
        // Taps between the buttons keep the dialog open.
        MouseArea { anchors.fill: parent; enabled: dialog.shown }

        Column {
            id: confirmation
            visible: dialog.current !== null
            width: parent.width

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 64
                height: 64
                radius: 32
                color: dialog.current?.danger ? Theme.danger : Theme.accent
                Icon {
                    anchors.centerIn: parent
                    name: dialog.current?.icon ?? "power"
                    size: 30
                    color: dialog.current?.danger ? Theme.textOnDanger : Theme.textOnAccent
                }
            }
            Item { width: 1; height: 14 }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: dialog.current?.title ?? ""
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Item { width: 1; height: 10 }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                // CSS line-height 1.45 at 15 px; Qt's proportional mode would
                // scale the font's own line height instead.
                lineHeightMode: Text.FixedHeight
                lineHeight: 22
                text: dialog.current?.body ?? ""
                color: Theme.inkSoft
                font.family: Theme.fontFamily
                font.pixelSize: 15
            }
            Item { width: 1; height: 22 }
            Row {
                width: parent.width
                spacing: 12
                DialogButton {
                    width: (parent.width - parent.spacing) / 2
                    label: "Cancelar"
                    onClicked: dialog.cancel()
                }
                DialogButton {
                    objectName: "dialogConfirm"
                    width: (parent.width - parent.spacing) / 2
                    label: dialog.current?.verb ?? ""
                    color: dialog.current?.danger ? Theme.danger : Theme.accent
                    ink: dialog.current?.danger ? Theme.textOnDanger : Theme.textOnAccent
                    onClicked: {
                        const m = dialog.mode
                        dialog.cancel()
                        dialog.confirmed(m)
                    }
                }
            }
        }

        Column {
            id: list
            visible: dialog.current === null
            width: parent.width
            spacing: 10

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                bottomPadding: 6
                text: "Reinicio avanzado"
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Repeater {
                model: [
                    { mode: "app", icon: "clock", title: "Reiniciar el reloj", subtitle: "Solo la app, unos segundos" },
                    { mode: "recovery", icon: "wrench", title: "Modo recovery", subtitle: "TWRP, para mantenimiento" },
                    { mode: "download", icon: "download", title: "Modo download", subtitle: "Para flashear desde la PC" }
                ]
                InfoPill {
                    required property var modelData
                    objectName: "advanced_" + modelData.mode
                    width: list.width
                    icon: modelData.icon
                    title: modelData.title
                    subtitle: modelData.subtitle
                    deepCircle: true
                    chevron: true
                    onClicked: dialog.show(modelData.mode)
                }
            }
            Item {
                width: parent.width
                height: 62 // 6 more than the rows' gap above it
                DialogButton {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    label: "Cancelar"
                    onClicked: dialog.cancel()
                }
            }
        }
    }
}
