// SPDX-License-Identifier: MIT
//
// The power dialogs, as in the canvas page "Energía" (4.5b, step 5). Each
// mode asks in its own dialog: no card around it, the content floats over a
// still, blurred and dimmed picture of the screen (FrozenBlur).
//   apagar, reiniciar          one confirmation each;
//   menu                       a list, from a long press on the power button:
//                              apagar, reiniciar, avanzado;
//   avanzado                   a list: app, recovery, download.
// Each row of a list leads to its own dialog. Tapping outside the content, or
// Cancelar, closes it. `confirmed(mode)` tells Main what to do; the dialog only
// asks.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui

Item {
    id: dialog

    // What the blur shows. Not a parent of this.
    required property Item backdropSource
    // "" (closed), apagar, reiniciar, menu, avanzado, app, recovery or download.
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
                  body: "Si está enchufada, sigue cargando." },
        reiniciar: { icon: "restart", title: "¿Reiniciar la tablet?", verb: "Reiniciar",
                     body: "Tarda cerca de un minuto y el reloj vuelve solo." },
        app: { icon: "clock", title: "¿Reiniciar el reloj?", verb: "Reiniciar",
               body: "La tablet sigue encendida. Tarda unos segundos." },
        recovery: { icon: "wrench", title: "¿Abrir el modo de recuperación?", verb: "Reiniciar",
                    body: "Es para reparar la tablet. Para volver al reloj, tocá Reboot y después System." },
        download: { icon: "download", title: "¿Abrir el modo de descarga?", verb: "Reiniciar",
                    body: "Es para instalar el sistema desde una computadora. Para salir, mantené apretados Encendido y Bajar volumen." }
    })
    readonly property var lists: ({
        menu: [
            { mode: "apagar", icon: "power", title: "Apagar", subtitle: "Si está enchufada, sigue cargando", danger: true },
            { mode: "reiniciar", icon: "restart", title: "Reiniciar", subtitle: "Tarda cerca de un minuto" },
            { mode: "avanzado", icon: "more", title: "Más opciones de reinicio", subtitle: "Reloj, recuperación y descarga" }
        ],
        avanzado: [
            { mode: "app", icon: "clock", title: "Reiniciar el reloj", subtitle: "La tablet sigue encendida" },
            { mode: "recovery", icon: "wrench", title: "Modo de recuperación", subtitle: "Para reparar la tablet" },
            { mode: "download", icon: "download", title: "Modo de descarga", subtitle: "Para instalar el sistema desde una computadora" }
        ]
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
                PillButton {
                    width: (parent.width - parent.spacing) / 2
                    label: "Cancelar"
                    onClicked: dialog.cancel()
                }
                PillButton {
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
                text: dialog.drawn === "menu" ? "Apagar o reiniciar" : "Más opciones de reinicio"
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Repeater {
                model: dialog.lists[dialog.drawn] ?? []
                InfoPill {
                    required property var modelData
                    objectName: "option_" + modelData.mode
                    width: list.width
                    icon: modelData.icon
                    title: modelData.title
                    subtitle: modelData.subtitle
                    deepCircle: true
                    alarm: modelData.danger ?? false
                    chevron: true
                    onClicked: dialog.show(modelData.mode)
                }
            }
            Item {
                width: parent.width
                height: 62 // 6 more than the rows' gap above it
                PillButton {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    label: "Cancelar"
                    onClicked: dialog.cancel()
                }
            }
        }
    }
}
