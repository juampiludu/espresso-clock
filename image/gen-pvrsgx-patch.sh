#!/bin/sh
# Regenerate packaging/linux-espresso-clock/0100-pvrsgx-1.17.patch.xz from the
# openpvrsgx kernel tree. The patch holds only what the OMAP4 SGX540 build
# needs: the pvrsgx driver core, DDK 1.17.4948957 and the small hooks outside
# drivers/gpu/drm/pvrsgx. The other DDK versions are left out.
#
# Usage: image/gen-pvrsgx-patch.sh [base-commit] [driver-commit]
# The defaults are Linux v7.1 and the head of branch pvrsrvkm-7.1 on 2026-12-18.
set -eu

base=${1:-8cd9520d35a6c38db6567e97dd93b1f11f185dc6}  # Linux 7.1
head=${2:-c9c94731b070aa5050d8946230d772ec3df9b95c}  # pvrsrvkm-7.1
repo=https://github.com/openpvrsgx-devgroup/linux_openpvrsgx.git
out=$(cd "$(dirname "$0")/.." && pwd)/packaging/linux-espresso-clock/0100-pvrsgx-1.17.patch.xz

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git -C "$work" init -q
git -C "$work" remote add origin "$repo"
# Blobless and shallow: only the files that differ get downloaded.
git -C "$work" fetch -q --filter=blob:none --depth=1 origin "$base" "$head"
# Two diffs, because in one pathspec the ':!' exclusion would also drop 1.17.
{
	git -C "$work" diff "$base" "$head" -- \
		drivers/gpu/drm/pvrsgx ':!drivers/gpu/drm/pvrsgx/1.*' \
		drivers/gpu/drm/Kconfig \
		drivers/gpu/drm/Makefile \
		mm/vmalloc.c \
		arch/arm/mach-omap2/pdata-quirks.c
	git -C "$work" diff "$base" "$head" -- drivers/gpu/drm/pvrsgx/1.17.4948957
} | xz -9 > "$out"
echo "wrote $out"
