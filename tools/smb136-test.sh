#!/bin/sh
# SMB136 charger test helper for the AICL test (ADR 0004). Runs on the tablet,
# as root. Writes only Samsung's own register values.
#
#   smb136-test.sh watch          print VBUS, battery and status every 2 s; if
#                                 VBUS < 4400 mV or the battery > 40 °C for 3
#                                 samples in a row while in HC mode, go back to
#                                 USB 500 mA (0x31 = 0x88)
#   smb136-test.sh ac 0xe5|0xe6   Samsung's AC sequence with that 0x01 value
#                                 (0xe5 factory default, 0xe6 Samsung's)
#   smb136-test.sh usb            back to USB 500 mA (0x31 = 0x88)
#   smb136-test.sh dump           read registers 0x00-0x3f
#
# Unplugging the cable resets the chip to its factory values (0x09 bit 6,
# reload on reinsertion, which Samsung's 0x4b keeps set).
set -eu

BUS=4
ADDR=0x4d
BAT=/sys/class/power_supply/max170xx_battery

grep -q espresso /proc/device-tree/compatible 2>/dev/null ||
	{ echo "not the tablet" >&2; exit 1; }
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
modprobe i2c-dev 2>/dev/null || true

GPADC=
for d in /sys/bus/iio/devices/iio:device*; do
	grep -q twl6030 "$d/name" 2>/dev/null && GPADC=$d
done
[ -n "$GPADC" ] || { echo "twl6030 gpadc not found" >&2; exit 1; }

# The chip answers without a cable too (it also runs from the battery); this
# only covers a failed read.
r() { i2cget -y $BUS $ADDR "$1" b 2>/dev/null || echo "--"; }
w() { i2cset -y $BUS $ADDR "$1" "$2" b; }
vbus() { cat "$GPADC/in_voltage10_input"; }

case ${1:-} in
watch)
	bad=0
	while :; do
		v=$(vbus)
		t=$(cat $BAT/temp)
		c=$(r 0x31)
		echo "$(date +%T) VBUS=${v}mV I=$(($(cat $BAT/current_avg) / 1000))mA" \
			"T=$((t / 10)).$((t % 10))C $(cat $BAT/capacity)%" \
			"31=$c 36=$(r 0x36) 39=$(r 0x39) 3a=$(r 0x3a) 3b=$(r 0x3b)"
		if [ "$v" -lt 4400 ] || [ "$t" -gt 400 ]; then
			bad=$((bad + 1))
		else
			bad=0
		fi
		case $c in 0x*) hc=$((c & 0x04)) ;; *) hc=0 ;; esac
		if [ "$bad" -ge 3 ] && [ "$hc" -ne 0 ]; then
			w 0x31 0x88 || true
			echo "!! limit crossed 3 times in a row: back to USB 500 mA (0x31=0x88)"
			bad=0
		fi
		sleep 2
	done
	;;
ac)
	v01=$(echo "${2:-}" | tr 'A-F' 'a-f')
	case $v01 in
	0xe5 | 0xe6) ;;
	*) echo "usage: $0 ac 0xe5|0xe6" >&2; exit 1 ;;
	esac
	[ "$(vbus)" -ge 4500 ] || { echo "no cable, or VBUS already low" >&2; exit 1; }
	for rv in 0x31=0x8c 0x00=0xf4 0x05=0x08 0x01=$v01 0x03=0x8c 0x04=0x28 \
		0x06=0x28 0x02=0xca 0x09=0x4b; do
		w "${rv%=*}" "${rv#*=}"
	done
	i2cdump -y -r 0x00-0x09 $BUS $ADDR b
	;;
usb)
	w 0x31 0x88
	echo "0x31=$(r 0x31)"
	;;
dump)
	i2cdump -y -r 0x00-0x3f $BUS $ADDR b
	;;
*)
	sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
	exit 1
	;;
esac
