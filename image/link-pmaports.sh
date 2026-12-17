#!/bin/sh
# Make this repo's packages visible to pmbootstrap by linking packaging/ into the
# pmaports checkout that pmbootstrap uses. pmbootstrap only supports one aports
# path, but it follows symlinked directories when it searches for APKBUILDs.
set -eu
repo_dir=$(cd "$(dirname "$0")/.." && pwd)
aports=$(pmbootstrap config aports)
link="$aports/espresso-clock"

if [ -L "$link" ]; then
	echo "already linked: $link -> $(readlink "$link")"
else
	ln -s "$repo_dir/packaging" "$link"
	echo "linked: $link -> $repo_dir/packaging"
fi

# Keep the link out of pmaports' git status.
exclude="$aports/.git/info/exclude"
grep -qx "/espresso-clock" "$exclude" 2>/dev/null || echo "/espresso-clock" >> "$exclude"
