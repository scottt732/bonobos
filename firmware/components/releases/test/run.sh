#!/bin/sh
# Runs on the Mac; no board or ESP-IDF needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined test_release.cpp ../release.cpp -o "$out/test"
"$out/test"
