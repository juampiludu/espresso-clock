// SPDX-License-Identifier: MIT
//
// One photo as the clock would show it, in the colors of its own palette (the
// rest of the app keeps the current photo's), with what can be done with it.
// "Borrar" asks first, over the photo's blurred copy, which is ready on disk:
// no blur is computed here. It always looks like by day: it is a preview.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Rectangle {
    id: detail

    property string photoId: ""
    property bool asking: false // "¿Borrar esta foto?" is open

    signal closed()

    // The last known state of the photo, kept while the screen fades out
    // after it was deleted.
    property var photo: ({})
    function load() {
        const now = Photos.photo(photoId)
        if (now.photoId)
            photo = now
    }
    onPhotoIdChanged: load()
    onVisibleChanged: if (!visible) asking = false
    Connections {
        target: Photos
        function onChanged() { detail.load() }
    }

    readonly property color accent: photo.accent ?? Theme.paletteAccent
    // Not "onAccent": QML would take it for a signal handler.
    readonly property color textOnAccent: photo.onAccent ?? Theme.paletteOnAccent
    readonly property color deep: photo.deep ?? Theme.paletteDeep
    // The same recipes as Theme's day colors.
    readonly property color glassStrong: Theme.alpha(Theme.mix(deep, accent, 0.12), 0.55)
    readonly property color glassLine: Theme.alpha(accent, 0.24)
    readonly property color chip: Theme.alpha(accent, 0.20)

    color: deep

    // Nothing below may get the taps.
    MouseArea { anchors.fill: parent }

    Image {
        anchors.fill: parent
        source: detail.visible && detail.photo.screen ? "file://" + encodeURI(detail.photo.screen) : ""
        asynchronous: true
        cache: false
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }
    ClockVeil {
        anchors.fill: parent
        tint: detail.deep
        scrim: detail.photo.scrim ?? 0
    }
    // Placed as on the clock page.
    BigClock {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 309 - baselineOffset
        color: detail.accent
        shadowColor: Theme.alpha(Theme.mix(detail.deep, Theme.black, 0.45), 0.7)
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 335
        text: Clock.date
        color: Theme.white
        opacity: 0.92
        font.family: Theme.fontFamily
        font.pixelSize: 26
        font.weight: Font.Medium
    }

    IconButton {
        objectName: "detailBack"
        x: 30
        y: 28
        size: 52
        icon: "arrow-left"
        highlighted: true
        activeColor: detail.glassStrong
        activeInk: Theme.white
        border.width: 1
        border.color: detail.glassLine
        onClicked: detail.closed()
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 40
        width: actions.width + 20
        height: 80
        radius: 40
        color: detail.glassStrong
        border.width: 1
        border.color: detail.glassLine
        Row {
            id: actions
            anchors.centerIn: parent
            spacing: 10
            PillButton {
                objectName: "detailShow"
                height: 60
                padding: 30
                fontSize: 18
                label: detail.photo.shown ? "En el reloj ahora" : "Mostrar ahora"
                color: detail.accent
                ink: detail.textOnAccent
                onClicked: {
                    if (!detail.photo.shown)
                        Photos.show(detail.photoId)
                    detail.closed()
                }
            }
            Item {
                objectName: "detailRotating"
                width: rotating.width + 40
                height: 60
                Row {
                    id: rotating
                    anchors.centerIn: parent
                    spacing: 14
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "En la presentación"
                        color: Theme.white
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.textMd
                        font.weight: Font.DemiBold
                    }
                    Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: detail.photo.rotating ?? false
                        onColor: detail.accent
                        onKnob: detail.textOnAccent
                        offColor: detail.chip
                        offKnob: Theme.white
                    }
                }
                TapHandler { onTapped: Photos.setRotating(detail.photoId, !detail.photo.rotating) }
            }
            PillButton {
                objectName: "detailDelete"
                height: 60
                icon: "trash"
                label: "Borrar"
                fontSize: Theme.textMd
                color: detail.chip
                ink: Theme.dayDanger
                onClicked: detail.asking = true
            }
        }
    }

    Item {
        anchors.fill: parent
        opacity: detail.asking ? 1 : 0
        visible: opacity > 0
        enabled: detail.asking
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

        Image {
            anchors.fill: parent
            sourceSize: Qt.size(1024, 600)
            source: detail.visible && detail.photo.frost ? "image://frost/ready/" + encodeURIComponent(detail.photo.frost) : ""
            asynchronous: true
            cache: false
        }
        Rectangle {
            anchors.fill: parent
            color: Theme.alpha(Theme.black, 0.55)
        }
        // Outside the buttons: cancel.
        MouseArea {
            anchors.fill: parent
            onClicked: detail.asking = false
        }

        Column {
            anchors.centerIn: parent
            width: 540
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 64
                height: 64
                radius: 32
                color: Theme.dayDanger
                Icon { anchors.centerIn: parent; name: "trash"; size: 30; color: Theme.dayTextOnDanger }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                topPadding: 14
                text: "¿Borrar esta foto?"
                color: Theme.white
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                topPadding: 10
                bottomPadding: 22
                text: Photos.cardState === Photos.NoCard ? "Se borra del reloj." : "Se borra del reloj y de la tarjeta de memoria."
                color: Theme.alpha(Theme.white, 0.78)
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textSm
            }
            Row {
                width: parent.width
                spacing: 12
                PillButton {
                    objectName: "deleteCancel"
                    width: (parent.width - parent.spacing) / 2
                    label: "Cancelar"
                    color: Theme.alpha(Theme.white, 0.16)
                    ink: Theme.white
                    onClicked: detail.asking = false
                }
                PillButton {
                    objectName: "deleteConfirm"
                    width: (parent.width - parent.spacing) / 2
                    label: "Borrar"
                    color: Theme.dayDanger
                    ink: Theme.dayTextOnDanger
                    onClicked: {
                        Photos.remove(detail.photoId)
                        detail.closed()
                    }
                }
            }
        }
    }
}
