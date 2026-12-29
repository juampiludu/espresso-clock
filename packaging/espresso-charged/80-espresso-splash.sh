#!/bin/sh
# initramfs hook (hooks-extra): the boot splash. espresso-lpm draws the stock
# logo on the console framebuffer and unbinds the text console from it; the
# panel shows it until the clock app takes the display. A charger boot skips
# this: the charger screen draws the logo itself when it boots on. So does a
# debug boot (pmos.debug-shell), which wants the text.
case " $(cat /proc/cmdline) " in
*" lpm_boot=1 "* | *" androidboot.mode=rtc_alarm "* | *" pmos.debug-shell "*) exit 0 ;;
esac
[ -x /usr/bin/espresso-lpm ] || exit 0

/usr/bin/espresso-lpm --splash 2>&1 | while read -r line; do
	echo "espresso-lpm: $line" >/dev/kmsg
done
exit 0
