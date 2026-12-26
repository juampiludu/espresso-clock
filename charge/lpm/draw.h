// The charger screen (v2), as on the design canvas ("Pantalla de carga v2
// (apagada)" page): the time on top, a pill that fills with the charge, the
// state's icon in a white circle, the percentage in the middle of the pill
// (its ink changes where the fill passes under it) and a line below: the time
// to full while charging, the state otherwise. Assets are opacity masks,
// tinted here; the pill, the fill's gradient and the circle are drawn in code.
#pragma once

#include "assets.h"
#include "charge_core.h"
#include "display.h"

#include <string>
#include <vector>

namespace lpm {

struct Screen {
    int capacity = 0;  // %
    charge::PowerState state = charge::PowerState::ChargingFast;
    int minutes_to_full = -1;  // the core's estimate; -1: none
    int hour = -1, minute = -1;  // local time; -1: unknown (no time shown)
};

void draw_charger_screen(const Canvas& c, const Assets& assets, const Screen& s);

// The assets that make up the line under the pill, in order (testable).
// Minutes under an hour are exact; from an hour on, rounded to 5 minutes, so
// the line does not change every minute.
std::vector<std::string> status_line(const Screen& s);

}  // namespace lpm
