#!/bin/sh
# ERASES the microSD card and formats it as ext4, for the photo backup.
# Run on the tablet:  sudo sh sdformat.sh ERASE
# Without ERASE it only shows the card. It never asks: under sudo, with the
# output sent to a pipe, the answer may not reach the script.
#
# Before formatting it writes a mark at many places of the card and reads them
# all back: a worn card, a bad slot or a card that lies about its size shows up
# here and not with the photos already on it.
set -eu

label=espresso-sd # not pmOS_root: the initramfs would boot from the card
card=/dev/mmcblk0
part=${card}p1

fail() {
	echo "sdformat: $*" >&2
	exit 1
}

[ "$(id -u)" = 0 ] || fail "run it with sudo"
# The eMMC, which holds the system, is type MMC. A card is SD.
type=$(cat "/sys/block/${card#/dev/}/device/type" 2>/dev/null || echo none)
[ "$type" = SD ] || fail "$card is not an SD card (type: $type). Nothing was touched."
[ -b "$part" ] || fail "$part does not exist. Nothing was touched."
if grep -q "^$card" /proc/mounts /proc/swaps; then
	fail "$card is in use. Nothing was touched."
fi

lsblk -o NAME,SIZE,FSTYPE,LABEL,UUID "$card"
echo
[ "${1:-}" = ERASE ] || fail "to erase all of $part, add the word ERASE. Nothing was touched."
echo "erasing $part"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
size=$(($(blockdev --getsize64 "$part") / 1048576)) # MiB

# Every 1/16 of the card, and the powers of two, where a false size wraps.
places=$((size - 1))
i=0
while [ $i -lt 16 ]; do
	places="$places $((size * i / 16))"
	i=$((i + 1))
done
i=1
while [ $i -lt $((size - 1)) ]; do
	places="$places $i"
	i=$((i * 2))
done

# 1 MiB that is different at each place.
mark() {
	yes "espresso mark $1" | head -c 1048576
}

echo "writing marks..."
for at in $places; do
	mark "$at" > "$tmp/mark"
	dd if="$tmp/mark" of="$part" bs=1M seek="$at" conv=notrunc,fsync 2>/dev/null || fail "cannot write at $at MiB"
done
echo "reading them back..."
bad=0
for at in $places; do
	mark "$at" > "$tmp/mark"
	# direct: from the card, not from memory.
	dd if="$part" of="$tmp/back" bs=1M skip="$at" count=1 iflag=direct 2>/dev/null || fail "cannot read at $at MiB"
	cmp -s "$tmp/mark" "$tmp/back" || {
		echo "  wrong data at $at MiB"
		bad=$((bad + 1))
	}
done
[ $bad = 0 ] || fail "$bad marks came back wrong: do not trust this card. It was not formatted."
echo "all marks are right"

# -m 0: no space kept for root, this is not a system disk.
mkfs.ext4 -q -F -m 0 -L "$label" "$part"
e2fsck -fn "$part" > /dev/null || fail "the new file system has errors"
sync
echo
blkid "$part"
echo "done: $part is ready"
