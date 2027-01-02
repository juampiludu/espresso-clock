// SPDX-License-Identifier: MIT
//
// The announcement of an event, a reminder or a birthday (canvas: "Reloj cuando
// avisa un recordatorio"). Agenda decides when and what; here it is answered:
// "Listo", or "En 10 min" to see it again. Only on screen: the tablet has no
// working sound.
import QtQuick
import EspressoClock.Ui
import EspressoClock.System

NoticePill {
    id: reminder

    // Hidden while the quick panel is open, or under another notice.
    property bool covered: false
    readonly property bool pending: Agenda.notice.title !== undefined
    // The last one: its text stays while it fades out.
    property var last: ({})
    Connections {
        target: Agenda
        function onNoticeChanged() { if (reminder.pending) reminder.last = Agenda.notice }
    }
    Component.onCompleted: if (pending) last = Agenda.notice

    shown: pending && !covered
    icon: last.icon ?? "bell"
    title: last.title ?? ""
    subtitle: last.when ?? ""
    action: "Listo"
    secondAction: "En 10 min"
    onAccepted: Agenda.finish()
    onSecondAccepted: Agenda.snooze()
}
