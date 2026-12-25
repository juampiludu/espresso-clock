// SPDX-License-Identifier: MIT
//
// A still, blurred and dimmed picture of `source`, taken once when this item
// is created. It is meant to be created on demand (in a Loader) behind a
// dialog, and destroyed when the dialog goes away. Nothing here runs per
// frame:
//   1. `snap` renders `source` once into a texture a quarter of the size
//      (live: false), so the blur has 16 times fewer pixels to touch.
//   2. Two passes of blur.frag blur it across and then down, at that size.
//      Their textures are re-rendered only when their input changes, which
//      is once (and when the dim color moves, e.g. a night fade).
//   3. `still` draws the result over the whole screen, scaled up by the
//      bilinear filter. Once fully shown it is opaque (blending off), so the
//      GPU skips everything underneath, and `covering` hides `source` too.
// Every frame then costs one textured quad, like the blurred photo.
import QtQuick

Item {
    id: frozen

    required property Item source
    // Blur strength, in pixels on the screen (CSS blur() radius).
    property real radius: 28
    property color dimColor: Theme.dialogDim
    property real dim: Theme.dialogDimAmount
    // True once the picture covers the screen: `source` stops drawing.
    property bool covering: false

    readonly property size small: Qt.size(Math.ceil(width / 4), Math.ceil(height / 4))

    ShaderEffectSource {
        id: snap
        sourceItem: frozen.source
        live: false
        hideSource: frozen.covering
        textureSize: frozen.small
        visible: false
    }

    ShaderEffect {
        id: across
        width: frozen.small.width
        height: frozen.small.height
        property variant source: snap
        property vector2d texel: Qt.vector2d(1 / width, 0)
        property real sigma: frozen.radius / 4
        property color dimColor: frozen.dimColor
        property real dim: 0
        fragmentShader: "qrc:/qt/qml/EspressoClock/Ui/shaders/blur.frag.qsb"
    }
    ShaderEffectSource {
        id: acrossTexture
        sourceItem: across
        hideSource: true
        visible: false
    }

    ShaderEffect {
        id: down
        width: frozen.small.width
        height: frozen.small.height
        property variant source: acrossTexture
        property vector2d texel: Qt.vector2d(0, 1 / height)
        property real sigma: frozen.radius / 4
        property color dimColor: frozen.dimColor
        property real dim: frozen.dim
        fragmentShader: "qrc:/qt/qml/EspressoClock/Ui/shaders/blur.frag.qsb"
    }
    ShaderEffectSource {
        id: downTexture
        sourceItem: down
        hideSource: true
        visible: false
    }

    ShaderEffect {
        id: still
        anchors.fill: parent
        property variant source: downTexture
        blending: frozen.opacity < 1
        fragmentShader: "qrc:/qt/qml/EspressoClock/Ui/shaders/still.frag.qsb"
    }
}
