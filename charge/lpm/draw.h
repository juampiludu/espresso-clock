// The charger screen, as on the design canvas ("Pantalla de carga" page):
// assets (opacity masks, tinted here) for the battery outline, the icons,
// the digits and the labels; the battery's fill is drawn in code.
#pragma once

#include "assets.h"
#include "charge_core.h"
#include "display.h"

namespace lpm {

void draw_charger_screen(const Canvas& c, const Assets& assets, int capacity,
                         charge::PowerState state);

}  // namespace lpm
