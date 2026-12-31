// SPDX-License-Identifier: MIT
//
// Ajustes > Wi-Fi: the network in use and the saved ones. Nothing to type here:
// a new network needs the keyboard (4.8).
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    spacing: 10

    Component.onCompleted: Network.detailed = true
    Component.onDestruction: Network.detailed = false

    SettingHeader {
        icon: Network.connected ? "wifi" : "wifi-off"
        title: Network.connected ? Network.ssid : "Wi-Fi"
        subtitle: !Network.available ? "No disponible" : !Network.connected ? "Sin conexión"
                  : Network.quality !== "" ? "Conectada · " + Network.quality : "Conectada"
        active: Network.connected
    }
    SettingRow {
        visible: Network.connected && Network.address !== ""
        title: "Dirección IP"
        value: Network.address
    }
    SettingLabel {
        visible: Network.saved.length > 0
        text: "Redes guardadas"
    }
    Repeater {
        model: Network.saved
        SettingRow {
            required property var modelData
            title: modelData.name
            subtitle: modelData.status
            marked: modelData.connected
        }
    }
}
