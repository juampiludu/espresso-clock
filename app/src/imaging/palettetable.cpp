// SPDX-License-Identifier: MIT
#include "palettetable.h"

#include "colorscience.h"

namespace PaletteTable {

namespace {
// Accents sit at OKLCH lightness 0.82 and chroma 0.09-0.12; onAccent and deep
// were tuned by eye. tst_ui checks every contrast against WCAG AAA (7:1).
Entry make(const char *id, const char *name, const char *accent, const char *onAccent, const char *deep)
{
    return {QString::fromLatin1(id), QString::fromUtf8(name), QColor(QLatin1StringView{accent}),
            QColor(QLatin1StringView(onAccent)), QColor(QLatin1StringView(deep))};
}

// Below this chroma a color reads as grey.
constexpr double kGreyChroma = 0.04;
} // namespace

const QList<Entry> &all()
{
    static const QList<Entry> palettes = {
        make("azul", "Azul", "#9CC6FF", "#10233F", "#1B2A44"),
        make("indigo", "Índigo", "#BCBCFF", "#1E1B4B", "#24224A"),
        make("lavanda", "Lavanda", "#DCAEFE", "#2D1846", "#2F2340"),
        make("rosa", "Rosa", "#FEA6C4", "#3D1424", "#3A2230"),
        make("terracota", "Terracota", "#FCAF91", "#3A1A0E", "#3C2620"),
        make("ambar", "Ámbar", "#EDBB64", "#342306", "#3A2F1E"),
        make("salvia", "Salvia", "#A8D391", "#182D13", "#263326"),
        make("turquesa", "Turquesa", "#7AD7D1", "#0D2E2B", "#1D3434"),
        make("grafito", "Grafito", "#CED1D6", "#1C1F26", "#2A2D33"),
    };
    return palettes;
}

qsizetype pick(const QColor &suggestion)
{
    const qsizetype grey = all().size() - 1;
    if (!suggestion.isValid())
        return grey;
    const ColorScience::Oklch color = ColorScience::toOklch(suggestion);
    if (color.C < kGreyChroma)
        return grey;
    qsizetype best = 0;
    double bestDistance = 360;
    for (qsizetype i = 0; i < grey; ++i) {
        const double distance = ColorScience::hueDistance(color.h, ColorScience::toOklch(all()[i].accent).h);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

} // namespace PaletteTable
