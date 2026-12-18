// SPDX-License-Identifier: MIT
//
// Spike UI: a big clock and a two-tab switch with a sliding animation, which
// is the most expensive transition the real app will have.
//
// "Bound" components: delegates may use ids from the enclosing file (root),
// and their model data arrives only through declared required properties.
// That lets qmllint and the QML compiler check every access.
pragma ComponentBehavior: Bound

import QtQuick
import Spike

Window {
    id: root
    width: 1024
    height: 600
    visible: true
    // Full screen on the tablet (eglfs); a normal 1024x600 window on the PC.
    visibility: Qt.platform.pluginName === "eglfs" ? Window.FullScreen : Window.Windowed
    color: "#0E1117"

    property int tab: 0
    property date now: new Date()
    readonly property color accent: "#9CC3FF"

    Component.onCompleted: FrameStats.watch(root)

    // Wakes up exactly at each minute boundary. Between ticks nothing changes,
    // so Qt Quick draws no frames at all.
    Timer {
        id: minuteTick
        running: true
        interval: 60000 - (Date.now() % 60000) + 50
        onTriggered: {
            root.now = new Date()
            interval = 60000 - (Date.now() % 60000) + 50
            start()
        }
    }

    // Unattended measurement: switch tabs every SPIKE_AUTOCYCLE_MS.
    Timer {
        interval: Math.max(FrameStats.autoCycleMs, 1000)
        running: FrameStats.autoCycleMs > 0
        repeat: true
        onTriggered: root.tab = (root.tab + 1) % 2
    }

    // Both pages side by side; the row slides to show the selected one.
    Item {
        id: pages
        width: root.width * 2
        height: root.height - 90
        x: -root.tab * root.width
        Behavior on x { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }

        // Page 0: the clock
        Item {
            width: root.width
            height: pages.height

            Column {
                anchors.centerIn: parent
                spacing: 6

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Qt.formatTime(root.now, "HH:mm")
                    color: "#F4F6FA"
                    font.family: "Inter"
                    font.pixelSize: 200
                    font.weight: Font.Light
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.now.toLocaleDateString(Qt.locale("es_AR"), "dddd d 'de' MMMM")
                    color: "#C9CED6"
                    font.family: "Inter"
                    font.pixelSize: 28
                }
            }
        }

        // Page 1: weather-like cards (static content)
        Item {
            x: root.width
            width: root.width
            height: pages.height

            Grid {
                anchors.centerIn: parent
                columns: 3
                spacing: 16

                Repeater {
                    model: [["Humedad", "48 %"], ["Viento", "14 km/h"], ["Índice UV", "9"],
                            ["Sol", "05:52"], ["Lluvia", "0 mm"], ["Presión", "1012 hPa"]]
                    Rectangle {
                        id: card
                        required property var modelData
                        width: 290
                        height: 150
                        radius: 24
                        color: "#181C24"

                        Column {
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 12
                            Text { text: card.modelData[0]; color: "#A9B0BC"; font.family: "Inter"; font.pixelSize: 16 }
                            Text { text: card.modelData[1]; color: "#F4F6FA"; font.family: "Inter"; font.pixelSize: 40 }
                        }
                    }
                }
            }
        }
    }

    // Tab bar with a sliding pill
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: 2 * 160 + 12
        height: 56
        radius: 28
        color: "#181C24"

        Rectangle {
            y: 6
            x: 6 + root.tab * 160
            width: 160
            height: 44
            radius: 22
            color: root.accent
            Behavior on x { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }
        }

        Row {
            x: 6
            y: 6
            Repeater {
                model: ["Reloj", "Clima"]
                Item {
                    id: tabButton
                    required property string modelData
                    required property int index
                    width: 160
                    height: 44
                    Text {
                        anchors.centerIn: parent
                        text: tabButton.modelData
                        color: root.tab === tabButton.index ? "#0D1420" : "#C9CED6"
                        font.family: "Inter"
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                    }
                    TapHandler { onTapped: root.tab = tabButton.index }
                }
            }
        }
    }
}
