// SPDX-License-Identifier: MIT
//
// The Ajustes tab (canvas: AjustesTab, user 2026-12-31): on the left, what the
// user comes for (the photos, adding some from a phone, the whole Ajustes); on
// the right, how the tablet is doing. Its rows open their section of Ajustes.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: page

    signal appRequested(string id, string view)

    // A big button of the left column.
    component Entry: Rectangle {
        id: entry
        property string icon
        property string title
        property string subtitle
        property bool filled: false
        readonly property color inkColor: filled ? Theme.textOnAccent : Theme.ink
        signal clicked()

        width: leftColumn.width
        height: (leftColumn.height - 2 * leftColumn.spacing) / 3
        radius: 34
        color: filled ? Theme.accent : Theme.glass
        border.color: Theme.glassLine
        border.width: filled ? 0 : 1
        opacity: tap.pressed ? 0.8 : 1

        Rectangle {
            id: circle
            x: 24
            anchors.verticalCenter: parent.verticalCenter
            width: 68
            height: 68
            radius: 34
            color: entry.filled ? Theme.textOnAccent : Theme.chip
            Icon {
                anchors.centerIn: parent
                name: entry.icon
                size: 32
                color: entry.filled ? Theme.accent : Theme.ink
            }
        }
        Column {
            anchors.left: circle.right
            anchors.leftMargin: 18
            anchors.right: next.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: entry.title
                color: entry.inkColor
                font.family: Theme.fontFamily
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                visible: text !== ""
                text: entry.subtitle
                color: entry.filled ? Theme.textOnAccent : Theme.inkSoft
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
        Icon {
            id: next
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"
            size: 22
            color: entry.inkColor
        }
        TapHandler { id: tap; onTapped: entry.clicked() }
    }

    // A line of the status card that leads to its section.
    component StatusRow: Item {
        id: status
        property string icon
        property string title
        property string subtitle
        property bool active: true
        property bool alarm: false
        signal clicked()

        width: parent?.width ?? 0
        height: 56
        opacity: statusTap.pressed ? 0.7 : 1
        Rectangle {
            id: statusCircle
            width: 56
            height: 56
            radius: 28
            color: status.alarm ? Theme.danger : status.active ? Theme.accent : Theme.chip
            Icon {
                anchors.centerIn: parent
                name: status.icon
                size: 26
                color: status.alarm ? Theme.textOnDanger : status.active ? Theme.textOnAccent : Theme.ink
            }
        }
        Column {
            anchors.left: statusCircle.right
            anchors.leftMargin: 14
            anchors.right: statusNext.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: status.title
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textMd
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: status.subtitle
                color: Theme.inkSoft
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
        Icon {
            id: statusNext
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"
            size: 22
        }
        TapHandler { id: statusTap; onTapped: status.clicked() }
    }

    // A name, its value and, if there is a limit, how full it is.
    component Gauge: Column {
        id: gauge
        property string title
        property string value
        property real fraction: -1
        width: parent?.width ?? 0
        spacing: 8
        Item {
            width: parent.width
            height: gaugeTitle.height
            Text {
                id: gaugeTitle
                text: gauge.title
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textSm
                font.weight: Font.DemiBold
            }
            Text {
                anchors.right: parent.right
                text: gauge.value
                color: Theme.inkSoft
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textSm
            }
        }
        Rectangle {
            visible: gauge.fraction >= 0
            width: parent.width
            height: 10
            radius: 5
            color: Theme.chip
            Rectangle {
                width: Math.max(height, parent.width * Math.min(1, gauge.fraction))
                height: parent.height
                radius: 5
                color: Theme.accent
            }
        }
    }

    Row {
        id: columns
        anchors.fill: parent
        anchors.topMargin: 62
        anchors.bottomMargin: 92
        anchors.leftMargin: Theme.margin
        anchors.rightMargin: Theme.margin
        spacing: Theme.spacing

        Column {
            id: leftColumn
            width: (columns.width - columns.spacing) / 2
            height: columns.height
            spacing: Theme.spacing
            Entry {
                objectName: "tabPhotos"
                icon: "image"
                title: "Fondos y fotos"
                subtitle: Photos.summary
                onClicked: page.appRequested("fotos", "")
            }
            Entry {
                objectName: "tabAdd"
                icon: "phone"
                title: "Agregar desde el celular"
                subtitle: "Fotos y eventos, con un código QR"
                onClicked: page.appRequested("fotos", "agregar")
            }
            Entry {
                objectName: "tabSettings"
                icon: "settings"
                title: "Ajustes"
                subtitle: "Wi-Fi, pantalla, colores, hora y más"
                filled: true
                onClicked: page.appRequested("ajustes", "")
            }
        }

        Card {
            width: leftColumn.width
            height: columns.height
            radius: 34

            StatusRow {
                id: battery
                objectName: "tabBattery"
                x: 26
                y: 22
                width: parent.width - 52
                icon: Battery.available ? Battery.tileIcon : "battery"
                title: Battery.available ? "Batería: " + Battery.level + " %" : "Batería"
                subtitle: Battery.available ? Battery.detail : "No disponible"
                active: Battery.available
                alarm: Battery.available && Battery.alarm
                onClicked: page.appRequested("ajustes", "bateria")
            }
            StatusRow {
                id: network
                x: 26
                anchors.top: battery.bottom
                anchors.topMargin: 22
                width: parent.width - 52
                icon: Network.connected ? "wifi" : "wifi-off"
                title: Network.connected ? Network.ssid : "Wi-Fi"
                subtitle: !Network.available ? "No disponible" : !Network.connected ? "Sin conexión"
                          : Network.quality !== "" ? "Conectada · " + Network.quality : "Conectada"
                active: Network.connected
                onClicked: page.appRequested("ajustes", "wifi")
            }
            Column {
                id: gauges
                objectName: "tabAbout"
                x: 26
                width: parent.width - 52
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 22
                spacing: 22
                opacity: gaugesTap.pressed ? 0.7 : 1
                Gauge {
                    title: "Temperatura"
                    value: SystemInfo.temperatureLabel
                    fraction: SystemInfo.cpuTemperature / 100
                }
                Gauge {
                    title: "Memoria"
                    value: SystemInfo.memoryLabel
                    fraction: SystemInfo.memoryUsedMb / Math.max(1, SystemInfo.memoryTotalMb)
                }
                Gauge {
                    title: "Almacenamiento"
                    value: SystemInfo.storageLabel
                    fraction: SystemInfo.storageUsedGb / Math.max(0.1, SystemInfo.storageTotalGb)
                }
                Gauge { title: "Encendida hace"; value: SystemInfo.uptime }
                TapHandler { id: gaugesTap; onTapped: page.appRequested("ajustes", "acerca") }
            }
        }
    }
}
