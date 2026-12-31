// SPDX-License-Identifier: MIT
//
// Ajustes > Clima: the place and a refresh. The search for another city needs
// the keyboard (4.8).
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    id: section
    spacing: 10

    // What the last tap on Actualizar did.
    property string note: ""
    Connections {
        target: Weather
        function onRefreshed(ok) {
            if (section.note !== "")
                section.note = ok ? "" : "No se pudo actualizar"
        }
    }

    function updatedAgo(now) {
        if (isNaN(Weather.updated.getTime()))
            return "Todavía no hay datos"
        const seconds = (now - Weather.updated) / 1000
        return seconds < 60 ? "Actualizado recién" : "Última actualización: " + Weather.ageLabel(seconds)
    }

    SettingRow {
        title: Weather.place
        subtitle: Weather.region
        marked: true
    }
    SettingRow {
        objectName: "settingRefreshWeather"
        title: "Actualizar ahora"
        subtitle: section.note || section.updatedAgo(Clock.now)
        action: "Actualizar"
        onClicked: {
            section.note = "Actualizando…"
            Weather.refresh()
        }
    }
}
