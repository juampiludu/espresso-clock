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
#   smb136-test.sh detect         Samsung's wall-vs-PC check on STMPE ch6
#                                 (> 1150 = wall charger); needs kernel r4
#   smb136-test.sh pin            back to ~500 mA by pin control (0x05 = 0x18)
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
detect)
	# Samsung's ADC_CHECK_1: route the USB switch to the STMPE811 (USB_SEL1
	# GPIO 154 low, USB_SEL2 GPIO 60 high), read channel 6, put it back.
	# Needs kernel r4 (no gpio-hogs on those lines).
	[ "$(vbus)" -ge 4000 ] || { echo "no cable" >&2; exit 1; }
	c2= c5= adc=
	for c in /sys/bus/gpio/devices/gpiochip*; do
		case $(readlink -f "$c") in
		*48055000.gpio*) c2=$(basename "$c") ;;
		*4805b000.gpio*) c5=$(basename "$c") ;;
		esac
	done
	for d in /sys/bus/iio/devices/iio:device*; do
		grep -q stmpe "$d/name" 2>/dev/null && adc=$d
	done
	[ -n "$c2" ] && [ -n "$c5" ] && [ -n "$adc" ] ||
		{ echo "gpio banks or stmpe adc not found" >&2; exit 1; }
	p1= p2=
	restore() {
		[ -n "$p1" ] && kill "$p1" 2>/dev/null
		[ -n "$p2" ] && kill "$p2" 2>/dev/null
		wait 2>/dev/null
		# Back to inputs: the pad pulls route USB to the AP again.
		gpioget -c "$c5" 26 >/dev/null 2>&1
		gpioget -c "$c2" 28 >/dev/null 2>&1
	}
	trap restore EXIT INT TERM
	gpioset -c "$c5" 26=0 & p1=$!
	gpioset -c "$c2" 28=1 & p2=$!
	sleep 0.2
	kill -0 "$p1" 2>/dev/null && kill -0 "$p2" 2>/dev/null ||
		{ echo "could not drive USB_SEL (lines busy: kernel older than r4?)" >&2; exit 1; }
	sum=0 min=99999 max=0 all=
	for i in 1 2 3 4 5; do
		a=$(cat "$adc/in_voltage6_raw")
		all="$all $a"
		sum=$((sum + a))
		[ "$a" -lt "$min" ] && min=$a
		[ "$a" -gt "$max" ] && max=$a
		sleep 0.005
	done
	restore
	trap - EXIT INT TERM
	mean=$(((sum - min - max) / 3))
	if [ "$mean" -gt 1150 ]; then kind="wall charger (AC)"; else kind="USB port"; fi
	echo "samples:$all  mean of middle 3: $mean  -> $kind"
	;;
pin)
	# The charge manager's apply_default: USB5/1/HC back to pin control,
	# the factory value of 0x05 (needs 0x31 bit 7, set in HC mode).
	w 0x05 0x18
	i2cdump -y -r 0x00-0x09 $BUS $ADDR b
	echo "0x31=$(r 0x31)"
	;;
usb)
	w 0x31 0x88
	echo "0x31=$(r 0x31)"
	;;
dump)
	i2cdump -y -r 0x00-0x3f $BUS $ADDR b
	;;
*)
	sed -n '2,18p' "$0" | sed 's/^# \{0,1\}//'
	exit 1
	;;
esac
