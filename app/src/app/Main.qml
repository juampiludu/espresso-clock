// SPDX-License-Identifier: MIT
//
// The window, as in the v2 design. From back to front:
//   - Backdrop: the photo, sharp on Reloj and blurred elsewhere; the swipe
//     between pages crossfades the two;
//   - the pager: four transparent pages side by side in a horizontal ListView
//     (swipe or tap a tab to change);
//   - an app, over the pages, when one is open (Ajustes, Fondos y fotos);
//   - the status bar on top and the tab bar at the bottom;
//   - the quick panel, pulled down from the top edge;
//   - the notices (discharge, reminders), over the status bar, one at a time
//     (hidden while the panel is open);
//   - the power dialog, over a blurred still of all of the above;
//   - while the screen is off, a layer that wakes it with a touch.
pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import EspressoClock.Ui
import EspressoClock.System

Window {
    id: root

    // Set from C++ (main.cpp) for development and screenshots.
    property int initialPage: 0
    property bool startPanel: false
    property string startApp: ""
    property bool startNotice: false
    property string startDialog: ""

    width: 1024
    height: 600
    visible: true
    // Full screen on the tablet (eglfs); a 1024x600 window on the PC.
    visibility: Qt.platform.pluginName === "eglfs" ? Window.FullScreen : Window.Windowed
    color: "black"
    title: "espresso-clock"

    // The open app: "ajustes", "fotos" or empty (none). Apps are full-screen
    // pages over the tabs. appView is where in it: a section of Ajustes, or the
    // view Fondos y fotos starts on.
    property string appId: ""
    property string appView: ""
    // An app that covers the status bar too (a photo on the full screen).
    property bool immersive: false
    // The section of Ajustes that opened Fondos y fotos: back returns there.
    property string returnTo: ""
    function openApp(id, view) {
        immersive = false
        returnTo = ""
        appView = view
        appId = id
        panel.close()
    }
    function closeApp() {
        if (returnTo !== "") {
            openApp("ajustes", returnTo)
            return
        }
        immersive = false
        appId = ""
    }

    Component.onCompleted: {
        if (!Preferences.autoRotate)
            Orientation.upsideDown = Preferences.lockedUpsideDown
        pager.positionViewAtIndex(initialPage, ListView.Beginning)
        pager.currentIndex = initialPage
        if (startApp !== "") {
            const [id, view] = startApp.split(":")
            openApp(id, view ?? "")
        }
        if (startPanel || (startDialog !== "" && startDialog !== "menu"))
            panel.progress = 1
        if (startDialog !== "")
            dialogDelay.start()
        if (startNotice)
            notice.raise()
    }

    // The dialog's blur is a still: wait for the night fade to settle first.
    Timer {
        id: dialogDelay
        interval: Theme.animMs * 3
        onTriggered: powerDialog.show(root.startDialog)
    }

    // SystemInfo polls every 5 s, only while someone shows its numbers.
    Binding {
        target: SystemInfo
        property: "active"
        value: pager.currentIndex === 3 || panel.isOpen || root.appId === "ajustes"
    }

    // With the rotation locked, the accelerometer is not read at all.
    Binding {
        target: Orientation
        property: "enabled"
        value: Preferences.autoRotate
    }

    // The photo library is followed only while something shows it.
    Binding {
        target: Photos
        property: "active"
        value: pager.currentIndex === 3 || panel.isOpen || root.appId !== ""
    }

    // One preference, everywhere a time is written.
    Binding { target: Clock; property: "hour24"; value: Preferences.hour24 }
    Binding { target: Weather; property: "hour24"; value: Preferences.hour24 }
    Binding { target: Agenda; property: "hour24"; value: Preferences.hour24 }

    // The power button (user, 2026-12-31), as on a phone: a short press turns
    // the screen off or on, a long one asks what to do.
    Connections {
        target: PowerButton
        function onShortPressed() {
            offAgain.stop()
            if (Backlight.on) {
                powerDialog.cancel()
                panel.close()
            }
            Backlight.on = !Backlight.on
        }
        function onLongPressed() {
            offAgain.stop()
            Backlight.on = true
            powerDialog.show("menu")
        }
    }

    // NetworkManager says when WiFi comes back: the weather retries at once
    // instead of waiting for its backoff timer.
    Binding {
        target: Weather
        property: "online"
        value: Network.connected
    }
    // And so does the check of the holidays. The agenda lives by the clock's
    // minutes: it has no timer.
    Binding { target: Agenda; property: "online"; value: Network.connected }
    Binding { target: Agenda; property: "now"; value: Clock.now }

    // A reminder turns the screen on, as on a phone. If nobody touches it, the
    // screen goes off again in a minute, and the reminder waits there.
    Connections {
        target: Agenda
        function onAnnounced() {
            if (Backlight.on)
                return
            Backlight.on = true
            offAgain.start()
        }
    }
    Timer {
        id: offAgain
        objectName: "offAgain"
        interval: 60000
        onTriggered: Backlight.on = false
    }

    // Everything on screen lives in this item, so the whole UI can turn
    // upside down when the tablet does (Orientation, from the accelerometer).
    // Touch follows automatically: QML maps input through item transforms.
    // The flip hides behind a quick fade instead of spinning.
    Item {
        id: screen
        objectName: "screen"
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

        // Everything but the power dialog, which blurs a still of it.
        Item {
            id: stage
            anchors.fill: parent

            // 1 on the clock page, falling to 0 one page away (follows the finger).
            Backdrop {
                anchors.fill: parent
                sharpness: root.appId !== "" ? 0
                    : Math.max(0, 1 - Math.abs(clockPage.x - pager.contentX) / Math.max(1, pager.width))
            }

            // Single source of truth for the selected page: the pager's currentIndex.
            ListView {
                id: pager
                objectName: "pager" // found by tests/tst_app.cpp
                anchors.fill: parent
                orientation: ListView.Horizontal
                snapMode: ListView.SnapOneItem
                highlightRangeMode: ListView.StrictlyEnforceRange
                highlightMoveDuration: Theme.animMs
                highlightMoveVelocity: -1
                boundsBehavior: Flickable.StopAtBounds
                // Only the visible page (plus the ones being swiped in) is rendered.
                cacheBuffer: 0
                interactive: root.appId === "" && !swipeGuard.vertical
                // Not while it fades out either: a quick second tap would go
                // through the app and press what is under it.
                enabled: root.appId === ""
                opacity: root.appId === "" ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

                model: ObjectModel {
                    ClockPage {
                        id: clockPage
                        width: pager.width
                        height: pager.height
                        onWeatherRequested: pager.currentIndex = 1
                        onCalendarRequested: pager.currentIndex = 2
                    }
                    WeatherPage { width: pager.width; height: pager.height }
                    CalendarPage {
                        width: pager.width
                        height: pager.height
                        onAddRequested: day => root.openApp("fotos", "evento/" + day)
                    }
                    SettingsTab {
                        width: pager.width
                        height: pager.height
                        onAppRequested: (id, view) => root.openApp(id, view)
                    }
                }
            }

            // A touch only swipes pages when it starts mostly horizontal: within
            // maxAngle of the x axis. A passive PointHandler watches every touch
            // without taking it; after the first few pixels it decides, and a
            // steeper touch turns the pager off until the finger lifts (if the
            // pager had already started, that cancels it and it snaps back).
            //
            // It lives in an empty item stacked *above* the pager: Qt delivers a
            // touch from the top item down and stops at the first item that
            // accepts it, and the pager accepts every press. A handler below the
            // pager (on its parent) would never see the touch.
            Item {
                anchors.fill: parent
                PointHandler {
                    id: swipeGuard
                    readonly property real maxAngle: 30 // degrees
                    readonly property real decideAfter: 6 // px
                    property bool decided: false
                    property bool vertical: false
                    onActiveChanged: {
                        if (!active) {
                            decided = false
                            vertical = false
                        }
                    }
                    onPointChanged: {
                        if (!active || decided)
                            return
                        const dx = point.position.x - point.pressPosition.x
                        const dy = point.position.y - point.pressPosition.y
                        if (Math.hypot(dx, dy) < decideAfter)
                            return
                        decided = true
                        vertical = Math.abs(dy) > Math.abs(dx) * Math.tan(maxAngle * Math.PI / 180)
                    }
                }
            }

            // The open app. Each one draws its own header.
            Item {
                id: appScreen
                anchors.fill: parent
                enabled: root.appId !== ""
                opacity: root.appId !== "" ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

                Loader {
                    anchors.fill: parent
                    active: root.appId !== ""
                    sourceComponent: root.appId === "fotos" ? photosApp : settingsApp
                }
                Component {
                    id: photosApp
                    PhotosScreen {
                        startView: root.appView
                        onImmersiveChanged: root.immersive = immersive
                        onClosed: root.closeApp()
                    }
                }
                Component {
                    id: settingsApp
                    SettingsScreen {
                        section: root.appView
                        onSectionRequested: id => root.appView = id
                        onPhotosRequested: {
                            root.openApp("fotos", "")
                            root.returnTo = "colores"
                        }
                        onClosed: root.closeApp()
                    }
                }
            }

            StatusBar {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.topMargin: 10
                anchors.leftMargin: Theme.margin
                anchors.rightMargin: Theme.margin
                showTime: pager.currentIndex !== 0 || root.appId !== ""
                opacity: root.immersive ? 0 : 1
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
            }

            TabBar {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 18
                enabled: root.appId === ""
                opacity: root.appId === "" ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
                labels: ["Reloj", "Clima", "Calendario", "Ajustes"]
                icons: ["clock", "weather", "calendar", "settings"]
                currentIndex: pager.currentIndex
                onSelected: index => pager.currentIndex = index
            }

            QuickPanel {
                id: panel
                objectName: "panel"
                anchors.fill: parent
                onAppRequested: (id, view) => root.openApp(id, view)
                onPowerRequested: mode => powerDialog.show(mode)
                onIsOpenChanged: if (!isOpen) powerDialog.cancel()
            }

            DischargeNotice {
                id: notice
                objectName: "notice"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 12
                covered: panel.progress > 0
            }

            ReminderNotice {
                id: reminder
                objectName: "reminder"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 12
                covered: panel.progress > 0 || notice.raised
            }
        }

        PowerDialog {
            id: powerDialog
            objectName: "powerDialog"
            anchors.fill: parent
            backdropSource: stage
            onConfirmed: mode => {
                if (mode === "apagar")
                    Power.powerOff()
                else if (mode === "reiniciar")
                    Power.reboot()
                else if (mode === "app")
                    Power.restartApp()
                else
                    Power.rebootInto(mode) // recovery or download
            }
        }

        // Somebody is here: the screen that a reminder turned on stays on.
        Item {
            anchors.fill: parent
            PointHandler { onActiveChanged: if (active) offAgain.stop() }
        }

        // The screen is off (Backlight): the first touch only turns it on. It
        // is taken until the finger lifts, so it presses nothing underneath.
        MouseArea {
            anchors.fill: parent
            enabled: !Backlight.on || pressed
            onPressed: Backlight.on = true
        }
    }
}
