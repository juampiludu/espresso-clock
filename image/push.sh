#!/bin/sh
# Copies the newest built .apk of a package to the tablet's /tmp.
# Usage: image/push.sh <pkgname> [host]   (host default: $ESPRESSO_HOST or espresso-clock.local)
# Then, on the tablet: sudo apk add --allow-untrusted /tmp/<pkgname>.apk
set -eu
pkg=$1
host=${2:-${ESPRESSO_HOST:-espresso-clock.local}}
# noarch packages land in the host's arch folder (x86_64), so look there too
# and check what the newest build is for.
repo=$HOME/.local/var/pmbootstrap/packages
apk=$(ls -t "$repo"/*/armv7/"$pkg"-[0-9]*.apk "$repo"/*/x86_64/"$pkg"-[0-9]*.apk 2>/dev/null | head -n 1)
[ -n "$apk" ] || { echo "no built package for $pkg" >&2; exit 1; }
arch=$(tar -xzOf "$apk" .PKGINFO 2>/dev/null | sed -n 's/^arch = //p')
case $arch in
armv7 | noarch) ;;
*) echo "newest $pkg build is for '$arch', not armv7: $apk" >&2; exit 1 ;;
esac
ssh -i "$HOME/.ssh/id_espresso" "user@$host" "cat > /tmp/$pkg.apk" < "$apk"
echo "copied $(basename "$apk") to $host:/tmp/$pkg.apk"
echo "on the tablet: sudo apk add --allow-untrusted /tmp/$pkg.apk"
