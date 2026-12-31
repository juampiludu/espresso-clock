// SPDX-License-Identifier: MIT
//
// Ajustes > Fecha y hora: the 24-hour format, and what the system decides.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    spacing: 10

    Component.onCompleted: Clock.checkAutomatic()

    SettingHeader {
        icon: "clock"
        title: Clock.time
        subtitle: Clock.date + " de " + Clock.now.getFullYear()
        figure: true
    }
    SettingRow {
        objectName: "settingHour24"
        title: "Formato de 24 horas"
        subtitle: "Ejemplo: " + Clock.label(new Date(2026, 0, 1, 21, 45), Clock.hour24)
        switchable: true
        checked: Preferences.hour24
        onClicked: Preferences.hour24 = !Preferences.hour24
    }
    SettingRow {
        visible: Clock.automaticLabel !== ""
        title: "Fecha y hora automáticas"
        subtitle: "Se ajustan por internet"
        value: Clock.automaticLabel
    }
    SettingRow {
        title: "Zona horaria"
        subtitle: Clock.zone
    }
}
