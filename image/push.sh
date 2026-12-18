#!/bin/sh
# Copies the newest built .apk of a package to the tablet's /tmp.
# Usage: image/push.sh <pkgname> [host]   (host default: $ESPRESSO_HOST or espresso-clock.local)
# Then, on the tablet: sudo apk add --allow-untrusted /tmp/<pkgname>.apk
set -eu
pkg=$1
host=${2:-${ESPRESSO_HOST:-espresso-clock.local}}
apk=$(ls -t "$HOME"/.local/var/pmbootstrap/packages/*/armv7/"$pkg"-[0-9]*.apk 2>/dev/null | head -n 1)
[ -n "$apk" ] || { echo "no built package for $pkg" >&2; exit 1; }
ssh -i "$HOME/.ssh/id_espresso" "user@$host" "cat > /tmp/$pkg.apk" < "$apk"
echo "copied $(basename "$apk") to $host:/tmp/$pkg.apk"
echo "on the tablet: sudo apk add --allow-untrusted /tmp/$pkg.apk"
