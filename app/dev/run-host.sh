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
ESPRESSO_SYSFS_ROOT="$here/sysfs" exec "$build/src/app/espresso-clock"
