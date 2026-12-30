#!/bin/sh
# Looks at the microSD card without writing to it: what is on it, and whether
# it reads well. Run on the tablet:  sudo sh sdcheck.sh
set -eu
card=${1:-/dev/mmcblk0}
# The eMMC (mmcblk1) holds the system: only accept a real SD card.
type=$(cat "/sys/block/$(basename "$card")/device/type" 2>/dev/null || echo none)
[ "$type" = SD ] || { echo "$card is not an SD card (type: $type)" >&2; exit 1; }
part=${card}p1

echo "== card"
lsblk -o NAME,SIZE,FSTYPE,LABEL,UUID "$card"

echo "== files"
dir=$(mktemp -d)
trap 'umount "$dir" 2>/dev/null || true; rmdir "$dir"' EXIT
mount -o ro,nosuid,nodev,noexec "$part" "$dir"
df -h "$dir"
echo "files: $(find "$dir" -type f | wc -l), folders: $(find "$dir" -mindepth 1 -type d | wc -l)"
find "$dir" -mindepth 1 -maxdepth 3 | sed "s|^$dir/||" | head -60
umount "$dir"

echo "== reads, 32 MiB at six places"
size=$(($(cat "/sys/block/$(basename "$card")/size") / 2048)) # MiB
for i in 0 1 2 3 4 5; do
	skip=$(((size - 32) * i / 5))
	printf '%6d MiB: ' "$skip"
	dd if="$card" of=/dev/null bs=1M count=32 skip="$skip" iflag=direct 2>&1 | tail -n 1
done

echo "== kernel messages about the card"
dmesg | grep -E "mmc0|mmcblk0|FAT-fs" | grep -v "Kernel command line" | tail -n 10
