#!/bin/sh
# Builds the app for the PC and runs it in a 1024x600 window, with a fake
# battery (app/dev/sysfs). Usage: app/dev/run-host.sh [path to Qt, e.g. ~/Qt/6.12.1/gcc_64]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
qt=${1:-$HOME/Qt/6.12.1/gcc_64}
build="$repo/build/app-host"

cmake -S "$repo/app" -B "$build" -G Ninja \
	-DCMAKE_PREFIX_PATH="$qt" \
	-DCMAKE_BUILD_TYPE=Debug \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DQT_QML_GENERATE_QMLLS_INI=ON
cmake --build "$build"
# Work on copies: the app writes to the fake sysfs (brightness) and to the
# weather cache (it fetches the real weather from Open-Meteo; the sample only
# shows until the first fetch).
rm -rf "$repo/build/dev-sysfs"
cp -r "$here/sysfs" "$repo/build/dev-sysfs"
[ -f "$repo/build/dev-weather.json" ] || cp "$here/open-meteo-sample.json" "$repo/build/dev-weather.json"
ESPRESSO_SYSFS_ROOT="$repo/build/dev-sysfs" \
ESPRESSO_WEATHER_FILE="${ESPRESSO_WEATHER_FILE:-$repo/build/dev-weather.json}" \
ESPRESSO_PHOTOS="${ESPRESSO_PHOTOS:-$repo/build/dev-photos}" \
ESPRESSO_PREFERENCES="${ESPRESSO_PREFERENCES:-$repo/build/dev-preferences.json}" \
ESPRESSO_HOLIDAYS="${ESPRESSO_HOLIDAYS:-$repo/build/dev-holidays}" \
ESPRESSO_AGENDA_STATE="${ESPRESSO_AGENDA_STATE:-$repo/build/dev-agenda.json}" \
ESPRESSO_DRY_POWER=1 \
	exec "$build/src/app/espresso-clock"
