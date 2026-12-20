#!/bin/sh
# Runs on the Mac; no board or ESP-IDF needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I../include \
    test_ha_session.cpp ../ha_session.cpp -o "$out/test"
"$out/test"
