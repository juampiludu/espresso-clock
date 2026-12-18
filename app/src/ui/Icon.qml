// SPDX-License-Identifier: MIT
//
// A line icon in any color. IconProvider (C++) rasterizes the SVG once, in
// white, at exactly size x size pixels; a tiny fragment shader then paints it
// in the requested color on the GPU. Changing or animating the color costs
// nothing: no new image is rendered or cached.
import QtQuick

Item {
    id: icon

    required property string name
    property color color: Theme.text
    property int size: 24

    width: size
    height: size

    Image {
        id: mask
        anchors.fill: parent
        visible: false // only used as the shader's texture
        sourceSize: Qt.size(icon.size, icon.size)
        source: "image://icon/" + icon.name + "/ffffff"
    }

    ShaderEffect {
        anchors.fill: parent
        property variant source: mask
        property color tint: icon.color
        fragmentShader: "qrc:/qt/qml/EspressoClock/Ui/shaders/tint.frag.qsb"
    }
}
