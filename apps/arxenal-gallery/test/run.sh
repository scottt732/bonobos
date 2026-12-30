#!/bin/sh
# Runs the app on this computer with a stand-in for BonobOS: through every page, by dial and by finger. Needs cmake, ninja, and LVGL: what a
# firmware build downloads (firmware/managed_components, `idf.py reconfigure`), or the copy that $LVGL names.
#   run.sh [folder for pictures]
#   SANITIZE=OFF run.sh         also lists the functions of the kit that take more than 1200 bytes of the stack, on this computer
# test_turns <font> [rounds [seed]] in the build folder goes on for longer. With -DTHREADS=ON LVGL draws with two threads, as on the device, and very
# rarely hangs by itself: a task that no thread has stays "in progress".
set -e
cd "$(dirname "$0")"
repository=$(cd ../../.. && pwd)
lvgl=${LVGL:-$repository/firmware/managed_components/lvgl__lvgl}
font=$repository/firmware/components/flash_files/fonts/Poppins.ttf
build=${BUILD:-${TMPDIR:-/tmp}/arxenal-gallery-app-test}
said=$(sed -n 's/.*KIT = "\([0-9a-f]*\)".*/\1/p' ../src/app.cpp)
grep -q " at $said" "$repository/sdk/arxenal/VERSION" || { echo "The app says that the kit is $said, and sdk/arxenal/VERSION doesn't"; exit 1; }
mkdir -p "$build"
cmake -S . -B "$build" -G Ninja -DLVGL="$lvgl" -DSANITIZE="${SANITIZE:-ON}" > "$build/cmake.log" || { cat "$build/cmake.log"; exit 1; }
ninja -C "$build" > "$build/ninja.log" || { grep -E "error" -A6 "$build/ninja.log" | head -60; exit 1; }
grep -E "Wframe-larger-than" "$build/ninja.log" || true
export ASAN_OPTIONS=detect_leaks=0      # LVGL keeps what it has until the end
"$build/test_app" "$font" "$@"
"$build/test_done" "$font"
"$build/test_turns" "$font" 2
