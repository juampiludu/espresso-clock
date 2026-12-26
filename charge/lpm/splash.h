// The boot splash (4.5b step 6): the stock "Samsung GALAXY Tab 2" logo, white
// on black, on the fbdev console framebuffer (/dev/fb0, omapdrm's fbdev
// emulation). The kernel scans that buffer out whenever no DRM master holds
// the panel: from the initramfs hook until the clock app starts, between an
// app restart's stop and start, and from the app's stop at shutdown until the
// power goes. The text console is unbound from it first, so no boot or
// shutdown log draws over the logo. No process has to stay alive for this.
//
// The logo is Samsung's artwork: lpm/private/logo.png (assets/stock_logo.py,
// git-ignored), embedded only in local builds. Without it there is no splash
// and the console stays as it was.
#pragma once

#include "assets.h"
#include "display.h"

namespace lpm {

bool load_logo(Mask& out);  // false if this build carries no logo

// Black, with the logo centred.
void draw_splash(const Canvas& c, const Mask& logo);

// Unbinds the framebuffer console and draws the splash into /dev/fb0.
bool show_splash();

}  // namespace lpm
