#!/bin/sh
# Runs on a computer; no board or ESP-IDF needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined test_two_fingers.cpp -o "$out/two_fingers"
"$out/two_fingers"
