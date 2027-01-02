// SPDX-License-Identifier: MIT
//
// "Agregar fotos y eventos": how to open the web page from another device; it
// is the same one for both. The QR code has the current IP address, not the
// name: some phones cannot look up .local names. It follows the address when it
// changes.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: view

    property string path: "" // where in the page the code leads
    readonly property string address: Network.connected ? Network.address : ""
    readonly property bool receiving: Photos.receivingOf > 0

    component Label: Text {
        color: Theme.ink
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textSm
    }
    component Step: Row {
        id: step
        required property int number
        required property string title
        required property string hint
        spacing: 16
        Rectangle {
            width: 48
            height: 48
            radius: 24
            color: Theme.accent
            Text {
                anchors.centerIn: parent
                text: step.number
                color: Theme.textOnAccent
                font.family: Theme.displayFamily
                font.pixelSize: 24
                font.variableAxes: ({ "wght": 600 })
            }
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Label { text: step.title; font.pixelSize: Theme.textLg; font.weight: Font.DemiBold }
            Label { text: step.hint; color: Theme.inkSoft }
        }
    }

    // White also at night: a dim code is hard to read for a camera.
    Rectangle {
        id: card
        x: 50
        anchors.verticalCenter: parent.verticalCenter
        width: 380
        height: 380
        radius: 40
        color: view.address !== "" ? Theme.white : Theme.chip

        Image {
            objectName: "qr"
            anchors.centerIn: parent
            // The rest of the card is the white margin a reader needs: four
            // modules on each side.
            width: 292
            height: 292
            visible: view.address !== ""
            sourceSize: Qt.size(width, height)
            source: visible ? "image://qr/" + encodeURIComponent("http://" + view.address + Photos.portSuffix + view.path) : ""
        }
        Column {
            anchors.centerIn: parent
            visible: view.address === ""
            spacing: 14
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "wifi-off"; size: 56 }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                horizontalAlignment: Text.AlignHCenter
                text: "La tablet no está conectada\nal Wi-Fi"
                font.pixelSize: Theme.textMd
            }
        }
    }

    Column {
        anchors.left: card.right
        anchors.leftMargin: 48
        anchors.right: parent.right
        anchors.rightMargin: 50
        anchors.verticalCenter: parent.verticalCenter
        spacing: 20

        Column {
            spacing: 16
            Step { number: 1; title: "Abrí la cámara del celular"; hint: "Tiene que usar el mismo Wi-Fi que la tablet" }
            Step { number: 2; title: "Apuntá al código"; hint: "Tocá el enlace que aparece" }
            Step { number: 3; title: "Elegí fotos o agregá eventos"; hint: "Aparecen solos en el reloj" }
        }

        Card {
            width: parent.width
            height: typed.height + 28
            radius: 28
            Column {
                id: typed
                x: 22
                y: 14
                spacing: 4
                Label { text: "En una computadora, abrí esta dirección"; color: Theme.inkSoft; font.pixelSize: 14 }
                Item {
                    width: name.width + 14 + other.width
                    height: name.height
                    Text {
                        id: name
                        text: Photos.hostName + Photos.portSuffix
                        color: Theme.ink
                        font.family: Theme.displayFamily
                        font.pixelSize: 32
                        font.variableAxes: ({ "wght": 500 })
                    }
                    Label {
                        id: other
                        anchors.left: name.right
                        anchors.leftMargin: 14
                        anchors.baseline: name.baseline
                        visible: view.address !== ""
                        text: "o " + view.address + Photos.portSuffix
                        color: Theme.inkSoft
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 60
            radius: 28
            color: view.receiving ? Theme.accent : Theme.chip
            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: 22
                width: parent.width - 44
                spacing: 8
                Item {
                    width: parent.width
                    height: status.height
                    Label {
                        id: status
                        text: view.receiving ? "Recibiendo fotos" : "Esperando…"
                        color: view.receiving ? Theme.textOnAccent : Theme.ink
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    Label {
                        anchors.right: parent.right
                        visible: view.receiving
                        text: Photos.receiving + " de " + Photos.receivingOf
                        color: Theme.textOnAccent
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                }
                Rectangle {
                    visible: view.receiving
                    width: parent.width
                    height: 8
                    radius: 4
                    color: Theme.alpha(Theme.textOnAccent, 0.25)
                    Rectangle {
                        width: Math.max(8, parent.width * Photos.receiving / Math.max(1, Photos.receivingOf))
                        height: 8
                        radius: 4
                        color: Theme.textOnAccent
                        Behavior on width { NumberAnimation { duration: Theme.animMs; easing.type: Theme.easing } }
                    }
                }
            }
        }
    }
}
