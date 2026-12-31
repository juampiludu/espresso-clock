// SPDX-License-Identifier: MIT
//
// Ajustes > Pantalla: brightness, night mode, rotation and turning it off.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Column {
    spacing: 10

    SettingLabel { text: "Brillo" }
    PillSlider {
        width: parent.width
        height: 64
        enabled: Backlight.available
        opacity: enabled ? 1 : 0.5
        from: 1
        to: Math.max(1, Backlight.maximum)
        value: Backlight.level
        onMoved: v => Backlight.level = v
    }
    SettingRow {
        objectName: "settingNight"
        title: "Modo noche"
        subtitle: "Fondo negro y colores tenues"
        switchable: true
        checked: Preferences.night
        onClicked: Preferences.night = !Preferences.night
    }
    SettingRow {
        enabled: Orientation.available
        title: "Rotación automática"
        subtitle: Orientation.available ? "La imagen se acomoda si das vuelta la tablet" : "No disponible"
        switchable: true
        checked: Preferences.autoRotate
        onClicked: Preferences.toggleAutoRotate(Orientation.upsideDown)
    }
    SettingRow {
        objectName: "settingScreenOff"
        enabled: Backlight.available
        title: "Apagar pantalla"
        subtitle: "Para encenderla, tocala o apretá el botón de encendido"
        action: "Apagar"
        onClicked: Backlight.on = false
    }
}
