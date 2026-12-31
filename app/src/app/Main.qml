// SPDX-License-Identifier: MIT
//
// The window, as in the v2 design. From back to front:
//   - Backdrop: the photo, sharp on Reloj and blurred elsewhere; the swipe
//     between pages crossfades the two;
//   - the pager: four transparent pages side by side in a horizontal ListView
//     (swipe or tap a tab to change);
//   - an app screen, over the pages, when an app is open (Apps tab);
//   - the status bar on top and the tab bar at the bottom;
//   - the quick panel, pulled down from the top edge;
//   - the discharge notice, over the status bar (hidden while the panel is open);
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

    // The open app (empty: none). Apps are full-screen pages over the tabs.
    property string appId: ""
    property string appTitle: ""
    property string appIcon: ""
    // An app that covers the status bar too (a photo on the full screen).
    property bool immersive: false
    // The view an app starts on (development: ESPRESSO_APP=fotos:agregar).
    property string appView: ""
    function openApp(id, title, icon) {
        if (id === "energia") { // power lives in the quick panel
            panel.open()
            return
        }
        immersive = false
        appTitle = title
        appIcon = icon
        appId = id
        panel.close()
    }

    Component.onCompleted: {
        if (!Preferences.autoRotate)
            Orientation.upsideDown = Preferences.lockedUpsideDown
        pager.positionViewAtIndex(initialPage, ListView.Beginning)
        pager.currentIndex = initialPage
        if (startApp !== "") {
            const [id, view] = startApp.split(":")
            appView = view ?? ""
            openApp(id, id === "sistema" ? "Sistema" : id, "info")
        }
        if (startPanel || startDialog !== "")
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
        onTriggered: panel.askPower(root.startDialog)
    }

    // SystemInfo polls every 5 s, only while someone shows its numbers.
    Binding {
        target: SystemInfo
        property: "active"
        value: pager.currentIndex === 3 || panel.isOpen || root.appId === "sistema"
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
        value: root.appId === "fotos" || panel.isOpen
    }

    // NetworkManager says when WiFi comes back: the weather retries at once
    // instead of waiting for its backoff timer.
    Binding {
        target: Weather
        property: "online"
        value: Network.connected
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
            opacity: root.appId === "" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

            model: ObjectModel {
                ClockPage {
                    id: clockPage
                    width: pager.width
                    height: pager.height
                    onWeatherRequested: pager.currentIndex = 1
                }
                WeatherPage { width: pager.width; height: pager.height }
                CalendarPage { width: pager.width; height: pager.height }
                AppsPage {
                    width: pager.width
                    height: pager.height
                    onAppRequested: (id, title, icon) => root.openApp(id, title, icon)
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

        // The open app: a header with the back button and the title, then the
        // app itself. Apps that later stages build are placeholders. "Fondos y
        // fotos" has views of its own, so it draws its header too.
        Item {
            id: appScreen
            anchors.fill: parent
            opacity: root.appId !== "" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

            Row {
                visible: root.appId !== "fotos"
                x: Theme.margin - 6
                y: 56
                spacing: 12
                IconButton { icon: "arrow-left"; onClicked: root.appId = "" }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.appTitle
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                }
            }

            Loader {
                anchors.fill: parent
                anchors.topMargin: root.appId === "fotos" ? 0 : 122
                active: root.appId !== ""
                sourceComponent: root.appId === "sistema" ? systemApp
                    : root.appId === "fotos" ? photosApp : placeholderApp
            }
            Component {
                id: photosApp
                PhotosScreen {
                    startView: root.appView
                    onImmersiveChanged: root.immersive = immersive
                    onClosed: {
                        root.appId = ""
                        root.immersive = false
                    }
                }
            }
            Component {
                id: systemApp
                SystemScreen {}
            }
            Component {
                id: placeholderApp
                PlaceholderPage {
                    title: root.appTitle
                    icon: root.appIcon
                    stage: ({ teclado: "4.8", terminal: "4.8" })[root.appId] || "4.7"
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
            opacity: root.appId === "" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
            labels: ["Reloj", "Clima", "Calendario", "Apps"]
            icons: ["clock", "weather", "calendar", "apps"]
            currentIndex: pager.currentIndex
            onSelected: index => pager.currentIndex = index
        }

        QuickPanel {
            id: panel
            objectName: "panel"
            anchors.fill: parent
            onAppRequested: (id, title, icon) => root.openApp(id, title, icon)
        }

        DischargeNotice {
            id: notice
            objectName: "notice"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 12
            covered: panel.progress > 0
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
