#!/bin/sh
# sdks/esp-idf/xlinx/xlinx_core/test/link/run.sh <knob repo> [folder to build in]
# link.cpp and the MQTT library as they are on a device, built for this computer. Needs ESP-IDF's export.sh to have run,
# Mosquitto, openssl, and the knob repo for the MQTT library. About three minutes. No board.
set -e
mqtt="$(cd "${1:?the knob repo}" && pwd)/firmware/managed_components/espressif__mqtt"
here=$(cd "$(dirname "$0")" && pwd)
core=$(cd "$here/../.." && pwd)
out=${2:-$(mktemp -d)}
mkdir -p "$out/files" "$out/project"
out=$(cd "$out" && pwd)
cp -R "$here/CMakeLists.txt" "$here/main" "$out/project/"      # ESP-IDF writes beside the project
cd "$out/project"
idf() { idf.py --preview -B "$out/build" -DSDKCONFIG="$out/sdkconfig" -DCORE="$core" -DMQTT="$mqtt" -DIDF_TARGET=linux "$@"; }
idf build > "$out/build.log" 2>&1 || { tail -40 "$out/build.log"; exit 1; }
python3 "$here/check.py" "$out/build/link.elf" "$out/files"
