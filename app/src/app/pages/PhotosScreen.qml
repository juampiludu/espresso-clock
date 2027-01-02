// SPDX-License-Identifier: MIT
//
// "Fondos y fotos", as in the canvas page of the same name (4.6). Its views:
//   grilla    the slideshow's settings and every photo (or, instead of them,
//             what is wrong: no photos yet, a copy of them on the microSD
//             to bring back, or no service);
//   agregar   the QR code that opens the web page on a phone (PhotosAdd);
//   foto      one photo as the clock shows it (PhotoDetail), full screen.
// Everything comes from Photos, which asks espresso-photos for the changes.
pragma ComponentBehavior: Bound

import QtQuick
import EspressoClock.Ui
import EspressoClock.System

Item {
    id: screen

    // agregar: the QR code. evento/2027-01-15: the same, but the code opens the
    // form for an event on that day. Back leaves both of them to where they were
    // opened (user, 2027-01-02); only the grid's own button returns to the grid.
    // Development: also grilla, foto or borrar (the current photo's).
    property string startView: ""
    property string view: "grilla"
    readonly property bool forEvent: startView.startsWith("evento")
    readonly property bool onlyAdds: startView === "agregar" || forEvent
    readonly property bool immersive: view === "foto"

    signal closed()

    function open(id) {
        detail.photoId = id
        view = "foto"
    }
    function back() {
        if (view === "grilla" || onlyAdds)
            closed()
        else
            view = "grilla"
    }

    Component.onCompleted: if (onlyAdds) view = "agregar"
    Connections {
        target: Photos
        function onChanged() {
            // The photo in view was deleted from a phone.
            if (screen.view === "foto" && !Photos.photo(detail.photoId).photoId)
                screen.view = "grilla"
            if ((screen.startView === "foto" || screen.startView === "borrar") && Photos.current !== "") {
                screen.open(Photos.current)
                detail.asking = screen.startView === "borrar"
                screen.startView = ""
            }
        }
        function onFailed() { failure.show() }
    }

    // One of the views: they dissolve into each other.
    component View: Item {
        property bool shown: false
        anchors.fill: parent
        opacity: shown ? 1 : 0
        visible: opacity > 0
        enabled: shown
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
    }
    component Label: Text {
        color: Theme.ink
        font.family: Theme.fontFamily
        font.pixelSize: Theme.textSm
        font.weight: Font.DemiBold
    }

    // What there is instead of the grid.
    component Message: Column {
        id: message
        property string icon
        property string title
        property string body
        property string action: ""
        property string other: "" // the second choice
        signal clicked()
        signal otherClicked()
        spacing: 10
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 88
            height: 88
            radius: 44
            color: Theme.accent
            Icon { anchors.centerIn: parent; name: message.icon; size: 42; color: Theme.textOnAccent }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: 8
            text: message.title
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 26
            font.weight: Font.DemiBold
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            bottomPadding: 14
            text: message.body
            color: Theme.inkSoft
            font.family: Theme.fontFamily
            font.pixelSize: Theme.textMd
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12
            PillButton {
                objectName: message.objectName + "Other"
                visible: message.other !== ""
                height: 60
                padding: 30
                fontSize: Theme.textMd
                label: message.other
                onClicked: message.otherClicked()
            }
            PillButton {
                objectName: message.objectName + "Action"
                visible: message.action !== ""
                height: 60
                padding: 34
                fontSize: 18
                label: message.action
                color: Theme.accent
                ink: Theme.textOnAccent
                onClicked: message.clicked()
            }
        }
    }

    View {
        shown: screen.view !== "foto"

        Row {
            x: Theme.margin
            y: 59
            height: 52
            spacing: Theme.spacing
            IconButton {
                objectName: "photosBack"
                anchors.verticalCenter: parent.verticalCenter
                icon: "arrow-left"
                onClicked: screen.back()
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: screen.view === "agregar" ? "Agregar fotos y eventos" : "Fondos y fotos"
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.textXl
                font.weight: Font.DemiBold
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: screen.view !== "agregar" && Photos.count > 0
                text: Photos.count + (Photos.count === 1 ? " foto · " : " fotos · ") + Photos.rotating + " en la presentación"
                color: Theme.inkSoft
                font.weight: Font.Normal
            }
        }
        PillButton {
            objectName: "photosAdd"
            anchors.right: parent.right
            anchors.rightMargin: Theme.margin
            y: 59
            height: 52
            padding: 21
            visible: screen.view !== "agregar" && Photos.count > 0
            icon: "plus"
            label: "Agregar fotos"
            fontSize: Theme.textMd
            color: Theme.accent
            ink: Theme.textOnAccent
            onClicked: screen.view = "agregar"
        }

        View {
            shown: screen.view !== "agregar" && Photos.count > 0

            // The slideshow.
            Card {
                id: show
                x: Theme.margin
                y: 125
                width: 316
                height: 455
                radius: 34

                property var photo: ({})
                Component.onCompleted: photo = Photos.photo(Photos.current)
                Connections {
                    target: Photos
                    function onChanged() { show.photo = Photos.photo(Photos.current) }
                }
                // Minutes left, counted again every minute. Rounded down: `now`
                // is the start of the minute, up to 59 s behind.
                function nextChange(now) {
                    if (isNaN(Photos.next.getTime()))
                        return "No cambia"
                    const minutes = Math.max(1, Math.floor((Photos.next - now) / 60000))
                    return "Cambia en " + (minutes < 60 ? minutes + " min" : Math.round(minutes / 60) + " h")
                }

                Column {
                    x: 16
                    y: 16
                    width: parent.width - 32
                    spacing: 12

                    Item {
                        width: parent.width
                        height: 166
                        Image {
                            anchors.fill: parent
                            sourceSize: Qt.size(width, height)
                            source: show.photo.thumb ? "image://rounded/22/" + encodeURIComponent(show.photo.thumb) : ""
                            asynchronous: true
                            retainWhileLoading: true
                            opacity: 1 - 0.4 * Theme.nightAmount
                        }
                        ClockVeil {
                            anchors.fill: parent
                            radius: 22
                            scrim: show.photo.scrim ?? 0
                        }
                        BigClock {
                            anchors.horizontalCenter: parent.horizontalCenter
                            // Outfit's digits are 0.7 em tall: this centers them.
                            y: parent.height / 2 + 0.35 * size - baselineOffset
                            size: 78
                            letterSpacing: -2
                            shadow: Theme.nightAmount < 1
                        }
                    }
                    Item {
                        width: parent.width
                        height: nowLabel.height
                        Label { id: nowLabel; text: "En el reloj ahora" }
                        Label {
                            anchors.right: parent.right
                            text: show.nextChange(Clock.now)
                            color: Theme.inkSoft
                            font.weight: Font.Normal
                        }
                    }
                    Label {
                        topPadding: 4
                        text: "Cambiar la foto cada"
                        color: Theme.inkSoft
                        font.pixelSize: Theme.textXs
                    }
                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [
                                { minutes: 5, label: "5 min" },
                                { minutes: 30, label: "30 min" },
                                { minutes: 60, label: "1 hora" },
                                { minutes: 1440, label: "1 día" },
                                { minutes: 0, label: "Nunca" }
                            ]
                            PillButton {
                                required property var modelData
                                required property int index
                                readonly property bool chosen: Photos.every === modelData.minutes
                                objectName: "every_" + modelData.minutes
                                // Three in the first row, two in the second.
                                width: Math.floor(index < 3 ? (parent.width - 16) / 3 : (parent.width - 8) / 2)
                                height: 44
                                label: modelData.label
                                fontSize: 14
                                color: chosen ? Theme.accent : Theme.chip
                                ink: chosen ? Theme.textOnAccent : Theme.ink
                                onClicked: Photos.setEvery(modelData.minutes)
                            }
                        }
                    }
                    Item {
                        objectName: "shuffle"
                        width: parent.width
                        height: 44
                        Label { anchors.verticalCenter: parent.verticalCenter; text: "Orden aleatorio" }
                        Toggle {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            checked: Photos.shuffle
                        }
                        TapHandler { onTapped: Photos.setShuffle(!Photos.shuffle) }
                    }
                }
            }

            GridView {
                id: grid
                objectName: "photosGrid"
                readonly property int gap: 12
                anchors.left: show.right
                anchors.leftMargin: 18
                anchors.right: parent.right
                // Each cell has its gap on the right and below.
                anchors.rightMargin: Theme.margin - gap
                y: 125
                height: card.y - 14 - y
                bottomMargin: -gap
                cellWidth: Math.floor(width / 3)
                cellHeight: Math.round((cellWidth - gap) * 600 / 1024) + gap
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: Photos

                delegate: Item {
                    id: cell
                    required property string photoId
                    required property string thumb
                    required property bool rotating
                    required property bool shown

                    objectName: "photo_" + photoId
                    width: grid.cellWidth - grid.gap
                    height: grid.cellHeight - grid.gap
                    opacity: tap.pressed ? 0.75 : 1

                    // Dims the photos out of the rotation, and all at night.
                    Rectangle {
                        anchors.fill: parent
                        visible: picture.opacity < 1
                        radius: 22
                        color: Theme.black
                    }
                    Image {
                        id: picture
                        anchors.fill: parent
                        sourceSize: Qt.size(width, height)
                        source: "image://rounded/22/" + encodeURIComponent(cell.thumb)
                        asynchronous: true
                        opacity: (cell.rotating ? 1 : 0.45) * (1 - 0.4 * Theme.nightAmount)
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: cell.shown
                        radius: 22
                        color: "transparent"
                        border.width: 4
                        border.color: Theme.accent
                    }
                    Rectangle {
                        visible: cell.shown
                        x: 10
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 10
                        width: nowText.width + 22
                        height: 24
                        radius: 12
                        color: Theme.accent
                        Label {
                            id: nowText
                            anchors.centerIn: parent
                            text: "Ahora"
                            color: Theme.textOnAccent
                            font.pixelSize: Theme.textXs
                        }
                    }
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 8
                        width: cell.rotating ? 28 : 24
                        height: width
                        radius: width / 2
                        color: cell.rotating ? Theme.accent : "transparent"
                        border.width: cell.rotating ? 0 : 2
                        border.color: Theme.alpha(Theme.ink, 0.85)
                        Icon {
                            anchors.centerIn: parent
                            visible: cell.rotating
                            name: "check"
                            size: 18
                            color: Theme.textOnAccent
                        }
                    }
                    TapHandler {
                        id: tap
                        onTapped: screen.open(cell.photoId)
                    }
                }
            }
            // In the gap that the last column leaves.
            ScrollMark {
                view: grid
                anchors.right: grid.right
                anchors.rightMargin: 4
            }

            // The copy on the microSD.
            Card {
                id: card
                objectName: "photosCard"
                readonly property bool offers: Photos.restorable > 0 && Photos.cardState !== Photos.CardRestoring
                anchors.left: show.right
                anchors.leftMargin: 18
                anchors.right: parent.right
                anchors.rightMargin: Theme.margin
                y: 520
                height: 60
                radius: 30

                function gigabytes(bytes) {
                    return bytes < 1e9 ? "menos de 1 GB libre" : Math.floor(bytes / 1e9) + " GB libres"
                }

                Rectangle {
                    id: cardIcon
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 40
                    radius: 20
                    color: Theme.chip
                    Icon {
                        anchors.centerIn: parent
                        name: Photos.cardState === Photos.CardFailed ? "alert" : "sdcard"
                        size: 20
                        color: Theme.ink
                    }
                }
                Label {
                    objectName: "cardText"
                    anchors.left: cardIcon.right
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: {
                        if (Photos.cardState === Photos.CardRestoring)
                            return "Restaurando tus fotos…"
                        if (card.offers)
                            return "Hay " + Photos.restorable + (Photos.restorable === 1 ? " foto más" : " fotos más") + " en la tarjeta de memoria"
                        switch (Photos.cardState) {
                        case Photos.CardReady: return "Copia de seguridad al día"
                        case Photos.CardCopying: return "Haciendo la copia de seguridad…"
                        case Photos.CardFailed: return "No se pudo hacer la copia de seguridad"
                        default: return "Sin copia de seguridad: no hay tarjeta de memoria"
                        }
                    }
                }
                Label {
                    anchors.right: parent.right
                    anchors.rightMargin: 24
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !card.offers && Photos.cardState !== Photos.NoCard
                    text: Photos.cardState === Photos.CardRestoring
                          ? (Photos.restoring === 1 ? "Falta 1" : "Faltan " + Photos.restoring)
                          : "Tarjeta de memoria · " + card.gigabytes(Photos.cardFree)
                    color: Theme.inkSoft
                    font.pixelSize: 14
                    font.weight: Font.Normal
                }
                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    visible: card.offers
                    spacing: 8
                    PillButton {
                        objectName: "cardAside"
                        height: 44
                        padding: 18
                        fontSize: 14
                        label: "No restaurar"
                        onClicked: Photos.setCardAside()
                    }
                    PillButton {
                        objectName: "cardRestore"
                        height: 44
                        padding: 18
                        fontSize: 14
                        label: "Restaurar"
                        color: Theme.accent
                        ink: Theme.textOnAccent
                        onClicked: Photos.restoreCard()
                    }
                }
            }
        }

        // After a new installation, for example.
        Message {
            readonly property bool busy: Photos.cardState === Photos.CardRestoring
            objectName: "recover"
            anchors.centerIn: parent
            anchors.verticalCenterOffset: 40
            visible: screen.view !== "agregar" && Photos.count === 0 && Photos.status === Photos.Ready && Photos.restorable > 0
            icon: "sdcard"
            title: busy ? "Restaurando tus fotos…" : "Encontramos una copia de tus fotos"
            body: "Hay " + Photos.restorable + (Photos.restorable === 1 ? " foto guardada" : " fotos guardadas")
                  + " en la tarjeta de memoria."
            other: busy ? "" : "No restaurar"
            action: busy ? "" : "Restaurar"
            onOtherClicked: Photos.setCardAside()
            onClicked: Photos.restoreCard()
        }

        Message {
            objectName: "noPhotos"
            anchors.centerIn: parent
            anchors.verticalCenterOffset: 40
            visible: screen.view !== "agregar" && Photos.count === 0 && Photos.status !== Photos.Loading
                     && !(Photos.status === Photos.Ready && Photos.restorable > 0)
            icon: Photos.status === Photos.Offline ? "alert" : "image"
            title: Photos.status === Photos.Offline ? "No se pueden ver las fotos" : "Todavía no hay fotos"
            body: Photos.status === Photos.Offline ? "Si el problema sigue, reiniciá la tablet."
                                                   : "Agregalas desde un celular o una computadora."
            action: Photos.status === Photos.Offline ? "" : "Agregar fotos"
            onClicked: screen.view = "agregar"
        }

        View {
            shown: screen.view === "agregar"
            PhotosAdd {
                objectName: "addPhotos"
                path: screen.forEvent ? "/#" + (screen.startView.split("/")[1] ?? "calendario") : ""
                anchors.fill: parent
                anchors.topMargin: 125
                anchors.bottomMargin: 20
            }
        }
    }

    View {
        shown: screen.view === "foto"
        PhotoDetail {
            id: detail
            objectName: "photoDetail"
            anchors.fill: parent
            onClosed: screen.view = "grilla"
        }
    }

    // A change that could not be made.
    Rectangle {
        id: failure
        function show() {
            opacity = 1
            hide.restart()
        }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 28
        width: failureText.width + 48
        height: 52
        radius: 26
        color: Theme.noticeBackground
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Theme.fadeEasing } }
        Timer { id: hide; interval: 4000; onTriggered: failure.opacity = 0 }
        Label { id: failureText; anchors.centerIn: parent; text: "No se pudo guardar el cambio" }
    }
}
