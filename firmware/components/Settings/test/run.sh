#!/bin/sh
# Settings on this computer, without a device. Needs cmake, ninja, and LVGL: what a firmware build downloads
# (firmware/managed_components, `idf.py reconfigure`), or the copy that $LVGL names.
#   run.sh              the tests
#   run.sh <folder>     also saves pictures of the pages there. Needs uv
set -e
out=$1
[ -z "$out" ] || { mkdir -p "$out"; out=$(cd "$out" && pwd); }
cd "$(dirname "$0")"
build=${SETTINGS_BUILD:-${TMPDIR:-/tmp}/bonobos-settings-test}
mkdir -p "$build"
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined test_home_status.cpp ../home_status.cpp -o "$build/test_home_status"
"$build/test_home_status"
export ASAN_OPTIONS=detect_leaks=0      # LVGL keeps what it has until the end
cmake -S . -B "$build" -G Ninja -DLVGL="${LVGL:-$(cd ../../../managed_components/lvgl__lvgl && pwd)}" > "$build/cmake.log"
ninja -C "$build" > "$build/ninja.log" || { grep -E "error|Error" -A6 "$build/ninja.log" | head -60; exit 1; }
"$build/test_pages" $out
[ -z "$out" ] || uv run --quiet --no-project --with pillow python -c '
import sys
from pathlib import Path
from PIL import Image
for path in Path(sys.argv[1]).glob("*.ppm"):
    Image.open(path).save(path.with_suffix(".png"))
    path.unlink()' "$out"
