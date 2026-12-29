// SPDX-License-Identifier: MIT
//
// A picture that dissolves into the next one when `source` changes. The next
// picture loads in the background, over the current one but invisible, and
// fades in once it is ready, so there is never an empty frame. After the fade
// the old one is dropped: two pictures are in memory only while they change.
// While this item is hidden the change is immediate, with nothing animated.
import QtQuick

Item {
    id: fading

    property url source
    property int duration: Theme.fadeMs * 2 // as the palette (Theme.paletteFade)
    readonly property alias shown: fading.front // the Image in view

    property Image front: first
    readonly property Image back: front === first ? second : first

    onSourceChanged: {
        if (fade.running) { // a change in the middle of another one: jump to its end
            fade.stop()
            back.opacity = 1
            settle()
        }
        if (source.toString() === "") {
            front.source = ""
            back.source = ""
        } else {
            back.source = source
        }
    }

    function reveal() {
        front.z = 0
        back.z = 1
        if (visible && front.status === Image.Ready) {
            fade.target = back
            fade.start()
        } else {
            back.opacity = 1
            settle()
        }
    }
    // `back` covers everything now: it becomes the front.
    function settle() {
        const old = front
        front = back
        old.opacity = 0
        old.source = ""
    }

    NumberAnimation {
        id: fade
        property: "opacity"
        from: 0
        to: 1
        duration: fading.duration
        easing.type: Theme.fadeEasing
        onFinished: fading.settle()
    }

    component Layer: Image {
        signal ready()
        anchors.fill: parent
        // Decoded once, off the GUI thread, at the screen size.
        sourceSize: Qt.size(1024, 600)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: false // each picture is shown once: do not keep it around
        opacity: 0
        visible: opacity > 0
        // An error (the photo was deleted meanwhile) leaves the old one.
        onStatusChanged: if (status === Image.Ready) ready()
    }
    Layer {
        id: first
        onReady: if (fading.back === first) fading.reveal()
    }
    Layer {
        id: second
        onReady: if (fading.back === second) fading.reveal()
    }
}
