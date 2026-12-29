// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QList>
#include <QString>

// The hand-tuned palettes and the rule that picks one for a photo, without
// QML: the clock wraps them (Palettes), the photo service sends their colors
// to the web page. See palettes.h for what each color is for.
namespace PaletteTable {

struct Entry {
    QString id;
    QString name; // Spanish, for the settings screen
    QColor accent;
    QColor onAccent;
    QColor deep;
};

const QList<Entry> &all(); // the eight hued palettes, then Grafito

// Index in all() of the palette nearest in hue to a photo's color. A greyish
// or invalid color gets Grafito.
qsizetype pick(const QColor &suggestion);

} // namespace PaletteTable
