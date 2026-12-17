#!/bin/sh
# Logs power/thermal/network state every 60 s, for the 24 h stability test.
# Note: on mainline there is no charger power_supply, so status reads "Unknown";
# use current_avg (MAX17042: negative = discharging) and charge_now instead.
# Usage: nohup sh monitor.sh [logfile] > /dev/null 2>&1 &
LOG="${1:-$HOME/monitor.csv}"
[ -f "$LOG" ] || echo "timestamp,uptime_s,bat_status,bat_capacity,voltage_uV,current_now_uA,current_avg_uA,charge_now_uAh,temps_mC,cpu0_freq_kHz,loadavg1,wlan0_ip" > "$LOG"
while true; do
  BAT=""
  for d in /sys/class/power_supply/*; do
    [ "$(cat "$d/type" 2>/dev/null)" = Battery ] && BAT="$d" && break
  done
  st=$(cat "$BAT/status" 2>/dev/null); cap=$(cat "$BAT/capacity" 2>/dev/null)
  v=$(cat "$BAT/voltage_now" 2>/dev/null); i=$(cat "$BAT/current_now" 2>/dev/null)
  ia=$(cat "$BAT/current_avg" 2>/dev/null); q=$(cat "$BAT/charge_now" 2>/dev/null)
  la=$(cut -d" " -f1 /proc/loadavg)
  t=$(cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | tr '\n' ' ')
  f=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq 2>/dev/null)
  ipw=$(ip -4 -o addr show wlan0 2>/dev/null | awk '{print $4}')
  echo "$(date '+%F %T'),$(cut -d' ' -f1 /proc/uptime),$st,$cap,$v,$i,$ia,$q,$t,$f,$la,$ipw" >> "$LOG"
  sync
  sleep 60
done
