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

NoticePill {
    id: notice

    // When the drain was noticed.
    property date since
    property bool raised: false
    // Hidden while the quick panel is open.
    property bool covered: false

    function raise() {
        since = Clock.now
        raised = true
    }

    readonly property bool charging: Battery.powerState === Battery.ChargingFast
        || Battery.powerState === Battery.ChargingSlow || Battery.powerState === Battery.Full
    onChargingChanged: if (charging) raised = false

    Connections {
        target: Battery
        function onDischargeNoticeRaised() { notice.raise() }
    }

    shown: raised && !covered
    icon: "plug-off"
    alarm: true
    title: "La tablet no está cargando"
    subtitle: "Usa la batería desde " + Clock.labelWithArticle(since, Clock.hour24) + " · Queda " + Battery.level + " %"
    onAccepted: raised = false
}
