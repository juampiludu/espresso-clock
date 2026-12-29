#!/bin/sh
# initramfs hook (hooks-extra): the charger screen. When a charger powers the
# tablet on, the bootloader adds lpm_boot=1 to the cmdline; a power-off with
# the charger in restarts marked androidboot.mode=rtc_alarm (kernel patch
# 0014; the tablet has no other alarm boot). In both cases espresso-lpm
# charges and shows the level until a long press of power boots on, or the
# cable goes away and it powers off. Any other boot goes on untouched, and so
# does this one if anything is missing (fail open).
case " $(cat /proc/cmdline) " in
*" lpm_boot=1 "* | *" androidboot.mode=rtc_alarm "*) ;;
*) exit 0 ;;
esac
[ -x /usr/bin/espresso-lpm ] || exit 0

modprobe -q gpio_keys
# Plymouth holds the display (DRM master): let go of it first.
if command -v plymouth >/dev/null && plymouth --ping 2>/dev/null; then
	plymouth quit
fi

# Its log goes to the kernel log, to be read after the boot with journalctl -k.
/usr/bin/espresso-lpm --initramfs 2>&1 | while read -r line; do
	echo "espresso-lpm: $line" >/dev/kmsg
done
exit 0
