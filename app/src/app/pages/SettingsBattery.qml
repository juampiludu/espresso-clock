// SPDX-License-Identifier: MIT
//
// Ajustes > Batería: the level, what is going on and what to do about it, and
// how the battery is. Every text comes from Battery.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    id: section
    spacing: 10

    SettingHeader {
        icon: Battery.available ? Battery.tileIcon : "battery"
        title: Battery.available ? Battery.level + " %" : "Batería"
        subtitle: Battery.available ? Battery.detail : "No disponible"
        figure: Battery.available
        active: Battery.available
        alarm: Battery.available && Battery.alarm
    }
    Rectangle {
        visible: Battery.available
        width: parent.width
        height: 16
        radius: 8
        color: Theme.chip
        Rectangle {
            width: Math.max(height, parent.width * Battery.level / 100)
            height: parent.height
            radius: 8
            color: Battery.alarm ? Theme.danger : Theme.accent
        }
    }
    Text {
        visible: text !== ""
        x: 8
        width: parent.width - 16
        wrapMode: Text.WordWrap
        text: Battery.available ? Battery.advice : ""
        color: Theme.ink
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textSm
    }
    Row {
        width: parent.width
        spacing: 10
        SettingRow {
            width: (section.width - 10) / 2
            visible: Battery.temperatureLabel !== ""
            title: "Temperatura"
            subtitle: Battery.temperatureLabel
        }
        SettingRow {
            width: (section.width - 10) / 2
            visible: Battery.cycles >= 0
            title: "Ciclos de carga"
            subtitle: Battery.cycles
        }
    }
    SettingRow {
        visible: Battery.health >= 0
        title: "Estado de la batería"
        subtitle: "Conserva cerca del " + Battery.health + " % de su capacidad original"
        value: "Estimado"
    }
    // The charge manager's window: not true while it does not run.
    SettingRow {
        visible: Battery.powerState !== Battery.NotManaged
        title: "Protección de la batería"
        subtitle: "Deja de cargar al 100 % y vuelve a cargar al bajar del 95 %"
    }
}
