// SPDX-License-Identifier: MIT
#include "palettes.h"

#include "colorscience.h"

namespace {
// Accents sit at OKLCH lightness 0.82 and chroma 0.09-0.12; onAccent and deep
// were tuned by eye. tst_ui checks every contrast against WCAG AAA (7:1).
Palette make(const char *id, const char *name, const char *accent, const char *onAccent, const char *deep)
{
    const QColor a(QLatin1StringView{accent});
    return {QString::fromLatin1(id), QString::fromUtf8(name), a, QColor(QLatin1StringView(onAccent)),
            QColor(QLatin1StringView(deep)), ColorScience::tertiary(a)};
}

// Below this chroma a color reads as grey.
constexpr double kGreyChroma = 0.04;
} // namespace

const QList<Palette> &Palettes::all()
{
    static const QList<Palette> palettes = {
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

Palette Palettes::pickFor(const QColor &suggestion)
{
    const QList<Palette> &palettes = all();
    if (!suggestion.isValid())
        return palettes.constLast();
    const ColorScience::Oklch color = ColorScience::toOklch(suggestion);
    if (color.C < kGreyChroma)
        return palettes.constLast();
    Palette best = palettes.constFirst();
    double bestDistance = 360;
    for (qsizetype i = 0; i + 1 < palettes.size(); ++i) {
        const double distance = ColorScience::hueDistance(
            color.h, ColorScience::toOklch(palettes[i].accent).h);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = palettes[i];
        }
    }
    return best;
}

Palette Palettes::byId(const QString &id) const
{
    for (const Palette &palette : all())
        if (palette.id == id)
            return palette;
    return all().constLast();
}
