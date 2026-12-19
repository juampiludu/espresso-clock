// SPDX-License-Identifier: MIT
// A progress ring (CPU temperature in Apps), drawn by a small fragment shader.
import QtQuick

ShaderEffect {
    id: ring

    property real value: 0 // 0..1
    property real lineWidth: 9

    property color trackColor: Theme.chip
    property color fillColor: Theme.accent
    readonly property real fraction: Math.max(0, Math.min(1, value))
    readonly property real thickness: lineWidth / width
    readonly property real soft: 1.2 / width

    width: 78
    height: width
    fragmentShader: "qrc:/qt/qml/EspressoClock/Ui/shaders/ring.frag.qsb"
}
