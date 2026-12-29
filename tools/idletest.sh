#!/bin/sh
# Tell which deep CPU idle state freezes the tablet: allow C2 alone, then C3
# alone, and print a heartbeat. Whatever the last printed line says is the
# state that froze. Run as root over SSH, right after a `reboot`, on an image
# that boots with the deep states off.
#
#   sudo sh idletest.sh [seconds per state, default 300]

secs=${1:-300}
root=${SYSFS_ROOT:-}/sys/devices/system/cpu
step=${STEP:-5}

deep_off() {
	for f in "$root"/cpu[0-9]*/cpuidle/state[1-9]/disable; do
		echo 1 > "$f"
	done
}

# Entries into state $1, summed over the CPUs.
usage() {
	cat "$root"/cpu[0-9]*/cpuidle/state"$1"/usage | awk '{ n += $1 } END { print n + 0 }'
}

run() {
	name=$(cat "$root/cpu0/cpuidle/state$1/name")
	first=$(usage "$1")
	for f in "$root"/cpu[0-9]*/cpuidle/state"$1"/disable; do
		echo 0 > "$f" || exit 1
	done
	t=0
	while [ "$t" -lt "$secs" ]; do
		sleep "$step"
		t=$((t + step))
		echo "$name ${t}s entries=$(($(usage "$1") - first))"
	done
	deep_off
	echo "$name OK"
}

if ! [ -w "$root/cpu0/cpuidle/state2/disable" ]; then
	echo "Needs root and the C2/C3 idle states" >&2
	exit 1
fi

trap 'deep_off; exit 1' INT TERM HUP
deep_off
run 1
run 2
echo "Done: both survived; deep states are off again"
