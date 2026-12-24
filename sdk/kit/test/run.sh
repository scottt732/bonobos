#!/bin/sh
# Builds LVGL and the kit for this computer and runs the tests. No board. Needs cmake, ninja, and what a firmware build
# downloads: firmware/managed_components (`idf.py reconfigure`).
#   run.sh                      the tests
#                               XLINX_PROTOCOL=xlinx/protocol run.sh also checks what json.hpp writes. Needs uv
#   run.sh pictures [name]      also draws ../pictures, or one of them. Needs uv
set -e
cd "$(dirname "$0")"
repo=$(cd ../../.. && pwd)
lvgl=${LVGL:-$repo/firmware/managed_components/lvgl__lvgl}
font="$repo/firmware/components/flash_files/fonts/Poppins.ttf"
build=${KIT_BUILD:-${TMPDIR:-/tmp}/bonobos-kit-test}
mkdir -p "$build"
export ASAN_OPTIONS=detect_leaks=0      # LVGL keeps what it has until the end
cmake -S . -B "$build" -G Ninja -DLVGL="$lvgl" > "$build/cmake.log"
ninja -C "$build" > "$build/ninja.log" || { grep -E "error|Error" -A6 "$build/ninja.log" | head -60; exit 1; }
if [ "$1" = pictures ]; then
    drawn=$(mktemp -d)
    "$build/sheets" "$font" "$drawn" $2
    uv run --quiet --with pillow python sheets.py "$drawn" "${KIT_PICTURES:-../pictures}"
    rm -r "$drawn"
else
    if [ -z "$XLINX_PROTOCOL" ]; then
        exec "$build/test_kit" "$font"
    fi
    documents=$(mktemp -d)
    "$build/test_kit" "$font" "$documents"
    for one in "$documents"/*.json; do
        uv run --quiet --with check-jsonschema check-jsonschema --schemafile "$XLINX_PROTOCOL/schemas/affordances.schema.json" "$one"
    done
    rm -r "$documents"
fi
