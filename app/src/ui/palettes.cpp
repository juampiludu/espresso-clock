// SPDX-License-Identifier: MIT
#include "palettes.h"

#include "colorscience.h"
#include "palettetable.h"

const QList<Palette> &Palettes::all()
{
    static const QList<Palette> palettes = [] {
        QList<Palette> list;
        for (const PaletteTable::Entry &e : PaletteTable::all())
            list.append({e.id, e.name, e.accent, e.onAccent, e.deep, ColorScience::tertiary(e.accent)});
        return list;
    }();
    return palettes;
}

Palette Palettes::pickFor(const QColor &suggestion)
{
    return all().at(PaletteTable::pick(suggestion));
}

Palette Palettes::byId(const QString &id) const
{
    for (const Palette &palette : all())
        if (palette.id == id)
            return palette;
    return all().constLast();
}

QVariantList Palettes::list() const
{
    QVariantList list;
    for (const Palette &palette : all())
        list.append(QVariant::fromValue(palette));
    return list;
}
