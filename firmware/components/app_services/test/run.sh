#!/bin/sh
# Runs on a computer; no board or ESP-IDF needed.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
c++ -std=c++20 -Wall -Wextra -Werror test_steady.cpp -o "$out/steady"
"$out/steady"
