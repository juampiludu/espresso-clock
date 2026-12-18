// SPDX-License-Identifier: MIT
//
// A line icon in any color, rendered by IconProvider (C++) at exactly
// size x size pixels. Changing the color requests a new, cached image.
import QtQuick

Image {
    id: icon

    required property string name
    property color color: Theme.text
    property int size: 24

    width: size
    height: size
    sourceSize: Qt.size(size, size)
    source: "image://icon/" + name + "/" + color.toString().slice(1)
    fillMode: Image.Pad
}
