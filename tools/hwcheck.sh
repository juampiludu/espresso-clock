#!/bin/sh
# Quick hardware report for the tablet (busybox sh compatible).
# Usage: sh hwcheck.sh
echo "== System"; uname -a; uptime; head -n 2 /etc/os-release 2>/dev/null
echo "== Battery / charger"
for d in /sys/class/power_supply/*; do echo "-- $d"; cat "$d/uevent" 2>/dev/null; done
echo "== Charge limit attributes (may not exist)"
ls /sys/class/power_supply/*/ 2>/dev/null | grep -iE 'charge_control|end_threshold|charge_limit' || echo "none found"
echo "== Thermal zones (millidegrees C)"
for z in /sys/class/thermal/thermal_zone*; do echo "$(cat $z/type 2>/dev/null): $(cat $z/temp 2>/dev/null)"; done
echo "== CPU"
for c in /sys/devices/system/cpu/cpu[0-9]*; do
  echo "$(basename $c) online=$(cat $c/online 2>/dev/null || echo 1) gov=$(cat $c/cpufreq/scaling_governor 2>/dev/null) cur=$(cat $c/cpufreq/scaling_cur_freq 2>/dev/null) max=$(cat $c/cpufreq/scaling_max_freq 2>/dev/null)"
done
cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors 2>/dev/null
echo "== Backlight"
for b in /sys/class/backlight/*; do echo "$b: $(cat $b/brightness)/$(cat $b/max_brightness)"; done
echo "== Network"; ip -br addr 2>/dev/null || ip addr
echo "== Display devices"; ls /dev/dri /dev/fb* 2>/dev/null
echo "== Sleep states"; cat /sys/power/state /sys/power/mem_sleep 2>/dev/null
echo "== Kernel messages (battery/charger/wifi/thermal/errors)"
dmesg 2>/dev/null | grep -iE 'charg|batt|twl|wl12|wlcore|thermal|error' | tail -n 40
