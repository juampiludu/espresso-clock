#!/bin/sh
# Read-only power and boot report for the tablet (Stage 4.5b, step 0).
# Nothing here writes to hardware: I2C and memory are only read, GPIO lines
# are only listed (never requested, so their direction is not touched).
#
# Usage: sudo sh powercheck.sh <wall|pc|none>
#   The argument says what is plugged in right now; run it once per case.

label=${1:-unknown}
[ "$(id -u)" = 0 ] || { echo "run as root: sudo sh $0 <wall|pc|none>"; exit 1; }
grep -q espresso /proc/device-tree/compatible 2>/dev/null || { echo "this is not the tablet: run it there"; exit 1; }
have() { command -v "$1" >/dev/null 2>&1; }

echo "== Context: cable=$label  $(date '+%F %T')  up $(cut -d' ' -f1 /proc/uptime)s"
uname -r
# The serial number and the cordon hash are private: never print them.
sed -E 's/((androidboot\.)?(serialno|cordon|em\.model|ap_serial)=)[^ ]*/\1<redacted>/g' /proc/cmdline
echo

echo "== Packages"
have apk && apk info -v 2>/dev/null | grep -E '^(linux-|postmarketos-mkinitfs|espresso-|i2c-tools|libgpiod|evtest)' | sort
for t in i2cget gpioinfo; do
  have "$t" || { busybox --list 2>/dev/null | grep -qx "$t" || echo "missing: $t"; }
done
echo

echo "== Battery"
B=/sys/class/power_supply/max170xx_battery
for f in capacity voltage_now current_now current_avg temp status; do
  printf '%s=%s  ' "$f" "$(cat $B/$f 2>/dev/null)"
done
echo
for b in /sys/class/backlight/*; do echo "backlight $(basename "$b"): $(cat "$b/brightness")/$(cat "$b/max_brightness")"; done
echo

echo "== SMB136 registers (i2c-gpio5 = bus 4, 0x4d, read only)"
if have i2cget; then
  bus=$(for d in /sys/bus/i2c/devices/i2c-*; do [ "$(cat "$d/name")" = i2c-gpio5 ] && basename "$d"; done | sed 's/i2c-//')
  echo "bus=${bus:-not found}"
  if [ -n "$bus" ]; then
    for r in 0x00 0x01 0x02 0x03 0x04 0x05 0x06 0x09 0x31 0x35 0x36; do
      printf '%s=%s ' "$r" "$(i2cget -y "$bus" 0x4d "$r" b 2>&1)"
    done
    echo
  fi
else
  echo "i2cget missing (apk add i2c-tools)"
fi
echo

echo "== ADCs (IIO; reading a raw value only starts a conversion)"
for d in /sys/bus/iio/devices/iio:device*; do
  echo "-- $(basename "$d"): $(cat "$d/name" 2>/dev/null)"
  for f in "$d"/in_*_raw "$d"/in_*_input; do
    [ -e "$f" ] || continue
    printf '  %s=%s\n' "$(basename "$f")" "$(cat "$f" 2>/dev/null)"
  done
done
echo

echo "== Input devices (looking for the power button and the volume keys)"
grep -E '^(N|H|B: KEY)' /proc/bus/input/devices
lsmod 2>/dev/null | grep -E '^(gpio_keys|evdev)' || echo "gpio_keys / evdev not loaded as modules"
grep -hE '^[^#]*Handle(PowerKey|PowerKeyLongPress)' /etc/systemd/logind.conf /etc/systemd/logind.conf.d/*.conf \
  /usr/lib/systemd/logind.conf.d/*.conf 2>/dev/null || echo "logind: HandlePowerKey not set (systemd default: poweroff)"
echo

echo "== GPIO lines used by Samsung's charger code (listed, never requested)"
# OMAP4 bank N sits at these addresses; global GPIO = 32 * (bank - 1) + line.
# The chip is found through its sysfs path, which holds the bank address.
bank_addr() {
  case $1 in 1) echo 4a310000 ;; 2) echo 48055000 ;; 3) echo 48057000 ;;
             4) echo 48059000 ;; 5) echo 4805b000 ;; 6) echo 4805d000 ;; esac
}
chip_for_bank() {
  for c in /sys/bus/gpio/devices/gpiochip*; do
    readlink -f "$c" | grep -q "$(bank_addr "$1")\.gpio" && { basename "$c"; return; }
  done
}
for spec in "13 TA_EN" "32 TA_nCONNECTED" "44 FUEL_ALERT" "60 USB_SEL2" \
            "98 CHG_SDA" "99 CHG_SCL" "142 TA_nCHG" "154 USB_SEL1" "172 ACCESSORY_EN"; do
  set -- $spec
  bank=$(( $1 / 32 + 1 )); line=$(( $1 % 32 ))
  chip=$(chip_for_bank $bank)
  printf 'gpio %-3s %-15s %s line %-2s: ' "$1" "$2" "${chip:-?}" "$line"
  if [ -n "$chip" ] && command -v gpioinfo >/dev/null; then
    gpioinfo -c "$chip" "$line" 2>&1 | tail -n 1
  else
    echo "chip or gpioinfo not found"
  fi
done
if [ -r /sys/kernel/debug/gpio ]; then
  echo "-- claimed lines (debugfs)"
  grep -vE '^$' /sys/kernel/debug/gpio | grep -v '^gpiochip6' | head -n 60
fi
echo

echo "== STMPE811 and the 30-pin connector in the device tree"
# Found by compatible string; prints each node's st,* and io-channel props.
for c in $(grep -rlE 'stmpe811|p30-connector' /proc/device-tree --include=compatible 2>/dev/null); do
  n=${c%/compatible}
  echo "-- ${n#/proc/device-tree}"
  for f in "$n"/st,* "$n"/*/st,* "$n"/io-channel* "$n"/status "$n"/*/compatible; do
    [ -f "$f" ] && printf '  %s = %s\n' "${f#$n/}" "$(od -An -tx1 "$f" | tr -s ' \n' ' ')"
  done
done
echo

# The SAR RAM handshake (0x4A326FF8/FF4) cannot be read here: /dev/mem only
# allows read() on RAM; device memory needs mmap (a devmem tool, step 1).

echo "== Boot files"
ls -l /boot 2>/dev/null
df -h /boot 2>/dev/null | tail -n 1
