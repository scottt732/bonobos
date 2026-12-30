#!/bin/sh
# sdks/esp-idf/xlinx/xlinx_core/test/run.sh
# Runs on the Mac or in CI; no board or ESP-IDF needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
# In the xlinx repo the examples are the protocol's own; in the knob repo, sync-to-knob.sh copies them here
examples="$PWD/../../../../../protocol/examples"
[ -d "$examples" ] || examples="$PWD/examples"
board="$PWD/../../board.example.json"
[ -f "$board" ] || board="$PWD/examples/board.example.json"
flags="-std=c++17 -Wall -Wextra -Wno-missing-field-initializers -Werror -fsanitize=address,undefined -I../include -Ivendor"
defs="-DXLINX_EXAMPLES=\"$examples\" -DXLINX_BOARD=\"$board\""
# Messages come on a task with 6 KB of stack, where a large value in one function crashes a board and no computer. Pointers
# are twice as large here, so a board has more room than this says.
for source in input dials protocol link_state controls trouble troubles; do
    c++ -std=c++17 -O2 -Wframe-larger-than=1200 -Werror -I../include -Ivendor -c ../src/$source.cpp -o "$out/frames.o"
done
cc -std=c99 -fsanitize=address,undefined -Wno-deprecated-declarations -c vendor/cJSON.c -o "$out/cJSON.o"
c++ $flags test_input.cpp ../src/input.cpp -o "$out/input"
c++ $flags $defs test_protocol.cpp ../src/protocol.cpp "$out/cJSON.o" -o "$out/protocol"
c++ $(echo $flags | sed 's/c++17/c++20/') test_link_state.cpp ../src/link_state.cpp ../src/dials.cpp ../src/protocol.cpp ../src/input.cpp ../src/trouble.cpp ../src/troubles.cpp \
    "$out/cJSON.o" -o "$out/link_state"
c++ $flags test_controls.cpp ../src/controls.cpp ../src/link_state.cpp ../src/dials.cpp ../src/protocol.cpp ../src/input.cpp ../src/trouble.cpp ../src/troubles.cpp \
    "$out/cJSON.o" -o "$out/controls"
c++ $flags test_trouble.cpp ../src/trouble.cpp ../src/troubles.cpp -o "$out/trouble"
c++ $flags test_route_watch.cpp -o "$out/route_watch"
"$out/trouble"
"$out/route_watch"
"$out/input"
"$out/protocol"
"$out/link_state"
"$out/controls"
