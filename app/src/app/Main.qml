// SPDX-License-Identifier: MIT
//
// The window: four pages side by side in a horizontal ListView (swipe or tap
// a tab to change), the status bar on top and the tab bar at the bottom.
pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import EspressoClock.Ui
import EspressoClock.System

Window {
    id: root

    // Set from C++ (main.cpp) for development and screenshots.
    property int initialPage: 0
    property bool startNight: false

    width: 1024
    height: 600
    visible: true
    // Full screen on the tablet (eglfs); a 1024x600 window on the PC.
    visibility: Qt.platform.pluginName === "eglfs" ? Window.FullScreen : Window.Windowed
    color: Theme.background
    title: "espresso-clock"

    Component.onCompleted: {
        Theme.night = startNight
        pager.positionViewAtIndex(initialPage, ListView.Beginning)
        pager.currentIndex = initialPage
    }

    // Everything on screen lives in this item, so the whole UI can turn
    // upside down when the tablet does (Orientation, from the accelerometer).
    // Touch follows automatically: QML maps input through item transforms.
    // The flip hides behind a quick fade instead of spinning.
    Item {
        id: screen
        anchors.fill: parent
        transformOrigin: Item.Center
        rotation: Orientation.upsideDown ? 180 : 0

        Behavior on rotation {
            SequentialAnimation {
                NumberAnimation { target: screen; property: "opacity"; to: 0; duration: 150 }
                PropertyAction {}
                NumberAnimation { target: screen; property: "opacity"; to: 1; duration: 150 }
            }
        }

        // Single source of truth for the selected page: the pager's currentIndex.
        ListView {
            id: pager
            anchors.fill: parent
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: Theme.animMs
            highlightMoveVelocity: -1
            boundsBehavior: Flickable.StopAtBounds
            // Only the visible page (plus the ones being swiped in) is rendered.
            cacheBuffer: 0

            model: ObjectModel {
                ClockPage { width: pager.width; height: pager.height }
                PlaceholderPage { width: pager.width; height: pager.height; title: "Clima"; icon: "weather" }
                PlaceholderPage { width: pager.width; height: pager.height; title: "Calendario"; icon: "calendar" }
                SystemPage { width: pager.width; height: pager.height; active: pager.currentIndex === 3 }
            }
        }

        StatusBar {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 14
            anchors.leftMargin: Theme.margin
            anchors.rightMargin: Theme.margin
            showTime: pager.currentIndex !== 0
        }

        TabBar {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            labels: ["Reloj", "Clima", "Calendario", "Apps"]
            icons: ["clock", "weather", "calendar", "apps"]
            currentIndex: pager.currentIndex
            onSelected: index => pager.currentIndex = index
        }
    }
}
