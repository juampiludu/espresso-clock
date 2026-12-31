// SPDX-License-Identifier: MIT
//
// Ajustes > Acerca de la tablet: what it is and how it is doing.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    id: section
    spacing: 10

    SettingHeader {
        icon: "info"
        title: "Galaxy Tab 2 7.0"
        subtitle: "Modelo GT-P3110"
    }
    Grid {
        width: parent.width
        columns: 2
        spacing: 10
        Repeater {
            model: [
                { title: "Sistema", value: SystemInfo.os },
                { title: "Versión del reloj", value: Qt.application.version },
                { title: "Memoria", value: SystemInfo.memoryLabel + " en uso" },
                { title: "Almacenamiento", value: SystemInfo.storageLabel + " en uso" },
                { title: "Temperatura", value: SystemInfo.temperatureLabel },
                { title: "Encendida hace", value: SystemInfo.uptime },
                { title: "Dirección IP", value: Network.connected && Network.address !== "" ? Network.address : "Sin conexión" },
                { title: "Versión de Linux", value: SystemInfo.kernel }
            ]
            SettingRow {
                required property var modelData
                width: (section.width - 10) / 2
                title: modelData.title
                subtitle: modelData.value
            }
        }
    }
}
