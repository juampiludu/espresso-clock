// SPDX-License-Identifier: MIT
//
// The discharge notice (ADR 0004 rule 9; canvas "Reloj con el aviso de
// descarga"): a pill at the top of the screen when the battery starts to
// drain after the tablet was on a wall charger (a power cut, a loose cable).
// The charge manager decides when; this only shows it. It goes away with
// "Aceptar", or by itself once the tablet charges again.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Rectangle {
    id: notice

    // When the drain was noticed.
    property date since
    property bool shown: false
    // Hidden while the quick panel is open (it sits above the panel, so its
    // button wins over the panel's pull strip under it).
    property bool covered: false

    function raise() {
        since = Clock.now
        shown = true
    }

    readonly property bool charging: Battery.powerState === Battery.ChargingFast
        || Battery.powerState === Battery.ChargingSlow || Battery.powerState === Battery.Full
    onChargingChanged: if (charging) shown = false

    Connections {
        target: Battery
        function onDischargeNoticeRaised() { notice.raise() }
    }

    width: 620
    height: 76
    radius: height / 2
    color: Theme.noticeBackground
    border.color: Theme.glassLine
    border.width: 1
    opacity: shown && !covered ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }

    // Takes every touch on the pill: none reaches the pull strip below.
    MouseArea { anchors.fill: parent }

    Rectangle {
        id: circle
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        width: 56
        height: 56
        radius: 28
        color: Theme.danger
        Icon {
            anchors.centerIn: parent
            name: "plug-off"
            size: 26
            color: Theme.textOnDanger
        }
    }

    Column {
        anchors.left: circle.right
        anchors.leftMargin: 14
        anchors.right: button.left
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            text: "La tablet no está cargando"
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textMd
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            elide: Text.ElideRight
            text: "Usa la batería desde " + Clock.labelWithArticle(notice.since, Clock.hour24) + " · Queda " + Battery.level + " %"
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: 14
        }
    }

    Rectangle {
        id: button
        objectName: "noticeDismiss" // found by tests/tst_app.cpp
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: label.implicitWidth + 44
        height: 52
        radius: 26
        color: Theme.accent
        opacity: tap.pressed ? 0.8 : 1
        Text {
            id: label
            anchors.centerIn: parent
            text: "Aceptar"
            color: Theme.textOnAccent
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textSm
            font.weight: Font.DemiBold
        }
        MouseArea {
            id: tap
            anchors.fill: parent
            onClicked: notice.shown = false
        }
    }
}
