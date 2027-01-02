// SPDX-License-Identifier: MIT
//
// Ajustes, as in the canvas page "Ajustes (4.7)": the sections on the left, the
// open one on the right. Main holds which one is open, so the tab's cards and
// the quick panel can lead straight to theirs. What does not work yet is not
// here (user, 2026-12-31).
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui

Item {
    id: screen

    // wifi, pantalla, colores, bateria, hora, clima or acerca; empty: the first.
    property string section: ""
    readonly property var sections: [
        { id: "wifi", title: "Wi-Fi", icon: "wifi", page: wifi },
        { id: "pantalla", title: "Pantalla", icon: "sun", page: display },
        { id: "colores", title: "Colores", icon: "palette", page: colors },
        { id: "bateria", title: "Batería", icon: "battery", page: battery },
        { id: "hora", title: "Fecha y hora", icon: "clock", page: time },
        { id: "clima", title: "Clima", icon: "weather", page: weather },
        { id: "acerca", title: "Acerca de la tablet", icon: "info", page: about }
    ]
    readonly property var current: sections.find(s => s.id === section) ?? sections[0]

    signal closed()
    signal sectionRequested(string id)
    signal photosRequested()

    Component { id: wifi; SettingsWifi {} }
    Component { id: display; SettingsDisplay {} }
    Component { id: colors; SettingsColors { onPhotosRequested: screen.photosRequested() } }
    Component { id: battery; SettingsBattery {} }
    Component { id: time; SettingsTime {} }
    Component { id: weather; SettingsWeather {} }
    Component { id: about; SettingsAbout {} }

    Row {
        x: Theme.margin
        y: 59
        height: 48
        spacing: Theme.spacing
        IconButton { objectName: "settingsBack"; icon: "arrow-left"; onClicked: screen.closed() }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Ajustes"
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textXl
            font.weight: Font.DemiBold
        }
    }

    Card {
        id: list
        x: Theme.margin
        y: 121
        width: 280
        height: 459
        radius: 34
        Column {
            id: names
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4
            Repeater {
                model: screen.sections
                Rectangle {
                    id: entry
                    required property var modelData
                    readonly property bool chosen: screen.current.id === modelData.id
                    readonly property color inkColor: chosen ? Theme.textOnAccent : Theme.ink
                    objectName: "section_" + modelData.id
                    width: names.width
                    height: (names.height - 6 * names.spacing) / 7
                    radius: height / 2
                    color: chosen ? Theme.accent : "transparent"
                    opacity: tap.pressed ? 0.75 : 1
                    Icon {
                        id: glyph
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        name: entry.modelData.icon
                        size: 24
                        color: entry.inkColor
                    }
                    Text {
                        anchors.left: glyph.right
                        anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: entry.modelData.title
                        color: entry.inkColor
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    TapHandler { id: tap; onTapped: screen.sectionRequested(entry.modelData.id) }
                }
            }
        }
    }

    Flickable {
        id: detail
        objectName: "settingsDetail"
        anchors.left: list.right
        anchors.leftMargin: 18
        anchors.right: parent.right
        anchors.rightMargin: Theme.margin
        y: list.y
        height: list.height
        contentWidth: width
        contentHeight: page.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Loader {
            id: page
            width: detail.width
            sourceComponent: screen.current.page
            onLoaded: detail.contentY = 0
        }
    }
    ScrollMark {
        view: detail
        anchors.left: detail.right
        anchors.leftMargin: 8
    }
}
